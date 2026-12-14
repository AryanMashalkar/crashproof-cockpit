/*
 * bridge.c - live channel between the target and the host, over stdin/stdout.
 *
 * Every 100 ms prints one line per side:
 *   @@ <off|on> <frame> <speed> <state> <missed_total> <worst_lateness_us> <idle>
 *      <service_priority> <brake_lamp> <brake_delay_ms>
 * idle = reports in a row with no new frame. Counted here, so a slow serial link
 * cannot make a healthy side look frozen.
 * brake_delay_ms = how long after the press the lamp first lit, -1 if it has not.
 * Reads commands, one per line: hog, kill, brake, reset, rogue, obs1..obs7.
 *
 * Runs on CPU 1 above everything else, so reporting never disturbs the
 * experiment on CPU 0.
 */
#include <poll.h>
#include <pthread.h>
#include <sched.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <time.h>
#include <sys/neutrino.h>

struct side {
    const char *name, *file;
    FILE *f;
    long frame, missed, idle;
    int prio, lamp, delay, last_ms;
    int speed, state, obs_id, car_lane;
    long obs_ms;
};

static void report(struct side *s)
{
    if (!s->f && !(s->f = fopen(s->file, "r")))
        return;
    char line[96];
    long worst = 0, pos, before = s->frame;
    clearerr(s->f);
    while (pos = ftell(s->f), fgets(line, sizeof line, s->f)) {
        if (!strchr(line, '\n')) { /* half-written row: read it next time */
            fseek(s->f, pos, SEEK_SET);
            break;
        }
        long frame, late, read_us;
        int speed, missed, state, prio, ms, obs_id, car_lane;
        long obs_ms;
        if (sscanf(line, "%ld,%ld,%ld,%d,%d,%d,%d,%d,%d,%d,%ld", &frame, &late, &read_us, &speed, &missed, &state,
                   &prio, &ms, &obs_id, &car_lane, &obs_ms) != 11)
            continue;
        s->frame = frame;
        s->speed = speed;
        s->state = state;
        s->obs_id = obs_id;
        s->car_lane = car_lane;
        s->obs_ms = obs_ms;
        s->missed += missed;
        if (state == 0) { /* a failed read says nothing about priority or brake */
            s->prio = prio;
            s->lamp = ms >= 0;
            if (ms >= 0 && (s->last_ms < 0 || ms < s->last_ms))
                s->delay = ms; /* first frame that saw this press */
            s->last_ms = ms;
        }
        if (late > worst) worst = late;
    }
    s->idle = s->frame == before ? s->idle + 1 : 0;
    printf("@@ %s %ld %d %d %ld %ld %ld %d %d %d %d %d %ld\n", s->name, s->frame, s->speed, s->state, s->missed, worst, s->idle,
           s->prio, s->lamp, s->delay, s->obs_id, s->car_lane, s->obs_ms);
}

int main(void)
{
    ThreadCtl(_NTO_TCTL_RUNMASK, (void *)2); /* CPU 1 */
    struct sched_param sp = { .sched_priority = 40 };
    pthread_setschedparam(pthread_self(), SCHED_FIFO, &sp);

    struct side off = { .name = "off", .file = "/dev/shmem/off.csv", .delay = -1, .last_ms = -1, .car_lane = 1, .obs_ms = -1 };
    struct side on = { .name = "on", .file = "/dev/shmem/on.csv", .delay = -1, .last_ms = -1, .car_lane = 1, .obs_ms = -1 };
    int obs_seq = 0;
    char cmd[32];
    size_t len = 0;
    time_t flood_end = 0, rogue_end = 0;
    for (;;) {
        struct pollfd p = { .fd = STDIN_FILENO, .events = POLLIN };
        if (poll(&p, 1, 100) > 0) {
            char ch;
            if (read(STDIN_FILENO, &ch, 1) != 1)
                break;
            if (ch != '\n' && ch != '\r') {
                if (len < sizeof cmd - 1) cmd[len++] = ch;
                continue;
            }
            cmd[len] = 0;
            len = 0;
            /* fixed strings only: host input never reaches the shell */
            if (!strcmp(cmd, "hog")) {
                if (time(NULL) >= flood_end) { /* stacked floods never let up */
                    system("/system/bin/hog -p 20 -s 8 >/dev/null &");
                    flood_end = time(NULL) + 8;
                }
            }
            else if (!strcmp(cmd, "rogue")) {
                if (time(NULL) >= rogue_end) { /* same app, same root user, both sides */
                    system("on -T rogue_t /system/bin/rogue /dev/vehicle/speed_off &");
                    system("on -T rogue_t /system/bin/rogue /dev/vehicle/speed_on &");
                    rogue_end = time(NULL) + 10;
                }
            }
            else if (!strcmp(cmd, "brake")) {
                struct timespec now;
                clock_gettime(CLOCK_MONOTONIC, &now);
                off.delay = on.delay = off.last_ms = on.last_ms = -1;
                FILE *f = fopen("/dev/shmem/brake", "w");
                if (f) {
                    fprintf(f, "%lld", now.tv_sec * 1000000000LL + now.tv_nsec);
                    fclose(f);
                }
            } else if (!strncmp(cmd, "obs", 3) && cmd[3] >= '1' && cmd[3] <= '7' && !cmd[4]) {
                struct timespec now;
                clock_gettime(CLOCK_MONOTONIC, &now);
                FILE *f = fopen("/dev/shmem/obstacle", "w");
                if (f) {
                    fprintf(f, "%lld %d %d", now.tv_sec * 1000000000LL + now.tv_nsec, cmd[3] - '0', ++obs_seq);
                    fclose(f);
                }
            } else if (!strcmp(cmd, "kill"))
                system("slay -f -s KILL vehicle_speed");
            else if (!strcmp(cmd, "reset") && off.state == 2) /* HAM restarts only the protected side */
                system("/system/bin/vehicle_speed -p 10 -f -n /dev/vehicle/speed_off >/dev/null &");
        } else {
            report(&off);
            report(&on);
            fflush(stdout);
        }
    }
    return EXIT_SUCCESS;
}
