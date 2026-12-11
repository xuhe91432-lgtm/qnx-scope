import net from 'node:net';
import { WebSocketServer } from 'ws';

const QNX_HOST = process.env.QNX_HOST || '127.0.0.1';
const QNX_PORT = Number(process.env.QNX_PORT || 9800);
const WS_PORT = Number(process.env.WS_PORT || 9801);
const ALLOW_SIM = process.env.QNX_SIM_FALLBACK !== '0';

let qnxSocket = null;
let qnxConnected = false;
let lineBuffer = '';
let simMode = 0;
let simLoadUs = 4500;
let simDeadlineUs = 500;
let simSeq = 0;
let simTotalMsgs = 0;
let simMisses = 0;
let simBoosts = 0;
let simNoPiP99 = 0;
let simPiP99 = 0;
let simResmgrReads = 3;
let simResmgrDevctls = 1;

const wss = new WebSocketServer({ port: WS_PORT });
console.log(`[QNX-Scope Bridge] WebSocket server listening on ws://127.0.0.1:${WS_PORT}`);
console.log(`[QNX-Scope Bridge] Watching QNX 8.0 target at tcp://${QNX_HOST}:${QNX_PORT}`);

function broadcast(payload) {
  const str = typeof payload === 'string' ? payload : JSON.stringify(payload);
  for (const client of wss.clients) {
    if (client.readyState === 1) {
      client.send(str);
    }
  }
}

export function buildSimFrame() {
  simSeq += 1;
  simTotalMsgs += simMode === 3 ? 10 : 2;
  const jitterNoise = (Math.random() - 0.5) * 4.2;
  const baseIpc = simMode === 3 ? 28.4 : 18.6;
  const ipcLast = Math.max(8.2, baseIpc + jitterNoise);
  const pulseLast = Math.max(3.1, 7.4 + (Math.random() - 0.5) * 2.0);

  let lowEff = 12;
  let highWait = 0;
  if (simMode === 1) {
    // Priority Inversion WITHOUT QNX PI: High(28) blocked behind Medium(20) load
    highWait = simLoadUs + 220 + Math.random() * 680;
    simNoPiP99 = simNoPiP99 === 0 ? highWait : simNoPiP99 * 0.7 + highWait * 0.3;
    if (highWait > simDeadlineUs) simMisses += 1;
  } else if (simMode === 2) {
    // QNX MsgSend Priority Inheritance active: Low(12) boosted to 28!
    lowEff = 28;
    simBoosts += 1;
    highWait = 195 + Math.random() * 28;
    simPiP99 = simPiP99 === 0 ? highWait : simPiP99 * 0.75 + highWait * 0.25;
  }

  return {
    type: 'telemetry',
    source: 'PREVIEW_SIM',
    sys: {
      sysname: 'QNX (Preview Sim)',
      release: '8.0.0',
      machine: 'x86_64pc',
      nodename: 'qnx8-qemu-preview',
      cpus: 2,
      cycles_per_sec: 2800000000
    },
    metrics: {
      seq: simSeq,
      ts_ns: Date.now() * 1e6,
      ipc_last_us: Number(ipcLast.toFixed(2)),
      ipc_p50_us: Number((baseIpc - 0.8).toFixed(2)),
      ipc_p95_us: Number((baseIpc + 3.1).toFixed(2)),
      ipc_p99_us: Number((baseIpc + 5.4).toFixed(2)),
      ipc_max_us: Number((baseIpc + 9.2).toFixed(2)),
      ipc_jitter_us: Number((6.2 + Math.random() * 1.1).toFixed(2)),
      pulse_last_us: Number(pulseLast.toFixed(2)),
      ipc_total: simTotalMsgs,
      deadline_us: simDeadlineUs,
      deadline_misses: simMisses,
      resmgr_reads: simResmgrReads,
      resmgr_devctls: simResmgrDevctls
    },
    lab: {
      mode: simMode,
      low_base: 12,
      low_eff: lowEff,
      med_prio: 20,
      high_prio: 28,
      high_wait_us: Number(highWait.toFixed(2)),
      pi_boosts: simBoosts,
      no_pi_p99_us: Number(simNoPiP99.toFixed(2)),
      pi_p99_us: Number(simPiP99.toFixed(2))
    },
    procs: [
      { pid: 1, tid: 1, prio: 63, policy: 1, state: 'RECEIVE', name: 'procnto-smp-instr' },
      { pid: 4102, tid: 1, prio: 21, policy: 2, state: 'RECEIVE', name: 'io-sock' },
      { pid: 8196, tid: 1, prio: 10, policy: 2, state: 'RECEIVE', name: 'devc-ser8250' },
      { pid: 12292, tid: 1, prio: 24, policy: 1, state: 'RUNNING', name: 'qnx-scope-agent' },
      { pid: 12292, tid: 4, prio: 28, policy: 1, state: simMode === 1 ? 'MUTEX' : 'REPLY', name: 'qscope_high_p28' },
      { pid: 12292, tid: 5, prio: 20, policy: 1, state: simMode === 1 ? 'RUNNING' : 'NANOSLEEP', name: 'qscope_med_p20' },
      { pid: 12292, tid: 6, prio: lowEff, policy: 1, state: simMode === 2 ? 'RUNNING' : 'READY', name: 'qscope_low_p12' }
    ]
  };
}

