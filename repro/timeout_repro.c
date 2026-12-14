/* Minimal check: client prio 30, server prio 10, hog prio 20, one CPU.
 * How long does a MsgSend with a 16.7 ms TimerTimeout take to return? */
#include <errno.h>
#include <pthread.h>
#include <sched.h>
#include <stdio.h>
#include <time.h>
#include <sys/neutrino.h>
#include <sys/siginfo.h>

static int64_t now_ns(void)
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return t.tv_sec * 1000000000LL + t.tv_nsec;
}

static void set_prio(int p)
{
    struct sched_param sp = { .sched_priority = p };
    pthread_setschedparam(pthread_self(), SCHED_FIFO, &sp);
    ThreadCtl(_NTO_TCTL_RUNMASK, (void *)1);
}

static void *server(void *arg)
{
    set_prio(10);
    int chid = *(int *)arg;
    char m[8];
    for (;;) {
        int rcv = MsgReceive(chid, m, sizeof m, NULL);
        if (rcv > 0) MsgReply(rcv, EOK, m, sizeof m);
    }
    return NULL;
}

static void *hog(void *arg)
{
    set_prio(20);
    for (;;) {
        int64_t end = now_ns() + 500000000LL;
        while (now_ns() < end) { }
        nanosleep(&(struct timespec){ 0, 500000000L }, NULL);
    }
    return arg;
}

static void trial(const char *name, unsigned flags)
{
    static int chid[2];
    static int n;
    chid[n] = ChannelCreate(flags);
    pthread_t t;
    pthread_create(&t, NULL, server, &chid[n]);
    int coid = ConnectAttach(0, 0, chid[n], _NTO_SIDE_CHANNEL, 0);
    n++;
    int64_t worst = 0, worst_sleep = 0;
    int timeouts = 0;
    for (int i = 0; i < 200; i++) {
        char m[8] = { 0 };
        uint64_t ns = 16666667;
        int64_t a = now_ns();
        TimerTimeout(CLOCK_MONOTONIC, _NTO_TIMEOUT_SEND | _NTO_TIMEOUT_REPLY, NULL, &ns, NULL);
        if (MsgSend(coid, m, sizeof m, m, sizeof m) == -1 && errno == ETIMEDOUT) timeouts++;
        int64_t d = now_ns() - a;
        if (d > worst) worst = d;
        a = now_ns(); /* control: does a plain 16.7 ms sleep wake on time? */
        nanosleep(&(struct timespec){ 0, 16666667L }, NULL);
        d = now_ns() - a;
        if (d > worst_sleep) worst_sleep = d;
    }
    printf("REPRO %s: worst %lld us, timeouts %d of 200, worst plain sleep %lld us\n", name,
           (long long)(worst / 1000), timeouts, (long long)(worst_sleep / 1000));
}

int main(void)
{
    set_prio(30);
    pthread_t h;
    pthread_create(&h, NULL, hog, NULL);
    trial("fixed_priority", _NTO_CHF_FIXED_PRIORITY);
    trial("inheritance", 0);
    return 0;
}
