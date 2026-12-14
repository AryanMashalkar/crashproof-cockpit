# Crash-Proof Cockpit (QNX 8.0)

Work in progress for the QNX Global Hackathon 2026, Automotive & Mobility.

A 60 Hz instrument-cluster loop reads vehicle speed from a QNX resource manager
(`/dev/vehicle/speed`) over native message passing. The same attack is run with
a protection off and on, and the cluster's frame lateness is logged to CSV.

**Status:** runs on QNX SDP 8.0, QEMU x86_64. Off/on measured: priority inheritance and HAM restart of `vehicle_speed`. Raspberry Pi not tested.

| QNX feature | File | Function |
|---|---|---|
| Resource manager `/dev/vehicle/speed` | `src/vehicle_speed.c` | `main`, `io_read` |
| Priority inheritance toggle (`_NTO_CHF_FIXED_PRIORITY`) | `src/vehicle_speed.c` | `main` |
| Timer pulse + `MsgReceivePulse` frame loop | `src/cluster.c` | `main` |
| Deadline / lateness measurement | `src/cluster.c` | `main` |
| `TimerTimeout` marks a read stale (measured: a starved read still returns ~486 ms late; priority inheritance is what keeps frames) | `src/cluster.c` | `arm_timeout` |
| High Availability Manager restart | `src/ham_guard.c` | `main` |

Target: QNX SDP 8.0, QEMU (x86_64) first, Raspberry Pi 4B if hardware is available.
Build: `source ~/qnx800/qnxsdp-env.sh && make ARCH=x86_64`.
Run on the target (as root): `sh run.sh <bin dir>`, then on the host `python3 plot.py off.csv on.csv`.

## Live demo (Break My Cockpit)

In WSL, after `make`: `bash ../bench-qemu.sh live`, then open http://localhost:8000.
Both speedometers run in one QNX VM. The buttons flood the CPU or kill the speed
service; the page marks a side STALE when its frames stop arriving.

Host parser check: `python3 -m unittest test_live`
