/*
 * sensor.c - a second program using kit/guard.h: a parking sensor that an alarm
 * reads 20 times a second while other work floods the CPU. Runs once on a
 * fixed-priority channel and once on guard_channel() (the QNX default), and
 * guard_current_priority() reports the priority the sensor really served at.
 *
 * STATUS: runs on QNX SDP 8.0 (QEMU x86_64): bash bench-qemu.sh example
 */
#include <errno.h>
#include <pthread.h>
#include <sched.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <time.h>
#include <sys/neutrino.h>
#include "../kit/guard.h"

#define READS 100
#define SLOW_MS 20

static volatile int flooding;
static volatile int served_at; /* priority while handling the last read */

static int64_t now_ns(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (int64_t)ts.tv_sec * 1000000000LL + ts.tv_nsec;
}

/* Everything shares CPU 0, so the flood really competes with the sensor. */
static void run_at(int prio)
{
    struct sched_param sp = { .sched_priority = prio };
    ThreadCtl(_NTO_TCTL_RUNMASK, (void *)1);
    if (pthread_setschedparam(pthread_self(), SCHED_FIFO, &sp) != EOK) {
        perror("pthread_setschedparam");
        exit(EXIT_FAILURE);
    }
}

static void *sensor(void *arg)
{
    int chid = *(int *)arg, msg;
    run_at(10);
    for (;;) {
        rcvid_t rcvid = MsgReceive(chid, &msg, sizeof msg, NULL);
        if (rcvid == -1) return NULL; /* channel destroyed: run is over */
        int distance_cm = 42;
        served_at = guard_current_priority();
        MsgReply(rcvid, EOK, &distance_cm, sizeof distance_cm);
    }
}

static void *flood(void *arg)
{
    (void)arg;
    run_at(20);
    while (flooding) {
        for (int64_t end = now_ns() + 500000000LL; flooding && now_ns() < end;) {}
        nanosleep(&(struct timespec){ 0, 500000000L }, NULL);
    }
    return NULL;
}

static void measure(const char *name, int chid)
{
    pthread_t server, hog;
    int coid, msg = 0, reply, slow = 0;
    int64_t worst = 0;
    if (chid == -1 || (coid = ConnectAttach(0, 0, chid, _NTO_SIDE_CHANNEL, 0)) == -1) {
        perror("channel");
        exit(EXIT_FAILURE);
    }
    pthread_create(&server, NULL, sensor, &chid);
    /* the service is up and waiting before the flood starts, as in real life */
    if (MsgSend(coid, &msg, sizeof msg, &reply, sizeof reply) == -1) { perror("MsgSend"); exit(EXIT_FAILURE); }
    flooding = 1;
    pthread_create(&hog, NULL, flood, NULL);
    for (int i = 0; i < READS; i++) {
        nanosleep(&(struct timespec){ 0, 50000000L }, NULL);
        int64_t t0 = now_ns();
        if (MsgSend(coid, &msg, sizeof msg, &reply, sizeof reply) == -1) {
            perror("MsgSend");
            exit(EXIT_FAILURE);
        }
        int64_t took = now_ns() - t0;
        if (took > worst) worst = took;
        slow += took > SLOW_MS * 1000000LL;
    }
    flooding = 0;
    pthread_join(hog, NULL);
    ConnectDetach(coid);
    ChannelDestroy(chid);
    pthread_join(server, NULL);
    printf("%-16s served at priority %d, worst read %4lld ms, %d of %d reads over %d ms\n",
           name, served_at, (long long)(worst / 1000000), slow, READS, SLOW_MS);
}

int main(void)
{
    run_at(30); /* the alarm */
    measure("fixed priority:", ChannelCreate(_NTO_CHF_FIXED_PRIORITY));
    measure("guard_channel():", guard_channel());
    return EXIT_SUCCESS;
}
