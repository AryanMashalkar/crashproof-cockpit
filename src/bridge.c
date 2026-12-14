/*
 * bridge.c - live channel between the target and the host, over stdin/stdout.
 *
 * Every 100 ms prints one line per side:
 *   @@ <off|on> <frame> <speed> <state> <missed_total> <worst_lateness_us> <idle>
 * idle = reports in a row with no new frame. Counted here, so a slow serial link
 * cannot make a healthy side look frozen.
 * Reads commands, one per line: hog, kill, reset.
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
    int speed, state;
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
        int speed, missed, state;
        if (sscanf(line, "%ld,%ld,%ld,%d,%d,%d", &frame, &late, &read_us, &speed, &missed, &state) != 6)
            continue;
        s->frame = frame;
        s->speed = speed;
        s->state = state;
        s->missed += missed;
        if (late > worst) worst = late;
    }
    s->idle = s->frame == before ? s->idle + 1 : 0;
    printf("@@ %s %ld %d %d %ld %ld %ld\n", s->name, s->frame, s->speed, s->state, s->missed, worst, s->idle);
}

int main(void)
{
    ThreadCtl(_NTO_TCTL_RUNMASK, (void *)2); /* CPU 1 */
    struct sched_param sp = { .sched_priority = 40 };
    pthread_setschedparam(pthread_self(), SCHED_FIFO, &sp);

    struct side off = { .name = "off", .file = "/dev/shmem/off.csv" };
    struct side on = { .name = "on", .file = "/dev/shmem/on.csv" };
    char cmd[32];
    size_t len = 0;
    time_t flood_end = 0;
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
            else if (!strcmp(cmd, "kill"))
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
