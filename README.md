# Break My Cockpit (QNX 8.0)

Two car dashboards on one QNX system. Attack both. Only one keeps working.

QNX Global Hackathon 2026, Automotive & Mobility.

**See it without QNX:** open `live.html` in a browser. It replays a recording of a real run.

The road above each dashboard is simulated (72 km/h, wall 29 m ahead at the press, 8 m/s² braking).
Each car brakes only after its measured QNX brake lamp delay; a delay over 200 ms hits the wall.

## Measured (QNX SDP 8.0, QEMU x86_64)

| Under the same attack | No protection | Protected |
|---|---|---|
| Frames missed in one flood | 235 | 0 |
| Brake lamp lit after | 404 ms | 5 ms |
| Service priority while serving | 10 | 30 |
| After the service is killed | no signal until a person restarts it | HAM restarts it, 1 frame lost |

Brake and priority figures come from the recorded run in `replay.js`.
The 30 s benchmark (`results/`) misses about 290 of 1800 frames without protection and 0 with it.
These are virtual-machine measurements. They are not a safety certification.

## How it works

`vehicle_speed` is a resource manager. `cluster` reads it 60 times a second at priority 30.
The service's own priority is 10, and a CPU flood runs at 20.

* **Protected:** the channel keeps priority inheritance, so the service runs at 30 while it
  serves the dashboard, above the flood. HAM restarts it when it dies.
* **No protection:** the channel is created with `_NTO_CHF_FIXED_PRIORITY`, so the service
  stays at 10, under the flood. Nothing restarts it.

Both sides run in the same VM, pinned to CPU 0. The bridge that reports to the browser is
pinned to CPU 1 so that reporting does not disturb the experiment.

| QNX feature | Where |
|---|---|
| Resource manager, native message passing | `src/vehicle_speed.c` |
| Priority inheritance, on and off | `src/vehicle_speed.c`, `kit/guard.h` |
| Timer pulses and `MsgReceivePulse` frame loop | `src/cluster.c` |
| `TimerTimeout` (marks data stale; in our setup it returned late on a starved server, see `repro/`) | `kit/guard.h`, `repro/` |
| High Availability Manager restart | `kit/guard.h`, `src/ham_guard.c` |
| Thread affinity (`ThreadCtl` runmask) | all target programs |

## Reuse it

`kit/guard.h` is a header you can copy. [TUTORIAL.md](TUTORIAL.md) walks through it.

## Build and run

Needs QNX SDP 8.0 in `~/qnx800` with the High Availability package, QEMU with KVM, and
Python 3. Tested in WSL Ubuntu 24.04. Toolchain: `qcc -Vgcc_ntox86_64`.

```sh
source ~/qnx800/qnxsdp-env.sh
make                        # ARCH=aarch64le also builds; never run on hardware
bash bench-qemu.sh live     # then open http://localhost:8000
bash bench-qemu.sh          # benchmark: results/off.csv, on.csv, lateness.svg
python3 -m unittest test_live
python3 record.py           # with the live demo running: rewrites replay.js
```

## Limits

* Simulated speed and brake signals, not a CAN bus.
* Live updates sometimes pause for about 3 s under the flood. This is the serial link to the
  browser: the target keeps counting frames. The page says when the link is late.
* Raspberry Pi not tested.

MIT licence.
