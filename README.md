# QNX-Scope

**Zero-Overhead Real-Time Microkernel Telemetry, IPC Determinism Oscilloscope & Priority Inheritance Lab for QNX Neutrino 8.0**

Built for the **QNX Global Hackathon 2026** (*Developer Tooling and Host Tools* · *Best Use of QNX-specific Technologies* · *Best Codelab or Tutorial*).

![QNX-Scope Live on QNX Neutrino 8.0.0 — 10.1x Faster with QNX Priority Inheritance](docs/screenshots/qnx8-live-pi-guard.png)

> **Verified Live on QNX Neutrino 8.0.0 (`x86pc x86_64` in QEMU)**: Watch the real-time oscilloscope cliff above as switching from non-PI mutex contention (`NO-PI P99: 5,060 µs`) to native QNX `MsgSend` Priority Inheritance (`PI BOOST 12→28`) collapses high-priority blocking latency to **`489 µs`** (**10.1× faster**, safely inside the `1,000 µs` hard real-time deadline).

---

## Why QNX-Scope?

Real-time engineers choose **QNX Neutrino 8.0** for hard determinism, microkernel isolation, and built-in priority inheritance across synchronous IPC—yet observing microsecond-level `MsgSend` latency, `/proc` thread states, and live priority boosts on a target (or QEMU) typically requires heavy IDE setups or manual CLI dumps.

**QNX-Scope** pairs a **35 KB pure-C native QNX 8.0 target agent** (attaching a real POSIX Resource Manager at `/dev/qnxscope`) with a **high-precision Swiss-grid industrial HUD** on the host, turning any QNX 8.0 QEMU instance or Raspberry Pi 5 into a live determinism workbench in under 2 minutes.

---

## Live QNX 8.0.0 Benchmark Results (QEMU `x86pc x86_64`)

Measured directly via QNX `ClockCycles()` (`3.68 GHz` on `QNX qnxqemu 8.0.0 2026/06/05-16:26:03EDT x86pc x86_64`):

| Metric | Live QNX 8.0.0 Result | QNX API Used |
|---|---|---|
| **Synchronous IPC RTT (P50 / P99)** | `64.5–77.4 µs` / `97.4–110.3 µs` | `ChannelCreate` + `MsgSend` / `MsgReceive` / `MsgReply` |
| **Async Pulse Wakeup** | `41.0–54.9 µs` | `MsgSendPulse` |
| **Priority Inversion (`01 NO-PI`)** | `4,846 µs` (`P99: 5,060 µs`, `32` deadline misses) | CPU0-pinned `SCHED_FIFO` (`L=12`, `M=20`, `H=28`) + `PTHREAD_PRIO_NONE` |
| **QNX Priority Inheritance (`02 PI GUARD`)** | **`489 µs`** (`P99: 500 µs`, **`10.1× faster`**) | Native QNX `MsgSend` PI (`LOW` boosted `12 → 28` via `DCMD_PROC_TIDSTATUS`) |
| **POSIX Resource Manager** | `cat /dev/qnxscope` & `echo "mode=2" > /dev/qnxscope` | `dispatch_create` + `resmgr_attach` + `io_read/io_write/io_devctl` |

Sample live output directly from the QNX 8.0 shell:
```sh
[root@qnxqemu ~]# uname -a
QNX qnxqemu 8.0.0 2026/06/05-16:26:03EDT x86pc x86_64

[root@qnxqemu ~]# cat /dev/qnxscope
QNX-Scope v1.0.0 (/dev/qnxscope)
seq=167 ipc_p50_us=67.48 ipc_p95_us=90.74 ipc_p99_us=101.45 ipc_max_us=186.45 jitter_us=33.97
pulse_us=53.57 total_msgs=371 deadline_us=1000 misses=0
lab_mode=0 low_prio=12->12 high_wait_us=0.00 pi_boosts=0
```

---

## Architecture & QNX-Specific Technologies

