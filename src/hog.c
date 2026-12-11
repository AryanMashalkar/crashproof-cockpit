/*
 * hog.c - medium-priority CPU hog. Used to starve a low-priority service so the
 * priority-inversion scenario can be reproduced. Usage: hog [-p prio]
 * STATUS: written, NOT yet compiled or run on QNX.
 */
#include <errno.h>
#include <pthread.h>
#include <sched.h>
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>

int main(int argc, char **argv)
{
    int prio = 20, c;
    while ((c = getopt(argc, argv, "p:")) != -1) {
        if (c == 'p') prio = atoi(optarg);
        else return EXIT_FAILURE;
    }
    struct sched_param sp = { .sched_priority = prio };
    if (pthread_setschedparam(pthread_self(), SCHED_FIFO, &sp) != EOK)
        perror("pthread_setschedparam");
    printf("hog: spinning at prio %d\n", prio);
    volatile unsigned long x = 0;
    for (;;) x++;
}
