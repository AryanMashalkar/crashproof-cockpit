# Keep a QNX 8.0 display alive when its data service is starved or dies

About 15 minutes. You need QNX SDP 8.0 and a target (QEMU is enough).

You have a display that must update on time, and a service it reads from. Two things go
wrong: a busier task starves the service, or the service crashes. This tutorial fixes both
and shows you how to check that the fix works.

## 1. See the problem

Priorities: display 30, CPU flood 20, service 10. The display outranks the flood, but it is
waiting on a service that does not. This is priority inversion.

In our run, one 8 second flood made an unprotected dashboard miss 232 frames.

## 2. Let the service borrow priority

QNX message passing raises the server to the priority of the client that sends to it. You
get this by default. You lose it if the channel has `_NTO_CHF_FIXED_PRIORITY`.

```c
#include "guard.h"

int chid = guard_channel();                      /* inheritance stays on */
dispatch_t *dpp = dispatch_create_channel(chid, 0);
```

Then attach your resource manager to `dpp` as usual.

## 3. Prove it, do not assume it

Inside your read handler, ask what priority you are running at:

```c
printf("serving at %d\n", guard_current_priority());
```

With inheritance on you see the client's priority (30 here). With it off you see your own (10).

## 4. Mark stale data

```c
guard_timeout(16666667);                         /* one frame at 60 Hz */
ssize_t r = read(fd, buf, sizeof buf);
if (r == -1 && errno == ETIMEDOUT) { /* show STALE */ }
```

Test its limit on your target. In our QEMU setup, a `MsgSend` with a 16.7 ms timeout to a
starved server returned only after about 500 ms, while a plain sleep on the same thread woke
within 25 ms. We have not found the cause. `repro/timeout_repro.c` reproduces it. What kept
our frames on time was priority inheritance, not the timeout.

## 5. Restart the service when it dies

Start `ham`, then:

```c
#define GUARD_HAM
#include "guard.h"

guard_restart_on_death("vehicle_speed", "/system/bin/vehicle_speed -p 10");
```

Link with `-lham`. On the client, close the file descriptor when a read fails and open the
device path again on the next frame. HAM brings the path back.

## 6. Check your work

Flood the CPU and kill the service while the display runs:

```sh
./hog -p 20 -s 10 &
slay -f -s KILL vehicle_speed
```

Count the frames that finished after their deadline. Ours: 0 missed under the flood, and one
frame without signal across the restart.

Full working example: the rest of this repository.
