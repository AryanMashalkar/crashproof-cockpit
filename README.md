# Crash-Proof Cockpit (QNX 8.0)

Work in progress for the QNX Global Hackathon 2026, Automotive & Mobility.

A 60 Hz instrument-cluster loop reads vehicle speed from a QNX resource manager
(`/dev/vehicle/speed`) over native message passing. The same attack is run with
a protection off and on, and the cluster's frame lateness is logged to CSV.

**Status: code written, not yet compiled or run on QNX.** Nothing here is claimed to work yet.

| QNX feature | File | Function |
|---|---|---|
| Resource manager `/dev/vehicle/speed` | `src/vehicle_speed.c` | `main`, `io_read` |
| Priority inheritance toggle (`_NTO_CHF_FIXED_PRIORITY`) | `src/vehicle_speed.c` | `main` |
| Timer pulse + `MsgReceivePulse` frame loop | `src/cluster.c` | `main` |
| Deadline / lateness measurement | `src/cluster.c` | `main` |

Target: QNX SDP 8.0, QEMU (x86_64) first, Raspberry Pi 4B if hardware is available.
Build: `source ~/qnx800/qnxsdp-env.sh && make ARCH=x86_64`.
