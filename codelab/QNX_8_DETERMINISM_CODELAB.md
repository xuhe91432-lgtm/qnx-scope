# Codelab: Building a Real-Time Microkernel Telemetry & Priority Inheritance Probe on QNX 8.0 (QEMU)

> **Target Track & Bonus**: *Developer Tooling and Host Tools* · *Best Codelab or Tutorial* · *Best Use of QNX-specific Technologies*  
> **Estimated Time**: 10–15 minutes  
> **Hardware Required**: None (runs 100% on QNX 8.0 x86_64 inside QEMU; also cross-compiles for Raspberry Pi 5 `aarch64le`)

---

## What You Will Learn

By the end of this hands-on codelab, you will have built, compiled, and observed three defining primitives of the **QNX Neutrino 8.0 RTOS microkernel**:

1. **QNX Resource Managers (`/dev/qnxscope`)** — Exposing real-time kernel telemetry as a standard POSIX device file supporting `cat /dev/qnxscope`, `echo "mode=2" > /dev/qnxscope`, and custom `devctl()` calls.
2. **Synchronous Message Passing (`MsgSend` / `MsgReceive` / `MsgReply`) & Asynchronous Pulses (`MsgSendPulse`)** — Measuring microsecond-level IPC round-trip latency and jitter using `ClockCycles()` and `SYSPAGE_ENTRY(qtime)->cycles_per_sec`.
3. **Microkernel Priority Inheritance (Live Mars-Pathfinder Proof)** — Reproducing priority inversion with three `SCHED_FIFO` threads pinned to CPU 0 (`LOW=12`, `MEDIUM=20`, `HIGH=28`), and watching QNX Neutrino atomically boost `LOW`'s effective priority from `12 → 28` inside `DCMD_PROC_TIDSTATUS` when `HIGH` calls `MsgSend()`.

---

## Step 1: Prerequisites

1. Register a free non-commercial account at **QNX Everywhere** (`https://www.qnx.com/products/everywhere/`) and obtain your **QNX SDP 8.0** license key.
2. Install **QNX SDP 8.0** and the **QNX SDP 8.0 Quick Start Target Image for QEMU** (via QNX Software Center).
3. Source your SDP environment:
   ```bash
   source ~/qnx/qnx800/qnxsdp-env.sh
   ```

---

## Step 2: Cross-Compile the QNX 8.0 Target Agent

Clone this repository and build the pure-C QNX 8.0 agent:

```bash
cd target
make x86_64        # For QEMU x86_64 (uses qcc -Vgcc_ntox86_64)
# or:
make aarch64       # For Raspberry Pi 5 (uses qcc -Vgcc_ntoaarch64le)
```

Verify the ELF target architecture:
```bash
file build/qnx-scope-agent-x86_64
# Expected: ELF 64-bit LSB executable, x86-64, version 1 (SYSV), dynamically linked
```

---

## Step 3: Boot QNX 8.0 in QEMU with Telemetry Port Forwarding

Launch your QNX 8.0 QEMU image forwarding SSH (`2222 -> 22`) and QNX-Scope telemetry (`9800 -> 9800`):

```bash
bash scripts/run-qemu-qnx.sh ~/qnx/qnx800/images/qnx800-x86_64.raw
```

Deploy and run the agent on the live QNX 8.0 target:
```bash
cd target
make deploy-qemu
ssh -p 2222 root@127.0.0.1 "/tmp/qnx-scope-agent 9800"
```

---

## Step 4: Inspect `/dev/qnxscope` Directly from QNX Shell

In a second SSH session (`ssh -p 2222 root@127.0.0.1`), interact with your custom QNX Resource Manager using standard POSIX tools:

```sh
# 1. Read real-time microkernel IPC & scheduling telemetry
cat /dev/qnxscope

# 2. Trigger Priority Inversion WITHOUT Priority Inheritance
echo "mode=1" > /dev/qnxscope
cat /dev/qnxscope

# 3. Engage QNX Native MsgSend Priority Inheritance Guard
echo "mode=2" > /dev/qnxscope
cat /dev/qnxscope
```

Notice the `low_prio=12->28` transition in Mode 2 — the QNX Neutrino kernel dynamically elevated the server thread to match the blocked client's priority (`28`), preempting the medium-priority CPU interferer (`20`).

---

## Step 5: Launch the Industrial Determinism HUD

On your host machine:

```bash
# Terminal 1: Start Host TCP -> WebSocket Bridge
cd bridge && npm install && npm start

# Terminal 2: Start Swiss-Grid HUD Console
cd web && npm install && npm run dev
```

Open `http://127.0.0.1:5173`. When QEMU is running, the top status stamp switches automatically to **`QNX 8.0 LIVE KERNEL VERIFIED`** displaying your target's real `uname` + `ClockCycles` frequency.

1. Click **`01 NO-PI INVERSION`** — observe the red spike on the oscilloscope crossing the `500 µs` hard deadline as `qscope_high_p28` starves behind `qscope_med_p20`.
2. Click **`02 QNX PI GUARD`** — watch `qscope_low_p12` jump to **`PI BOOST 12→28`**, collapsing blocking latency by 20×–50× back inside the hard real-time envelope.