function sendCommandToTarget(cmdStr) {
  if (qnxConnected && qnxSocket) {
    qnxSocket.write(`${cmdStr}\n`);
  }
  const parts = cmdStr.trim().split(/\s+/);
  if (parts[0] === 'MODE') simMode = Number(parts[1]) || 0;
  if (parts[0] === 'LOAD') simLoadUs = Number(parts[1]) || 4500;
  if (parts[0] === 'DEADLINE') simDeadlineUs = Number(parts[1]) || 500;
  if (parts[0] === 'RESET') {
    simTotalMsgs = 0;
    simMisses = 0;
    simBoosts = 0;
    simNoPiP99 = 0;
    simPiP99 = 0;
  }
}

wss.on('connection', (ws) => {
  ws.send(JSON.stringify({
    type: 'bridge_status',
    qnx_connected: qnxConnected,
    target: `${QNX_HOST}:${QNX_PORT}`
  }));

  ws.on('message', (raw) => {
    try {
      const msg = JSON.parse(raw.toString());
      if (msg.type === 'cmd' && typeof msg.command === 'string') {
        sendCommandToTarget(msg.command);
      }
    } catch {
      // Ignore malformed client payloads
    }
  });
});

function connectQnxTarget() {
  const sock = new net.Socket();
  sock.setNoDelay(true);

  sock.connect(QNX_PORT, QNX_HOST, () => {
    qnxSocket = sock;
    qnxConnected = true;
    lineBuffer = '';
    console.log(`[QNX-Scope Bridge] Connected to LIVE QNX 8.0 target at ${QNX_HOST}:${QNX_PORT}`);
    broadcast({ type: 'bridge_status', qnx_connected: true, target: `${QNX_HOST}:${QNX_PORT}` });
  });

  sock.on('data', (chunk) => {
    lineBuffer += chunk.toString('utf8');
    let nl = lineBuffer.indexOf('\n');
    while (nl !== -1) {
      const line = lineBuffer.slice(0, nl).trim();
      lineBuffer = lineBuffer.slice(nl + 1);
      if (line.startsWith('{')) {
        broadcast(line);
      }
      nl = lineBuffer.indexOf('\n');
    }
  });

  sock.on('error', () => {
    // Reconnect silently on timer
  });

  sock.on('close', () => {
    if (qnxConnected) {
      console.log('[QNX-Scope Bridge] Disconnected from QNX target, retrying...');
      broadcast({ type: 'bridge_status', qnx_connected: false, target: `${QNX_HOST}:${QNX_PORT}` });
    }
    qnxConnected = false;
    qnxSocket = null;
    setTimeout(connectQnxTarget, 2000);
  });
}

if (process.env.NODE_ENV !== 'test') {
  connectQnxTarget();

  if (ALLOW_SIM) {
    setInterval(() => {
      if (!qnxConnected && wss.clients.size > 0) {
        broadcast(buildSimFrame());
      }
    }, 100);
  }
}
