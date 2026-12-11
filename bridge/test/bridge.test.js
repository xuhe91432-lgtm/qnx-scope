import test from 'node:test';
import assert from 'node:assert/strict';

process.env.NODE_ENV = 'test';
process.env.WS_PORT = '19801';

const { buildSimFrame } = await import('../server.js');

test('buildSimFrame returns valid QNX-Scope telemetry schema', () => {
  const frame = buildSimFrame();
  assert.equal(frame.type, 'telemetry');
  assert.equal(frame.source, 'PREVIEW_SIM');
  assert.equal(typeof frame.sys.cycles_per_sec, 'number');
  assert.equal(typeof frame.metrics.ipc_p50_us, 'number');
  assert.equal(typeof frame.metrics.ipc_p99_us, 'number');
  assert.equal(frame.lab.high_prio, 28);
  assert.equal(frame.lab.med_prio, 20);
  assert.equal(frame.lab.low_base, 12);
  assert.ok(Array.isArray(frame.procs) && frame.procs.length >= 5);
  process.exit(0);
});