| QNX Primitive | Source File | Role |
|---|---|---|
| **Resource Manager** (`dispatch_create`, `resmgr_attach`, `iofunc_*`) | [`target/src/resmgr.c`](target/src/resmgr.c) | Exposes `/dev/qnxscope` supporting `read`, `write`, and custom `devctl()` (`DCMD_SCOPE_GET_METRICS`, `DCMD_SCOPE_SET_LAB_MODE`) |
| **Synchronous IPC** (`ChannelCreate`, `ConnectAttach`, `MsgSend`, `MsgReceive`, `MsgReply`) | [`target/src/ipc_probe.c`](target/src/ipc_probe.c) | Measures true microkernel round-trip latency (P50 / P95 / P99 / Max / Jitter) |
| **Asynchronous Pulses** (`MsgSendPulse`) | [`target/src/ipc_probe.c`](target/src/ipc_probe.c) | Measures non-blocking pulse delivery latency alongside synchronous IPC |
| **Priority Inheritance** (`ChannelCreate(0)` + `SCHED_FIFO` + `_NTO_TCTL_RUNMASK`) | [`target/src/pi_lab.c`](target/src/pi_lab.c) | Live CPU0-pinned 3-thread experiment proving QNX PI boosts `LOW(12) → 28` to eliminate priority inversion |
| **Kernel Instrumentation** (`ClockCycles()`, `SYSPAGE_ENTRY(qtime)`, `/proc` + `DCMD_PROC_TIDSTATUS`) | [`target/src/main.c`](target/src/main.c), [`target/src/proc_sampler.c`](target/src/proc_sampler.c) | Nanosecond monotonic timestamps & real-time thread state/effective-priority inspection |

---

## Environment & Toolchain

- **Target OS**: QNX Neutrino RTOS **8.0** (QNX SDP 8.0 via *QNX Everywhere*)
- **Compiler**: `qcc -Vgcc_ntox86_64` (QEMU x86_64) or `qcc -Vgcc_ntoaarch64le` (Raspberry Pi 5) — **0 errors, 0 warnings** on both architectures
- **Target Runtime**: QEMU `qemu-system-x86_64` with `com.qnx.qnx800.quickstart.qemu` (`hostfwd=tcp:127.0.0.1:2222-:22,hostfwd=tcp:127.0.0.1:9800-:9800`) or Raspberry Pi 5
- **Host Console**: Node.js 20+ (`bridge/`) + React 19 / Vite / Canvas 2D (`web/`)

---

## Quick Start (Build & Run)

### 1. Cross-Compile QNX 8.0 Target Agent (Linux/macOS or Windows Host)
```bash
# Linux / WSL2 Host:
source ~/qnx/qnx800/qnxsdp-env.sh
cd target
make x86_64        # outputs target/build/qnx-scope-agent-x86_64 (35 KB)
make aarch64       # outputs target/build/qnx-scope-agent-aarch64 (36 KB, Raspberry Pi 5)
```

```cmd
:: Windows Host:
call E:\tools\qnx800\qnxsdp-env.bat
cd target
qcc -Vgcc_ntox86_64 -O2 -Wall -Wextra -std=gnu11 -D_QNX_SOURCE ^
  src\main.c src\resmgr.c src\ipc_probe.c src\pi_lab.c src\proc_sampler.c src\telemetry_net.c ^
  -lsocket -lm -o build\qnx-scope-agent-x86_64
```

### 2. Boot QNX 8.0 in QEMU & Launch Target Agent
```bash
qemu-system-x86_64 -M pc -cpu max -smp 2 -m 2G \
  -drive file=disk-qemu,format=raw,if=ide \
  -netdev user,id=net0,hostfwd=tcp:127.0.0.1:2222-:22,hostfwd=tcp:127.0.0.1:9800-:9800 \
  -device virtio-net-pci,netdev=net0 -nographic
```

Deploy and launch `/tmp/qnx-scope-agent` on the QNX 8.0 target:
```sh
chmod +x /tmp/qnx-scope-agent && /tmp/qnx-scope-agent 9800 &
cat /dev/qnxscope
```

### 3. Start Host Bridge & Industrial HUD
```bash
# Terminal A — Host Bridge (connects to QNX target on tcp://127.0.0.1:9800)
cd bridge && npm install && npm start

# Terminal B — HUD Console (http://127.0.0.1:5173)
cd web && npm install && npm run dev
```

---

## Interactive Codelab

See [`codelab/QNX_8_DETERMINISM_CODELAB.md`](codelab/QNX_8_DETERMINISM_CODELAB.md) for a step-by-step 10-minute guide to building and verifying QNX Resource Managers, IPC Probes, and Priority Inheritance on QEMU.

## License

MIT License — see [`LICENSE`](LICENSE).
