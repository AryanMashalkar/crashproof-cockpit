/*
 * cluster.c - instrument cluster frame loop with a measured deadline.
 *
 * A 60 Hz CLOCK_MONOTONIC timer delivers a pulse; each frame reads
 * /dev/vehicle/speed (a MsgSend to the resource manager under the hood),
 * then logs one CSV row: frame, lateness_us, read_us, speed, missed.
 * A frame is "missed" if it finishes after the next release (lateness > period).
 *
 * Usage: cluster [-p prio] [-s seconds] [-o file.csv] [-d device] [-l]
 *   -l  flush every row, so the live bridge sees it at once
 * state column: 0 = ok, 1 = stale (service starved), 2 = no signal (service gone)
 *
 * STATUS: runs on QNX SDP 8.0 (QEMU x86_64).
 */
#include <assert.h>
#include <errno.h>
#include <fcntl.h>
#include <pthread.h>
#include <sched.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include <sys/neutrino.h>
#include <sys/siginfo.h>
#include "../kit/guard.h"

#define PERIOD_NS 16666667LL /* 60 Hz */
#define CODE_TICK (_PULSE_CODE_MINAVAIL + 1)

static int64_t now_ns(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (int64_t)ts.tv_sec * 1000000000LL + ts.tv_nsec;
}

/* Keep the lane if it is clear, else move to a clear neighbour.
 * Returning the same, blocked lane means: brake. */
static int choose_lane(int lane, int mask)
{
    if (!(mask & 1 << lane)) return lane;
    if (lane > 0 && !(mask & 1 << (lane - 1))) return lane - 1;
    if (lane < 2 && !(mask & 1 << (lane + 1))) return lane + 1;
    return lane;
}

int main(int argc, char **argv)
{
    assert(choose_lane(1, 2) == 0 && choose_lane(0, 1) == 1 && choose_lane(1, 7) == 1 && choose_lane(0, 3) == 0);
    int car_lane = 1, seen = 0;
    long long obs_ms = -1; /* drop to decision, for obstacle `seen` */
    int prio = 30, seconds = 60, live = 0, c;
    const char *out = "cluster.csv", *dev = "/dev/vehicle/speed";
    while ((c = getopt(argc, argv, "p:s:o:d:l")) != -1) {
        if (c == 'p') prio = atoi(optarg);
        else if (c == 's') seconds = atoi(optarg);
        else if (c == 'o') out = optarg;
        else if (c == 'd') dev = optarg;
        else if (c == 'l') live = 1;
        else return EXIT_FAILURE;
    }

    ThreadCtl(_NTO_TCTL_RUNMASK, (void *)1); /* CPU 0: the hog must compete on one core */
    struct sched_param sp = { .sched_priority = prio };
    if (pthread_setschedparam(pthread_self(), SCHED_FIFO, &sp) != EOK)
        perror("pthread_setschedparam");

    int chid = ChannelCreate(0);
    int coid = ConnectAttach(0, 0, chid, _NTO_SIDE_CHANNEL, 0);
    struct sigevent ev;
    SIGEV_PULSE_INIT(&ev, coid, prio, CODE_TICK, 0);
    timer_t tmr;
    if (timer_create(CLOCK_MONOTONIC, &ev, &tmr) == -1) { perror("timer_create"); return EXIT_FAILURE; }

    FILE *csv = fopen(out, "w");
    if (!csv) { perror("fopen"); return EXIT_FAILURE; }
    if (live) setvbuf(csv, NULL, _IOLBF, 0);
    fprintf(csv, "frame,lateness_us,read_us,speed,missed,state,prio,brake_ms,obs_id,car_lane,obs_ms\n");

    int fd = -1; /* opened in the loop, so a restarted service is picked up */
    int64_t start = now_ns();
    struct itimerspec it = { { 0, PERIOD_NS }, { 0, PERIOD_NS } };
    timer_settime(tmr, 0, &it, NULL);

    long frames = (long)seconds * 60, missed = 0;
    for (long n = 1; n <= frames; n++) {
        struct _pulse pulse;
        MsgReceivePulse(chid, &pulse, sizeof pulse, NULL);

        int64_t t0 = now_ns();
        int speed = -1; /* -1 = NO SIGNAL */
        int sprio = -1, brake = -1; /* as reported by the service */
        int timed_out = 0;
        if (fd < 0) {
            guard_timeout(PERIOD_NS);
            fd = open(dev, O_RDONLY);
            if (fd == -1 && errno == ETIMEDOUT) timed_out = 1;
        }
        if (fd >= 0) {
            char buf[64];
            ssize_t r = -1;
            /* lseek is a message of its own, so it needs its own bound
             * (not pread(): io_read rejects its xtype) */
            guard_timeout(PERIOD_NS);
            if (lseek(fd, 0, SEEK_SET) == 0) {
                guard_timeout(PERIOD_NS);
                r = read(fd, buf, sizeof buf - 1);
            }
            if (r > 0) {
                buf[r] = 0;
                int id, mask;
                long long age;
                if (sscanf(buf, "%d %d %d %d %d %lld", &speed, &sprio, &brake, &id, &mask, &age) != 6)
                    speed = -1;
                else if (id > 0 && id != seen) { /* the driving decision is made here */
                    seen = id;
                    obs_ms = age;
                    car_lane = choose_lane(car_lane, mask);
                }
            } else if (r == -1 && errno == ETIMEDOUT) {
                timed_out = 1; /* service alive but starved */
            } else {
                close(fd); /* service gone */
                fd = -1;
            }
        }
        int state = speed >= 0 ? 0 : timed_out ? 1 : 2;
        int64_t t1 = now_ns();

        int64_t lateness = t1 - (start + n * PERIOD_NS);
        int miss = timed_out || lateness > PERIOD_NS;
        missed += miss;
        fprintf(csv, "%ld,%lld,%lld,%d,%d,%d,%d,%d,%d,%d,%lld\n", n, (long long)(lateness / 1000),
                (long long)((t1 - t0) / 1000), speed, miss, state, sprio, brake, seen, car_lane, obs_ms);

        if (n % 30 == 0) { /* 2 Hz text gauge */
            printf("\rSPEED %3d km/h  missed %ld/%ld   ", speed, missed, n);
            fflush(stdout);
        }
    }
    fclose(csv);
    printf("\nframes=%ld missed=%ld -> %s\n", frames, missed, out);
    return missed ? 2 : 0;
}
