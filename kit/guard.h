/*
 * guard.h - keep a QNX 8.0 client alive when the service it reads from is
 * starved or dies. Header only; copy it into your project.
 *
 * Define GUARD_HAM before including to get guard_restart_on_death()
 * (then link with -lham and have `ham` running).
 */
#ifndef GUARD_H
#define GUARD_H

#include <errno.h>
#include <pthread.h>
#include <sched.h>
#include <stdint.h>
#include <time.h>
#include <sys/neutrino.h>
#include <sys/siginfo.h>

/* Server: make a channel that lets your service borrow its client's priority.
 * That is the QNX default, and it is lost if _NTO_CHF_FIXED_PRIORITY is set. */
static inline int guard_channel(void)
{
    return ChannelCreate(_NTO_CHF_DISCONNECT);
}

/* The priority this thread runs at right now, inherited priority included.
 * Call it while handling a message to check that inheritance really works. */
static inline int guard_current_priority(void)
{
    struct sched_param sp;
    int policy;
    return pthread_getschedparam(pthread_self(), &policy, &sp) == EOK ? sp.sched_curpriority : -1;
}

/* Client: time out the next blocking send/reply. Use it to mark data stale.
 * Do not count on it to rescue a deadline: in our QEMU setup a MsgSend to a
 * starved server returned only after ~500 ms with a 16.7 ms timeout (cause not
 * known; see repro/). Priority inheritance is what kept frames on time. */
static inline void guard_timeout(uint64_t ns)
{
    TimerTimeout(CLOCK_MONOTONIC, _NTO_TIMEOUT_SEND | _NTO_TIMEOUT_REPLY, NULL, &ns, NULL);
}

#ifdef GUARD_HAM
#include <ha/ham.h>

/* Ask the High Availability Manager to start `command` and restart it whenever
 * it dies. `command` needs an absolute path. Returns 0, or -1 with errno set. */
static inline int guard_restart_on_death(const char *name, const char *command)
{
    if (ham_connect(0) == -1)
        return -1;
    /* pid -1: not running yet, HAM launches it */
    ham_entity_t *ent = ham_attach(name, 0, -1, command, 0);
    ham_condition_t *cond = ent ? ham_condition(ent, CONDDEATH, "death", HREARMAFTERRESTART) : NULL;
    int ok = cond && ham_action_restart(cond, "restart", command, HREARMAFTERRESTART);
    ham_disconnect(0);
    return ok ? 0 : -1;
}
#endif

#endif
