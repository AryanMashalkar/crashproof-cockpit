<div align="center">

# Break My Cockpit

### One flag decides whether your brake light works.

Two car dashboards run on **one QNX 8.0 system**. Attack both. Only one keeps working.

[![QNX SDP 8.0](https://img.shields.io/badge/QNX-SDP%208.0-orange)](#build-and-run)
[![Target](https://img.shields.io/badge/target-QEMU%20x86__64-blue)](#build-and-run)
[![Language](https://img.shields.io/badge/language-C%20%2B%20Python-lightgrey)](src)
[![License: MIT](https://img.shields.io/badge/license-MIT-green)](LICENSE)

[![Watch the 2 minute demo](docs/images/demo-thumbnail.jpg)](https://youtu.be/Nn_kqllb6TU)

**[Watch the demo](https://youtu.be/Nn_kqllb6TU)** · **[Try it in your browser](https://aryanmashalkar.github.io/crashproof-cockpit/)** · **[Play the Road Test game](https://aryanmashalkar.github.io/crashproof-cockpit/game.html?practice)** · **[Tutorial](TUTORIAL.md)**

*QNX Global Hackathon 2026, Automotive & Mobility*

</div>

## Why

A dashboard depends on small services: one reads the speed, another lights the brake lamp. If a
less important task starves one, it crashes, or an app you installed pretends to be it, the
driver sees a frozen or false speed, or a brake lamp that comes on too late. This project makes
that visible, and shows how much of the fix is already inside QNX: **priority inheritance**,
the **High Availability Manager** and **security policy**.

**Who it is for:** you write a QNX service that a safety display reads, such as speed, brake or
parking distance. Copy [`kit/guard.h`](kit/guard.h), follow [TUTORIAL.md](TUTORIAL.md), and
attack your own design the same way.

## See it

| | | |
|---|---|---|
| [![Swerve](docs/images/g1-swerve.jpg)](docs/images/g1-swerve.jpg)<br>**Swerve.** QNX steers both cars into a free lane. | [![Flood](docs/images/g2-flood.jpg)](docs/images/g2-flood.jpg)<br>**Flood + roadblock.** 285 ms vs 4 ms. One car crashes. | [![Brake](docs/images/g3-brake.jpg)](docs/images/g3-brake.jpg)<br>**Brake lamp** 282 ms vs 1 ms in the lab view. |
| [![Kill](docs/images/g4-kill.jpg)](docs/images/g4-kill.jpg)<br>**Kill the service.** Left stays dead, right is restarted by HAM. | [![Rogue](docs/images/g5-rogue.jpg)](docs/images/g5-rogue.jpg)<br>**Rogue app.** Left reads 240 km/h, right refuses it. | [![Policy](docs/images/g6-policy.jpg)](docs/images/g6-policy.jpg)<br>**One policy line** decides it. Real output: `Permission denied`. |
| [![Phone](docs/images/g7-phone.jpg)](docs/images/g7-phone.jpg)<br>**From a phone.** Screen recording of a phone driving the live demo. | [![1000 presses](docs/images/g8-numbers.jpg)](docs/images/g8-numbers.jpg)<br>**1000 brake presses:** 313 late vs 0. | [![Built on QNX](docs/images/g9-built.jpg)](docs/images/g9-built.jpg)<br>**Built on QNX:** resmgr, inheritance, HAM, policy. |

All images are frames of the live run in QEMU, not mock-ups.

## Try it and test it

| Want to | Do this | Needs QNX? |
|---|---|---|
| Watch a recording of a real QNX run | [https://aryanmashalkar.github.io/crashproof-cockpit/](https://aryanmashalkar.github.io/crashproof-cockpit/) (or open `live.html`) | No |
| Play the Road Test game on simulated delays | [https://aryanmashalkar.github.io/crashproof-cockpit/game.html?practice](https://aryanmashalkar.github.io/crashproof-cockpit/game.html?practice) | No |
| Run the real thing | `bash bench-qemu.sh live`, then open http://localhost:8000 (see [Build and run](#build-and-run)) | Yes |
| Attack from your phone | `bash bench-qemu.sh live --lan`, open the `phone:` URL it prints | Yes |
| Check the code logic | `python3 -m unittest test_live` | No |
| Check the decisions on the running target | `python3 check_live.py` | Yes |
| Reproduce the 1000-press numbers | `python3 repeat.py 1000` (about 3 hours) | Yes |

**Road Test game:** with the live demo running, open http://localhost:8000/game.html. You drop
obstacles and flood the CPU; QNX decides whether each car changes lane or brakes (`src/cluster.c`).
The road and physics are simulated: 72 km/h, wall 29 m ahead at the press, 8 m/s² braking. Each car
brakes only after its measured QNX brake lamp delay; a delay over 200 ms hits the wall.

## Measured (QNX SDP 8.0, QEMU x86_64)

| Under the same attack | No protection | Protected |
|---|---|---|
| Frames missed in one flood | 232 | 0 |
| Brake lamp lit after | 413 ms | 8 ms |
| Service priority while serving | 10 | 30 |
| After the service is killed | no signal until a person restarts it | HAM restarts it, 1 frame lost |

Brake and priority figures come from the recorded run in `replay.js`.
The 30 s benchmark (`results/`) misses about 290 of 1800 frames without protection and 0 with it.
These are virtual-machine measurements. They are not a safety certification.

## Not one lucky run: 1000 brake presses under flood

Each press lands at a random moment inside a CPU flood (`repeat.py`; raw data in
`results/brake-trials.csv`).

| Brake lamp delay | No protection | Protected |
|---|---|---|
| Median | 17 ms | 7 ms |
| Worst | 512 ms | 17 ms |
| Later than 200 ms (hits the simulated wall) | 313 of 1000 | 0 of 1000 |

Without protection the lamp is usually on time, and about 3 presses in 10 are later than 200 ms.
The recorded run above shows one of those late presses.

## The rogue app

"Install a rogue app" starts the same hostile program twice, as root, once per side
(`src/rogue.c`). It tries to register itself as the speed service, then kills the real one.

| | No protection | Protected |
|---|---|---|
| Take over the speed path | succeeds, the dashboard reads 240 km/h | `Permission denied` |
| Kill the real service | succeeds | succeeds, HAM restarts it |

The difference is one line of QNX security policy (`secpol.txt`): the app's type may register
`speed_off` and has no such line for `speed_on`. The policy does not stop the kill.

## A second program

`examples/sensor.c` is a parking sensor read 20 times a second under a CPU flood, once on a
fixed-priority channel and once on `guard_channel()` (the QNX default). The header's
`guard_current_priority()` shows the priority the sensor really served at, which is how you
catch the wrong flag. `bash bench-qemu.sh example`, three runs, 100 reads each:

| | Fixed priority | `guard_channel()` |
|---|---|---|
| Served at priority | 10 | 30 |
| Worst read | 474 to 491 ms | under 1 ms |
| Reads over 20 ms | 10 of 100 | 0 of 100 |

## Attack it from a phone

`bash bench-qemu.sh live --lan` prints a link with a random key. A phone on the same network
gets attack buttons only; without the key the laptop refuses it. Traffic is plain HTTP, so use
a network you trust. Your firewall (and WSL mirrored networking) must allow port 8000 in. The
access rules were tested from the laptop itself. A tap from a real phone has driven the live
dashboards.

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
| Security policy (`secpolcompile`, `secpolpush`, `on -T`, `allow_attach`) | `secpol.txt`, `live.sh` |
| Thread affinity (`ThreadCtl` runmask) | all target programs |

## Is the unprotected side rigged?

It runs the same binaries, at the same priorities, in the same VM, under the same flood.
We made it weak on purpose, to show what each design choice costs. It differs in three ways
(see `live.sh` and `secpol.txt`):

1. Its service creates the channel with `_NTO_CHF_FIXED_PRIORITY` (`-f`), which turns priority
   inheritance off. Inheritance is the QNX default, so this shows what a design loses without it.
2. HAM does not watch it, so nothing restarts it.
3. The security policy lets an untrusted app register its path.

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
bash bench-qemu.sh example  # the second program
python3 -m unittest test_live
python3 record.py           # with the live demo running: rewrites replay.js
python3 repeat.py 1000      # with the live demo running: brake trials, about 3 hours
python3 check_live.py       # with the live demo running: checks decisions and attacks
```

## Limits

* Simulated speed and brake signals, not a CAN bus.
* Live updates sometimes pause for about 3 s under the flood. This is the serial link to the
  browser: the target keeps counting frames. The page says when the link is late.
* Raspberry Pi not tested.
* Demo security policy: our own services share the `default` type. A production policy gives
  each service its own type.

MIT licence.
