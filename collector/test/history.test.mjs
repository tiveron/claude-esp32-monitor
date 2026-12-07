import { test } from 'node:test';
import assert from 'node:assert/strict';
import { createState, ingestStatusline } from '../lib/state.mjs';
import { createHistory, recordHistory, historyView, HISTORY_KEEP_DAYS } from '../lib/history.mjs';

const OFF = -3 * 3600;                         // Brasília
const DAY0 = Date.UTC(2026, 11, 7) / 1000 - OFF; // 07/12/2026 00:00 local (segunda)
const at = (day, h, m = 0) => DAY0 + day * 86400 + h * 3600 + m * 60;

const sl = (t, { pct = 40, cost = 0, id = 's1', resets = t + 3600 } = {}) => ({
  session_id: id, cwd: '/home/x/proj',
  cost: { total_cost_usd: cost },
  rate_limits: { five_hour: { used_percentage: pct, resets_at: resets } },
});

function feed(state, hist, t, o) {
  ingestStatusline(state, sl(t, o), t);
  return recordHistory(hist, state, t, OFF);
}

test('empty history says so', () => {
  const v = historyView(createHistory(), at(0, 10), OFF);
  assert.equal(v.has, false);
  assert.deepEqual(v.d, Array(7).fill(-1));
  assert.equal(v.h.length, 24);
  assert.equal(v.today, 0);
  assert.equal(v.wd, 1);   // segunda
  assert.equal(v.hr, 10);
});

test('hourly peak of the 5h limit and daily peak', () => {
  const s = createState(), h = createHistory();
  feed(s, h, at(0, 9, 5), { pct: 20 });
  feed(s, h, at(0, 9, 40), { pct: 35 });
  feed(s, h, at(0, 14, 0), { pct: 61.6 });
  feed(s, h, at(0, 14, 30), { pct: 50 });   // caiu: pico da hora continua 61.6
  const v = historyView(h, at(0, 15), OFF);
  assert.equal(v.has, true);
  assert.equal(v.h[9], 35);
  assert.equal(v.h[14], 62);
  assert.equal(v.h[10], -1);
  assert.equal(v.d[6], 62);
  assert.equal(v.d[5], -1);
});

test('cost counts only what increased, per session, with resets', () => {
  const s = createState(), h = createHistory();
  feed(s, h, at(0, 9), { cost: 1.0 });
  feed(s, h, at(0, 9, 30), { cost: 1.5 });
  feed(s, h, at(0, 10), { cost: 2.0, id: 's2' });
  feed(s, h, at(0, 11), { cost: 0.25 });          // s1 recomeçou do zero
  const v = historyView(h, at(0, 12), OFF);
  assert.equal(v.today, 3.75);
  assert.equal(v.week, 3.75);
  // Sem mudança no custo: nada a gravar.
  assert.equal(recordHistory(h, s, at(0, 11, 1), OFF), false);
});

test('days roll into the week view and old data is pruned', () => {
  const s = createState(), h = createHistory();
  feed(s, h, at(0, 10), { pct: 90, cost: 5 });
  feed(s, h, at(3, 10), { pct: 30, cost: 7 });
  let v = historyView(h, at(3, 12), OFF);
  assert.deepEqual(v.d, [-1, -1, -1, 90, -1, -1, 30]);
  assert.deepEqual(v.dc.slice(3), [5, 0, 0, 2]);
  assert.equal(v.week, 7);
  assert.equal(v.wd, 4);   // quinta
  // Dia 0 sai da semana no dia 7 e é apagado depois de HISTORY_KEEP_DAYS dias.
  v = historyView(h, at(7, 12), OFF);
  assert.equal(v.d.includes(90), false);
  feed(s, h, at(HISTORY_KEEP_DAYS + 1, 12), { pct: 10, cost: 7 });
  assert.equal(Object.keys(h.h).some(k => Number(k) < Math.floor((at(1, 0) + OFF) / 3600)), false);
});

test('stale or expired limit readings are not recorded', () => {
  const s = createState(), h = createHistory();
  feed(s, h, at(0, 9), { pct: 70, resets: at(0, 9, 30) });
  // Uma hora depois, sem leitura nova: a janela já reiniciou e a leitura é velha.
  recordHistory(h, s, at(0, 10), OFF);
  const v = historyView(h, at(0, 10, 5), OFF);
  assert.equal(v.h[9], 70);
  assert.equal(v.h[10], -1);
});

test('survives a JSON round trip', () => {
  const s = createState(), h = createHistory();
  feed(s, h, at(0, 9), { pct: 44, cost: 1.2 });
  const h2 = createHistory(JSON.parse(JSON.stringify(h)));
  feed(s, h2, at(0, 9, 10), { pct: 44, cost: 1.7 });
  assert.equal(historyView(h2, at(0, 10), OFF).today, 1.7);
  assert.deepEqual(createHistory(null).h, {});
});
