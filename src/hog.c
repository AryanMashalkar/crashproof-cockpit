/*
 * hog.c - medium-priority CPU hog. Used to starve a low-priority service so the
 * priority-inversion scenario can be reproduced. Spins 500 ms, sleeps 500 ms,
 * so the rest of the system stays usable. Usage: hog [-p prio] [-s seconds]
 * STATUS: runs on QNX SDP 8.0 (QEMU x86_64).
 */
#include <errno.h>
#include <pthread.h>
#include <sched.h>
#include <stdio.h>
#include <stdlib.h>
#include <time.h>
#include <unistd.h>
#include <sys/neutrino.h>

int main(int argc, char **argv)
{
    int prio = 20, seconds = 10, c;
    while ((c = getopt(argc, argv, "p:s:")) != -1) {
        if (c == 'p') prio = atoi(optarg);
        else if (c == 's') seconds = atoi(optarg);
        else return EXIT_FAILURE;
    }
    ThreadCtl(_NTO_TCTL_RUNMASK, (void *)1); /* CPU 0: the hog must compete on one core */
    struct sched_param sp = { .sched_priority = prio };
    if (pthread_setschedparam(pthread_self(), SCHED_FIFO, &sp) != EOK)
        perror("pthread_setschedparam");
    printf("hog: prio %d for %d s\n", prio, seconds);
    for (int i = 0; i < seconds; i++) {
        struct timespec a, b;
        clock_gettime(CLOCK_MONOTONIC, &a);
        do clock_gettime(CLOCK_MONOTONIC, &b);
        while ((b.tv_sec - a.tv_sec) * 1000000000LL + b.tv_nsec - a.tv_nsec < 500000000LL);
        nanosleep(&(struct timespec){ 0, 500000000L }, NULL);
    }
    return EXIT_SUCCESS;
}
