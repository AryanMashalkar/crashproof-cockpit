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

#define PERIOD_NS 16666667LL /* 60 Hz */
#define CODE_TICK (_PULSE_CODE_MINAVAIL + 1)

static int64_t now_ns(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (int64_t)ts.tv_sec * 1000000000LL + ts.tv_nsec;
}

/* Time out the next blocking kernel call after one frame period. Measured
 * limit: with the service starved (inheritance off) the call still returned
 * only when the CPU flood paused (~486 ms), so this alone does not keep frames. */
static void arm_timeout(void)
{
    uint64_t ns = PERIOD_NS;
    TimerTimeout(CLOCK_MONOTONIC, _NTO_TIMEOUT_SEND | _NTO_TIMEOUT_REPLY, NULL, &ns, NULL);
}

int main(int argc, char **argv)
{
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
    fprintf(csv, "frame,lateness_us,read_us,speed,missed,state\n");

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
        int timed_out = 0;
        if (fd < 0) {
            arm_timeout();
            fd = open(dev, O_RDONLY);
            if (fd == -1 && errno == ETIMEDOUT) timed_out = 1;
        }
        if (fd >= 0) {
            char buf[16];
            ssize_t r = -1;
            /* lseek is a message of its own, so it needs its own bound
             * (not pread(): io_read rejects its xtype) */
            arm_timeout();
            if (lseek(fd, 0, SEEK_SET) == 0) {
                arm_timeout();
                r = read(fd, buf, sizeof buf - 1);
            }
            if (r > 0) {
                buf[r] = 0;
                speed = atoi(buf);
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
        fprintf(csv, "%ld,%lld,%lld,%d,%d,%d\n", n, (long long)(lateness / 1000),
                (long long)((t1 - t0) / 1000), speed, miss, state);

        if (n % 30 == 0) { /* 2 Hz text gauge */
            printf("\rSPEED %3d km/h  missed %ld/%ld   ", speed, missed, n);
            fflush(stdout);
        }
    }
    fclose(csv);
    printf("\nframes=%ld missed=%ld -> %s\n", frames, missed, out);
    return missed ? 2 : 0;
}
