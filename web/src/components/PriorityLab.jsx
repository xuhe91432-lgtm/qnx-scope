import React from 'react';

export default function PriorityLab({ lab, cpuLoadUs, onLoadChange, deadlineUs, onDeadlineChange }) {
  const mode = lab?.mode ?? 0;
  const lowBase = lab?.low_base ?? 12;
  const lowEff = lab?.low_eff ?? 12;
  const isBoosted = lowEff >= 28;
  const isInversion = mode === 1;

  const speedup =
    lab?.no_pi_p99_us > 0 && lab?.pi_p99_us > 0
      ? (lab.no_pi_p99_us / lab.pi_p99_us).toFixed(1)
      : null;

  const highWidth = isInversion ? 92 : mode === 2 ? 16 : 6;
  const medWidth = isInversion ? 88 : mode === 2 ? 12 : 4;
  const lowWidth = isBoosted ? 94 : isInversion ? 18 : 10;

  return (
    <div className="panel">
      <div className="panel-head">
        <span className="panel-title">
          02 // QNX NEUTRINO PRIORITY INHERITANCE LAB (CPU0 PINNED · SCHED_FIFO)
        </span>
        <div className="panel-meta mono">
          <span>PI BOOSTS: {Math.round(lab?.pi_boosts ?? 0)}</span>
          {speedup && <span className="speedup-pill">{speedup}× FASTER WITH QNX PI</span>}
        </div>
      </div>

      <div className="panel-body">
        <div className="lane-list">
          {/* High Thread */}
          <div className={`lane-row ${isInversion ? 'blocked' : ''}`}>
            <div className="lane-label">
              <span className="lane-name mono">qscope_high_p28</span>
              <span className="lane-sub">Critical Safety Thread · Prio 28</span>
            </div>
            <div className="lane-bar-track">
              <div
                className="lane-bar-fill"
                style={{
                  width: `${highWidth}%`,
                  backgroundColor: isInversion ? '#f43f5e' : '#00d68f'
                }}
              />
            </div>
            <div
              className="lane-state mono"
              style={{ color: isInversion ? '#f43f5e' : '#00d68f' }}
            >
              {isInversion
                ? `BLOCKED ${Math.round(lab?.high_wait_us ?? 0)}µs`
                : mode === 2
                ? `BOUNDED ${Math.round(lab?.high_wait_us ?? 0)}µs`
                : 'NOMINAL'}
            </div>
          </div>

          {/* Medium Thread */}
          <div className="lane-row">
            <div className="lane-label">
              <span className="lane-name mono">qscope_med_p20</span>
              <span className="lane-sub">CPU Interferer · Prio 20</span>
            </div>
            <div className="lane-bar-track">
              <div
                className="lane-bar-fill"
                style={{
                  width: `${medWidth}%`,
                  backgroundColor: isInversion ? '#f5a623' : '#475569'
                }}
              />
            </div>
            <div
              className="lane-state mono"
              style={{ color: isInversion ? '#f5a623' : '#8b95a7' }}
            >
              {isInversion ? 'PREEMPTING LOW' : mode === 2 ? 'PREEMPTED BY PI' : 'IDLE'}
            </div>
          </div>

          {/* Low Thread */}
          <div className={`lane-row ${isBoosted ? 'boosted' : ''}`}>
            <div className="lane-label">
              <span className="lane-name mono">qscope_low_p12</span>
              <span className="lane-sub">
                Resource Server · Base {lowBase} → Eff{' '}
                <strong style={{ color: isBoosted ? '#38bdf8' : '#edf1f7' }}>{lowEff}</strong>
              </span>
            </div>
            <div className="lane-bar-track">
              <div
                className="lane-bar-fill"
                style={{
                  width: `${lowWidth}%`,
                  backgroundColor: isBoosted ? '#38bdf8' : '#64748b'
                }}
              />
            </div>
            <div
              className="lane-state mono"
              style={{ color: isBoosted ? '#38bdf8' : '#8b95a7' }}
            >
              {isBoosted ? 'PI BOOST 12→28' : isInversion ? 'STARVED (P12)' : 'WAIT MSG'}
            </div>
          </div>
        </div>

        <div className="lab-controls">
          <div className="slider-group mono">
            <span>MED INTERFERENCE:</span>
            <input
              type="range"
              min="1000"
              max="12000"
              step="500"
              value={cpuLoadUs}
              onChange={(e) => onLoadChange(Number(e.target.value))}
            />
            <span>{cpuLoadUs} µs</span>
          </div>

          <div className="slider-group mono">
            <span>HARD DEADLINE:</span>
            <input
              type="range"
              min="200"
              max="2000"
              step="100"
              value={deadlineUs}
              onChange={(e) => onDeadlineChange(Number(e.target.value))}
            />
            <span>{deadlineUs} µs</span>
          </div>

          <div className="mono" style={{ fontSize: 11, color: '#8b95a7' }}>
            NO-PI P99:{' '}
            <span style={{ color: '#f43f5e' }}>
              {lab?.no_pi_p99_us ? `${Math.round(lab.no_pi_p99_us)}µs` : '—'}
            </span>{' '}
            | QNX PI P99:{' '}
            <span style={{ color: '#00d68f' }}>
              {lab?.pi_p99_us ? `${Math.round(lab.pi_p99_us)}µs` : '—'}
            </span>
          </div>
        </div>
      </div>
    </div>
  );
}
