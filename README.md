# QNX-Scope

**Zero-Overhead Real-Time Microkernel Telemetry, IPC Determinism Oscilloscope & Priority Inheritance Lab for QNX Neutrino 8.0**

Built for the **QNX Global Hackathon 2026** (*Developer Tooling and Host Tools* · *Best Use of QNX-specific Technologies* · *Best Codelab or Tutorial*).

---

## Why QNX-Scope?

Real-time engineers choose **QNX Neutrino 8.0** for hard determinism, microkernel isolation, and built-in priority inheritance across synchronous IPC—yet observing microsecond-level `MsgSend` latency, `/proc` thread states, and live priority boosts on a target (or QEMU) typically requires heavy IDE setups or manual CLI dumps.

**QNX-Scope** pairs a **pure-C native QNX 8.0 target agent** (attaching a real POSIX Resource Manager at `/dev/qnxscope`) with a **high-precision Swiss-grid industrial HUD** on the host, turning any QNX 8.0 QEMU instance or Raspberry Pi 5 into a live determinism workbench in under 2 minutes.

---

## QNX 8.0 Technologies Used

| QNX Primitive | Where Used | Purpose |
|---|---|---|
| **Resource Manager** (`dispatch_create`, `resmgr_attach`, `iofunc_*`) | `target/src/resmgr.c` | Exposes `/dev/qnxscope` supporting `read`, `write`, and custom `devctl()` (`DCMD_SCOPE_GET_METRICS`, `DCMD_SCOPE_SET_LAB_MODE`) |
| **Synchronous IPC** (`ChannelCreate`, `ConnectAttach`, `MsgSend`, `MsgReceive`, `MsgReply`) | `target/src/ipc_probe.c` | Measures true microkernel round-trip latency (P50 / P95 / P99 / Max / Jitter) |
| **Asynchronous Pulses** (`MsgSendPulse`) | `target/src/ipc_probe.c` | Measures non-blocking pulse delivery latency alongside synchronous IPC |
| **Priority Inheritance** (`ChannelCreate(0)` + `SCHED_FIFO` + `_NTO_TCTL_RUNMASK`) | `target/src/pi_lab.c` | Live CPU0-pinned 3-thread experiment proving QNX PI boosts `LOW(12) → 28` to eliminate priority inversion |
| **Kernel Instrumentation** (`ClockCycles()`, `SYSPAGE_ENTRY(qtime)`, `/proc` + `DCMD_PROC_TIDSTATUS`) | `target/src/main.c`, `target/src/proc_sampler.c` | Nanosecond monotonic timestamps & real-time thread state/effective-priority inspection |

---

## Environment & Toolchain

- **Target OS**: QNX Neutrino RTOS **8.0** (QNX SDP 8.0 via *QNX Everywhere*)
- **Toolchain**: `qcc -Vgcc_ntox86_64` (QEMU x86_64) or `qcc -Vgcc_ntoaarch64le` (Raspberry Pi 5)
- **Target Runtime**: QEMU `qemu-system-x86_64` (with `hostfwd=tcp::2222-:22,hostfwd=tcp::9800-:9800`) or Raspberry Pi 5
- **Host Console**: Node.js 20+ (TCP-to-WebSocket Bridge) + React 19 / Vite / Canvas 2D HUD

---

## Quick Start (Build & Run)

### 1. Cross-Compile QNX 8.0 Target Agent
```bash
source ~/qnx/qnx800/qnxsdp-env.sh
cd target
make x86_64        # outputs target/build/qnx-scope-agent-x86_64
```

### 2. Boot QNX 8.0 in QEMU & Launch Target Agent
```bash
bash scripts/run-qemu-qnx.sh ~/qnx/qnx800/images/qnx800-x86_64.raw

# In another terminal:
cd target && make deploy-qemu
ssh -p 2222 root@127.0.0.1 "/tmp/qnx-scope-agent 9800"
```

### 3. Start Host Bridge & Industrial HUD
```bash
# Terminal A — Host Bridge (connects to QNX target on tcp://127.0.0.1:9800)
cd bridge && npm install && npm start

# Terminal B — HUD Console (http://127.0.0.1:5173)
cd web && npm install && npm run dev
```

### 4. Verify `/dev/qnxscope` Directly on QNX 8.0
```sh
ssh -p 2222 root@127.0.0.1 "cat /dev/qnxscope"
ssh -p 2222 root@127.0.0.1 "echo 'mode=2' > /dev/qnxscope && cat /dev/qnxscope"
```

---

## Interactive Codelab

See [`codelab/QNX_8_DETERMINISM_CODELAB.md`](codelab/QNX_8_DETERMINISM_CODELAB.md) for a step-by-step 10-minute guide to building and verifying QNX Resource Managers, IPC Probes, and Priority Inheritance on QEMU.

## License

MIT License — see [`LICENSE`](LICENSE).
