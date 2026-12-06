import { test } from 'node:test';
import assert from 'node:assert/strict';
import { createState, ingestStatusline, ingestHook, usageView } from '../lib/state.mjs';

const T = 1_800_000_000;
const sl = (o = {}) => ({
  session_id: 's1', session_name: 'Implementando inventário', cwd: 'C:\\code\\vespera',
  model: { id: 'claude-opus-5-5', display_name: 'Opus' },
  workspace: { current_dir: 'C:\\code\\vespera', project_dir: 'C:\\code\\vespera' },
  context_window: { total_input_tokens: 15500, total_output_tokens: 1200, used_percentage: 8 },
  cost: { total_cost_usd: 0.12 },
  rate_limits: { five_hour: { used_percentage: 23.5, resets_at: T + 3600 }, seven_day: { used_percentage: 41.2, resets_at: T + 86400 } },
  ...o,
});

test('statusLine fills limits and session', () => {
  const s = createState();
  ingestStatusline(s, sl(), T);
  const v = usageView(s, T + 60);
  assert.equal(v.limits.five_hour.pct, 23.5);
  assert.equal(v.limits.five_hour.resets_in_s, 3540);
  assert.equal(v.limits.age_s, 60);
  assert.equal(v.limits.stale, false);
  assert.equal(v.runs[0].project, 'vespera');
  assert.equal(v.last.in_tokens, 15500);
});

test('missing rate_limits keeps previous reading', () => {
  const s = createState();
  ingestStatusline(s, sl(), T);
  ingestStatusline(s, sl({ rate_limits: undefined }), T + 100);
  assert.equal(usageView(s, T + 100).limits.observed_at, T);
});

test('stale after 15 min and expired window resets to 0', () => {
  const s = createState();
  ingestStatusline(s, sl(), T);
  const v = usageView(s, T + 3601);
  assert.equal(v.limits.stale, true);
  assert.equal(v.limits.five_hour.pct, 0);
  assert.equal(v.limits.five_hour.expired, true);
  assert.equal(v.limits.seven_day.expired, false);
});

test('hooks: working, subagents, pending approval, stop', () => {
  const s = createState();
  const h = (e, x = {}) => ingestHook(s, { session_id: 's1', cwd: '/x/sinapse', hook_event_name: e, ...x }, T);
  h('SessionStart'); h('UserPromptSubmit');
  h('SubagentStart', { agent_id: 'a1', agent_type: 'Explore' });
  h('SubagentStart', { agent_id: 'a2', agent_type: 'Plan' });
  h('Notification', { notification_type: 'permission_prompt', message: 'Claude needs your permission to use Bash' });
  let v = usageView(s, T + 5);
  assert.deepEqual(v.totals, { runs: 1, agents: 2, pending: 1 });
  assert.equal(v.runs[0].status, 'waiting');
  assert.equal(v.runs[0].project, 'sinapse');
  h('PostToolUse'); h('SubagentStop', { agent_id: 'a1' });
  v = usageView(s, T + 6);
  assert.equal(v.runs[0].status, 'working');
  assert.deepEqual(v.totals, { runs: 1, agents: 1, pending: 0 });
  h('Stop');
  assert.equal(usageView(s, T + 7).totals.runs, 0);
});

test('ended and silent sessions are pruned', () => {
  const s = createState();
  ingestHook(s, { session_id: 'a', hook_event_name: 'SessionEnd' }, T);
  ingestHook(s, { session_id: 'b', hook_event_name: 'UserPromptSubmit' }, T);
  assert.equal(usageView(s, T + 60).runs.length, 2);
  assert.equal(usageView(s, T + 200).runs.length, 1);
  assert.equal(usageView(s, T + 1900).runs.length, 0);
});

test('limits from poller update reading time', async () => {
  const { ingestLimits } = await import('../lib/state.mjs');
  const s = createState();
  ingestLimits(s, { five_hour: { pct: 55, resets_at: T + 100 }, seven_day: null }, T);
  const v = usageView(s, T + 10);
  assert.equal(v.limits.five_hour.pct, 55);
  assert.equal(v.limits.seven_day, null);
  assert.equal(v.limits.observed_at, T);
});
