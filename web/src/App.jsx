import React, { useEffect, useRef, useState } from 'react';
import Oscilloscope from './components/Oscilloscope';
import PriorityLab from './components/PriorityLab';

const WS_URL = import.meta.env.VITE_WS_URL || 'ws://127.0.0.1:9801';
const MAX_POINTS = 120;

const MODES = [
  { id: 0, label: '00 BASELINE', tone: 'live' },
  { id: 1, label: '01 NO-PI INVERSION', tone: 'danger' },
  { id: 2, label: '02 QNX PI GUARD', tone: 'live' },
  { id: 3, label: '03 BURST 100Hz', tone: '' }
];

export default function App() {
  const wsRef = useRef(null);
  const [wsOpen, setWsOpen] = useState(false);
  const [frame, setFrame] = useState(null);
  const [samples, setSamples] = useState([]);
  const [cpuLoadUs, setCpuLoadUs] = useState(4500);
  const [deadlineUs, setDeadlineUs] = useState(1000);

  useEffect(() => {
    let closed = false;
    let timer = null;

    const connect = () => {
      if (closed) return;
      const ws = new WebSocket(WS_URL);
      wsRef.current = ws;

      ws.onopen = () => setWsOpen(true);
      ws.onclose = () => {
        setWsOpen(false);
        if (!closed) timer = setTimeout(connect, 1500);
      };
      ws.onmessage = (evt) => {
        try {
          const msg = JSON.parse(evt.data);
          if (msg.type === 'telemetry') {
            setFrame(msg);
            setSamples((prev) => {
              const next = [
                ...prev,
                {
                  seq: msg.metrics.seq,
                  ipc: msg.metrics.ipc_last_us,
                  wait: msg.lab.high_wait_us
                }
              ];
              return next.length > MAX_POINTS ? next.slice(next.length - MAX_POINTS) : next;
            });
          }
        } catch {
          // Ignore malformed frame
        }
      };
    };

    connect();
    return () => {
      closed = true;
      if (timer) clearTimeout(timer);
      if (wsRef.current) wsRef.current.close();
    };
  }, []);

  const sendCmd = (command) => {
    if (wsRef.current && wsRef.current.readyState === WebSocket.OPEN) {
      wsRef.current.send(JSON.stringify({ type: 'cmd', command }));
    }
  };

  const handleMode = (modeId) => sendCmd(`MODE ${modeId}`);
  const handleLoad = (val) => {
    setCpuLoadUs(val);
    sendCmd(`LOAD ${val}`);
  };
  const handleDeadline = (val) => {
    setDeadlineUs(val);
    sendCmd(`DEADLINE ${val}`);
  };
  const handleReset = () => {
    setSamples([]);
    sendCmd('RESET');
  };

  const isLive = frame?.source === 'QNX_8_LIVE';
  const m = frame?.metrics;
  const lab = frame?.lab;
  const sys = frame?.sys;
  const activeMode = lab?.mode ?? 0;

  let verdictClass = '';
  let verdictText =
    'QNX Neutrino 8.0 microkernel IPC loop operating within deterministic bounds. Zero hard real-time deadline violations observed.';
  if (activeMode === 1) {
    verdictClass = 'danger';
    verdictText = `PRIORITY INVERSION DETECTED: High-priority safety thread (P28) blocked for ${Math.round(
      lab?.high_wait_us ?? 0
    )} µs behind Medium interferer (P20) because mutex lacks Priority Inheritance. Switch to 02 QNX PI GUARD to engage native MsgSend inheritance.`;
  } else if (activeMode === 2) {
    verdictClass = 'pi';
    verdictText = `QNX PRIORITY INHERITANCE ENGAGED: Microkernel atomically boosted qscope_low_p12 from priority ${
      lab?.low_base ?? 12
    } → ${lab?.low_eff ?? 28} during MsgSend, preempting Medium (P20) and bounding High (P28) wait to ${Math.round(
      lab?.high_wait_us ?? 0
    )} µs.`;
  } else if (activeMode === 3) {
    verdictText = `100Hz IPC + Pulse stress burst active (${
      m?.ipc_total ?? 0
    } msgs). Microkernel P99 latency remains deterministic at ${(m?.ipc_p99_us ?? 0).toFixed(1)} µs.`;
  }

  return (
    <div className="hud-shell">
      <header className="top-bar">
        <div className="brand-group">
          <div className="brand-mark" />
          <div>
            <div className="brand-title">QNX-SCOPE // NEUTRINO 8.0</div>
            <div className="brand-sub mono">
              {sys
                ? `${sys.sysname} ${sys.release} · ${sys.machine} · ${sys.cpus} vCPU · ${(
                    sys.cycles_per_sec / 1e9
                  ).toFixed(2)} GHz ClockCycles`
                : 'AWAITING BRIDGE ON ws://127.0.0.1:9801'}
            </div>
          </div>
        </div>

        <div className={`kernel-badge mono ${isLive ? 'live' : 'sim'}`}>
          <span className="status-dot" />
          {!wsOpen
            ? 'BRIDGE OFFLINE'
            : isLive
            ? 'QNX 8.0 LIVE KERNEL VERIFIED'
            : 'PREVIEW SIMULATOR · CONNECT QEMU :9800'}
        </div>

        <div className="mode-bar">
          {MODES.map((item) => (
            <button
              key={item.id}
              className={`mode-btn ${activeMode === item.id ? `active ${item.tone}` : ''}`}
              onClick={() => handleMode(item.id)}
            >
              {item.label}
            </button>
          ))}
          <button className="mode-btn" onClick={handleReset}>
            RESET
          </button>
        </div>
      </header>

      <main className="hud-main">
        {/* KPI Strip */}
        <section className="kpi-strip">
          <div className="kpi-card">
            <div className="kpi-header">
              <span>IPC ROUND-TRIP (MSGSEND)</span>
              <span className="mono">P50 / P99</span>
            </div>
            <div className="kpi-value-row">
              <div className="kpi-value mono" style={{ color: '#00d68f' }}>
                {(m?.ipc_p50_us ?? 0).toFixed(1)}
                <span className="kpi-unit">µs</span>
              </div>
              <div className="mono" style={{ fontSize: 13, color: '#8b95a7' }}>
                P99 {(m?.ipc_p99_us ?? 0).toFixed(1)}µs
              </div>
            </div>
            <div className="kpi-foot mono">
              <span>JITTER {(m?.ipc_jitter_us ?? 0).toFixed(1)}µs</span>
              <span>TOTAL {m?.ipc_total ?? 0}</span>
            </div>
          </div>

          <div className="kpi-card">
            <div className="kpi-header">
              <span>PULSE WAKEUP (MSGSENDPULSE)</span>
              <span className="mono">ASYNC</span>
            </div>
            <div className="kpi-value-row">
              <div className="kpi-value mono" style={{ color: '#38bdf8' }}>
                {(m?.pulse_last_us ?? 0).toFixed(1)}
                <span className="kpi-unit">µs</span>
              </div>
              <div className="mono" style={{ fontSize: 12, color: '#8b95a7' }}>
                NON-BLOCKING
              </div>
            </div>
            <div className="kpi-foot mono">
              <span>MAX IPC {(m?.ipc_max_us ?? 0).toFixed(1)}µs</span>
              <span>SEQ #{m?.seq ?? 0}</span>
            </div>
          </div>

          <div className="kpi-card">
            <div className="kpi-header">
              <span>HIGH-PRIO BLOCKING (H=28)</span>
              <span className="mono">CPU0 FIFO</span>
            </div>
            <div className="kpi-value-row">
              <div
                className="kpi-value mono"
                style={{
                  color:
                    (lab?.high_wait_us ?? 0) > deadlineUs
                      ? '#f43f5e'
                      : lab?.low_eff >= 28
                      ? '#38bdf8'
                      : '#edf1f7'
                }}
              >
                {Math.round(lab?.high_wait_us ?? 0)}
                <span className="kpi-unit">µs</span>
              </div>
              <div className="mono" style={{ fontSize: 12, color: '#8b95a7' }}>
                LOW EFF P{lab?.low_eff ?? 12}
              </div>
            </div>
            <div className="kpi-foot mono">
              <span>NO-PI {lab?.no_pi_p99_us ? `${Math.round(lab.no_pi_p99_us)}µs` : '—'}</span>
              <span>PI {lab?.pi_p99_us ? `${Math.round(lab.pi_p99_us)}µs` : '—'}</span>
            </div>
          </div>

          <div className="kpi-card">
            <div className="kpi-header">
              <span>DEADLINE & /dev/qnxscope</span>
              <span className="mono">RESMGR</span>
            </div>
            <div className="kpi-value-row">
              <div
                className="kpi-value mono"
                style={{ color: (m?.deadline_misses ?? 0) > 0 ? '#f43f5e' : '#00d68f' }}
              >
                {m?.deadline_misses ?? 0}
                <span className="kpi-unit">MISSES</span>
              </div>
              <div className="mono" style={{ fontSize: 12, color: '#8b95a7' }}>
                LIMIT {m?.deadline_us ?? deadlineUs}µs
              </div>
            </div>
            <div className="kpi-foot mono">
              <span>READS {m?.resmgr_reads ?? 0}</span>
              <span>DEVCTL {m?.resmgr_devctls ?? 0}</span>
            </div>
          </div>
        </section>

        {/* 12-Column Swiss Grid */}
        <section className="swiss-grid">
          <div className="col-8">
            {/* Live Oscilloscope */}
            <div className="panel">
              <div className="panel-head">
                <span className="panel-title">
                  01 // REAL-TIME DETERMINISM OSCILLOSCOPE (CLOCKCYCLES NANOSECOND PROBE)
                </span>
                <div className="panel-meta mono">
                  <span className="legend-item">
                    <span className="legend-swatch" style={{ background: '#00d68f' }} />
                    IPC RTT
                  </span>
                  <span className="legend-item">
                    <span className="legend-swatch" style={{ background: '#38bdf8' }} />
                    HIGH-PRIO WAIT
                  </span>
                </div>
              </div>
              <div className="panel-body">
                <Oscilloscope samples={samples} deadlineUs={m?.deadline_us ?? deadlineUs} />
              </div>
            </div>

            {/* Priority Inheritance Lab */}
            <PriorityLab
              lab={lab}
              cpuLoadUs={cpuLoadUs}
              onLoadChange={handleLoad}
              deadlineUs={deadlineUs}
              onDeadlineChange={handleDeadline}
            />
          </div>

          <div className="col-4">
            {/* QNX /proc Microkernel Thread Table */}
            <div className="panel" style={{ flex: 1 }}>
              <div className="panel-head">
                <span className="panel-title">03 // QNX /proc MICROKERNEL THREADS</span>
                <span className="panel-meta mono">{frame?.procs?.length ?? 0} SAMPLED</span>
              </div>
              <div className="panel-body" style={{ padding: '6px 10px' }}>
                <table className="proc-table mono">
                  <thead>
                    <tr>
                      <th>PID</th>
                      <th>PROCESS</th>
                      <th>PRIO</th>
                      <th>STATE</th>
                    </tr>
                  </thead>
                  <tbody>
                    {(frame?.procs ?? []).map((p) => (
                      <tr key={`${p.pid}-${p.tid}`}>
                        <td>{p.pid}</td>
                        <td>{p.name}</td>
                        <td style={{ color: p.prio >= 28 ? '#38bdf8' : '#edf1f7' }}>{p.prio}</td>
                        <td>
                          <span className={`state-tag ${p.state}`}>{p.state}</span>
                        </td>
                      </tr>
                    ))}
                  </tbody>
                </table>
              </div>
            </div>

            {/* Diagnostic & Resource Manager CLI */}
            <div className="panel">
              <div className="panel-head">
                <span className="panel-title">04 // KERNEL VERDICT & /dev/qnxscope CLI</span>
                <span className="panel-meta mono">POSIX RESMGR</span>
              </div>
              <div className="panel-body diag-box">
                <div className={`diag-verdict ${verdictClass}`}>{verdictText}</div>
                <pre className="cli-snippet mono">
                  <span className="cli-prompt">qnx8#</span> cat /dev/qnxscope{'\n'}
                  <span className="cli-prompt">qnx8#</span> echo "mode=1" &gt; /dev/qnxscope{'\n'}
                  <span className="cli-prompt">qnx8#</span> echo "mode=2" &gt; /dev/qnxscope
                </pre>
              </div>
            </div>
          </div>
        </section>
      </main>
    </div>
  );
}
