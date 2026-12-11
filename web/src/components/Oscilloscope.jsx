import React, { useEffect, useRef } from 'react';

export default function Oscilloscope({ samples, deadlineUs }) {
  const canvasRef = useRef(null);

  useEffect(() => {
    const canvas = canvasRef.current;
    if (!canvas) return;
    const ctx = canvas.getContext('2d');
    const dpr = window.devicePixelRatio || 1;
    const rect = canvas.getBoundingClientRect();
    canvas.width = Math.max(1, Math.floor(rect.width * dpr));
    canvas.height = Math.max(1, Math.floor(rect.height * dpr));
    ctx.scale(dpr, dpr);

    const w = rect.width;
    const h = rect.height;
    const padL = 54;
    const padR = 14;
    const padT = 14;
    const padB = 24;
    const plotW = w - padL - padR;
    const plotH = h - padT - padB;

    // Background
    ctx.fillStyle = '#07090c';
    ctx.fillRect(0, 0, w, h);

    // Dynamic vertical scale with sensible floor
    let maxVal = Math.max(deadlineUs * 1.35, 120);
    for (const s of samples) {
      if (s.ipc > maxVal) maxVal = s.ipc * 1.15;
      if (s.wait > maxVal) maxVal = s.wait * 1.15;
    }

    const toY = (val) => padT + plotH - Math.min(val / maxVal, 1) * plotH;
    const toX = (idx, total) => padL + (total <= 1 ? plotW : (idx / (total - 1)) * plotW);

    // Horizontal precision grid
    ctx.strokeStyle = '#181e28';
    ctx.lineWidth = 1;
    ctx.font = '10px "IBM Plex Mono", monospace';
    ctx.fillStyle = '#647084';
    ctx.textAlign = 'right';
    ctx.textBaseline = 'middle';

    const gridSteps = 4;
    for (let i = 0; i <= gridSteps; i++) {
      const val = (maxVal / gridSteps) * i;
      const y = toY(val);
      ctx.beginPath();
      ctx.moveTo(padL, y);
      ctx.lineTo(w - padR, y);
      ctx.stroke();
      ctx.fillText(`${Math.round(val)}µs`, padL - 8, y);
    }

    // Vertical time ticks
    const vSteps = 6;
    ctx.textAlign = 'center';
    ctx.textBaseline = 'top';
    for (let i = 0; i <= vSteps; i++) {
      const x = padL + (plotW / vSteps) * i;
      ctx.beginPath();
      ctx.moveTo(x, padT);
      ctx.lineTo(x, padT + plotH);
      ctx.stroke();
      const secAgo = Math.round(((vSteps - i) / vSteps) * 12);
      ctx.fillText(secAgo === 0 ? 'NOW' : `-${secAgo}s`, x, padT + plotH + 7);
    }

    // Hard Real-Time Deadline dashed line
    const dlY = toY(deadlineUs);
    ctx.save();
    ctx.setLineDash([5, 4]);
    ctx.strokeStyle = 'rgba(244, 63, 94, 0.72)';
    ctx.lineWidth = 1;
    ctx.beginPath();
    ctx.moveTo(padL, dlY);
    ctx.lineTo(w - padR, dlY);
    ctx.stroke();
    ctx.fillStyle = '#f43f5e';
    ctx.textAlign = 'left';
    ctx.textBaseline = 'bottom';
    ctx.fillText(`HARD DEADLINE ${deadlineUs}µs`, padL + 6, Math.max(padT + 12, dlY - 3));
    ctx.restore();

    if (samples.length < 2) return;

    // Channel 2: High-Priority Blocking Wait (red if > deadline, cyan if PI guarded)
    ctx.lineWidth = 1.8;
    ctx.beginPath();
    samples.forEach((s, i) => {
      const x = toX(i, samples.length);
      const y = toY(s.wait);
      if (i === 0) ctx.moveTo(x, y);
      else ctx.lineTo(x, y);
    });
    const lastSample = samples[samples.length - 1];
    ctx.strokeStyle = lastSample.wait > deadlineUs ? '#f43f5e' : '#38bdf8';
    ctx.stroke();

    // Channel 1: QNX MsgSend/MsgReply IPC RTT (instrument green)
    ctx.lineWidth = 1.6;
    ctx.strokeStyle = '#00d68f';
    ctx.beginPath();
    samples.forEach((s, i) => {
      const x = toX(i, samples.length);
      const y = toY(s.ipc);
      if (i === 0) ctx.moveTo(x, y);
      else ctx.lineTo(x, y);
    });
    ctx.stroke();
  }, [samples, deadlineUs]);

  return (
    <div className="scope-wrap">
      <canvas ref={canvasRef} className="scope-canvas" />
    </div>
  );
}
