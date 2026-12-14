/*
 * vehicle_speed.c - resource manager that serves /dev/vehicle/speed.
 * Reading it returns three numbers as text:
 *   speed     simulated vehicle speed, km/h
 *   priority  the priority this thread is running at while it serves the read,
 *             so inherited priority is measured rather than assumed
 *   brake_ms  milliseconds since the brake pedal was pressed, -1 if it was not
 *             (pressed = a CLOCK_MONOTONIC ns value in /dev/shmem/brake)
 *
 *   obstacle  id, blocked-lane mask and age in ms of the last obstacle dropped
 *             ("ns mask id" in /dev/shmem/obstacle), 0 0 -1 if there is none
 *
 * Usage: vehicle_speed [-p prio] [-f] [-n path]
 *   -p prio  run the service thread at this SCHED_FIFO priority (default 10)
 *   -f       create the channel with _NTO_CHF_FIXED_PRIORITY, which turns
 *            OFF priority inheritance from the client (the "protection off" case)
 *
 * STATUS: runs on QNX SDP 8.0 (QEMU x86_64).
 */
#include <errno.h>
#include <fcntl.h>
#include <stdint.h>
#include <pthread.h>
#include <sched.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include <sys/iofunc.h>  /* before dispatch.h, else RESMGR_OCB_T is void */
#include <sys/dispatch.h>
#include <sys/neutrino.h>
#include <sys/stat.h>
#include "../kit/guard.h"

static resmgr_connect_funcs_t connect_funcs;
static resmgr_io_funcs_t io_funcs;
static iofunc_attr_t attr;

static int64_t now_ns(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (int64_t)ts.tv_sec * 1000000000LL + ts.tv_nsec;
}

/* Milliseconds since the last brake press, -1 if there was none. */
static int64_t brake_age_ms(void)
{
    char buf[24] = { 0 };
    int fd = open("/dev/shmem/brake", O_RDONLY);
    if (fd == -1) return -1;
    ssize_t r = read(fd, buf, sizeof buf - 1);
    close(fd);
    return r <= 0 ? -1 : (now_ns() - atoll(buf)) / 1000000;
}

/* Cruise near 72 km/h. A press brakes at 8 m/s2 to a stop in 2.5 s,
 * holds until 3 s, then pulls away and is back at cruise by 6 s. */
static int sim_speed(int64_t age)
{
    if (age >= 0 && age < 2500) return (int)(72 - age * 72 / 2500);
    if (age >= 2500 && age < 3000) return 0;
    if (age >= 3000 && age < 6000) return (int)((age - 3000) * 72 / 3000);
    int ms = (int)(now_ns() / 1000000 % 4000); /* slight drift, so a freeze is visible */
    return 70 + (ms < 2000 ? ms : 4000 - ms) / 500;
}

/* The lamp stays lit until the car has stopped. */
static int brake_ms(int64_t age)
{
    return age >= 0 && age < 2500 ? (int)age : -1;
}

static void obstacle(int *id, int *mask, int64_t *age)
{
    char buf[48] = { 0 };
    long long ns;
    *id = *mask = 0;
    *age = -1;
    int fd = open("/dev/shmem/obstacle", O_RDONLY);
    if (fd == -1) return;
    ssize_t r = read(fd, buf, sizeof buf - 1);
    close(fd);
    if (r > 0 && sscanf(buf, "%lld %d %d", &ns, mask, id) == 3)
        *age = (now_ns() - ns) / 1000000;
}

static int io_read(resmgr_context_t *ctp, io_read_t *msg, RESMGR_OCB_T *ocb)
{
    static char buf[64]; /* static: the reply is sent after we return */
    int status = iofunc_read_verify(ctp, msg, ocb, NULL);
    if (status != EOK)
        return status;
    if ((msg->i.xtype & _IO_XTYPE_MASK) != _IO_XTYPE_NONE)
        return ENOSYS;

    int64_t age = brake_age_ms();
    int id, mask;
    int64_t obs_age;
    obstacle(&id, &mask, &obs_age);
    int n = snprintf(buf, sizeof buf, "%d %d %d %d %d %lld\n", sim_speed(age), guard_current_priority(),
                     brake_ms(age), id, mask, (long long)obs_age);
    int off = (int)ocb->offset;
    int nbytes = off >= n ? 0 : n - off;
    if (nbytes > (int)msg->i.nbytes)
        nbytes = (int)msg->i.nbytes;

    _IO_SET_READ_NBYTES(ctp, nbytes);
    if (nbytes > 0) {
        SETIOV(ctp->iov, buf + off, nbytes);
        ocb->offset += nbytes;
        return _RESMGR_NPARTS(1);
    }
    return _RESMGR_NPARTS(0);
}

int main(int argc, char **argv)
{
    int prio = 10, fixed = 0, c;
    const char *path = "/dev/vehicle/speed";
    while ((c = getopt(argc, argv, "p:fn:")) != -1) {
        if (c == 'p') prio = atoi(optarg);
        else if (c == 'f') fixed = 1;
        else if (c == 'n') path = optarg;
        else return EXIT_FAILURE;
    }

    ThreadCtl(_NTO_TCTL_RUNMASK, (void *)1); /* CPU 0: the hog must compete on one core */
    struct sched_param sp = { .sched_priority = prio };
    if (pthread_setschedparam(pthread_self(), SCHED_FIFO, &sp) != EOK)
        perror("pthread_setschedparam");

    int chid = fixed ? ChannelCreate(_NTO_CHF_DISCONNECT | _NTO_CHF_FIXED_PRIORITY) : guard_channel();
    if (chid == -1) { perror("ChannelCreate"); return EXIT_FAILURE; }
    dispatch_t *dpp = dispatch_create_channel(chid, 0);
    if (dpp == NULL) { perror("dispatch_create_channel"); return EXIT_FAILURE; }

    iofunc_func_init(_RESMGR_CONNECT_NFUNCS, &connect_funcs,
                     _RESMGR_IO_NFUNCS, &io_funcs);
    io_funcs.read = io_read;
    iofunc_attr_init(&attr, S_IFCHR | 0444, NULL, NULL);

    resmgr_attr_t rattr;
    memset(&rattr, 0, sizeof rattr);
    if (resmgr_attach(dpp, &rattr, path, _FTYPE_ANY, 0,
                      &connect_funcs, &io_funcs, &attr) == -1) {
        perror("resmgr_attach");
        return EXIT_FAILURE;
    }
    printf("vehicle_speed: up, prio=%d, inheritance=%s\n", prio,
           fixed ? "OFF (_NTO_CHF_FIXED_PRIORITY)" : "ON (default)");

    dispatch_context_t *ctp = dispatch_context_alloc(dpp);
    for (;;) {
        if ((ctp = dispatch_block(ctp)) == NULL) { perror("dispatch_block"); break; }
        dispatch_handler(ctp);
    }
    return EXIT_FAILURE;
}
