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
  h('SubagentStop', { agent_id: 'a2' }); h('Stop');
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

test('run carries detail fields for the touch screen', () => {
  const s = createState();
  ingestStatusline(s, sl({
    session_id: 'abcdef1234567890', version: '2.1.90',
    context_window: { total_input_tokens: 68000, total_output_tokens: 2100, context_window_size: 200000, used_percentage: 34,
      current_usage: { input_tokens: 10, output_tokens: 2100, cache_creation_input_tokens: 5000, cache_read_input_tokens: 60000 } },
    cost: { total_cost_usd: 1.374, total_duration_ms: 125400, total_api_duration_ms: 40200, total_lines_added: 156, total_lines_removed: 23 },
    workspace: { project_dir: '/x/vespera', repo: { host: 'github.com', owner: 'tiveron', name: 'vespera' } },
    prompt_cache: { hit_ratio: 0.912 }, effort: { level: 'high' }, thinking: { enabled: true }, fast_mode: false,
    pr: { number: 12 }, worktree: { name: 'feat', branch: 'worktree-feat' },
  }), T);
  const h = (e, x = {}) => ingestHook(s, { session_id: 'abcdef1234567890', hook_event_name: e, permission_mode: 'acceptEdits', ...x }, T + 10);
  h('UserPromptSubmit');
  h('SubagentStart', { agent_id: 'a1', agent_type: 'Explore' });
  h('SubagentStart', { agent_id: 'a2', agent_type: 'Explore' });
  h('SubagentStart', { agent_id: 'a3', agent_type: 'Plan' });
  h('PostToolUse', { tool_name: 'Bash' });
  h('PermissionRequest', { tool_name: 'Edit' });
  const r = usageView(s, T + 15).runs[0];
  assert.equal(r.id, 'abcdef12');
  assert.equal(r.ctx_size, 200000);
  assert.equal(r.in_tok, 68000);
  assert.equal(r.out_tok, 2100);
  assert.equal(r.cache_read, 60000);
  assert.equal(r.cache_hit, 91);
  assert.equal(r.cost, 1.37);
  assert.equal(r.dur_s, 125);
  assert.equal(r.api_s, 40);
  assert.equal(r.add, 156); assert.equal(r.del, 23);
  assert.equal(r.effort, 'high'); assert.equal(r.think, true); assert.equal(r.fast, undefined);
  assert.equal(r.mode, 'acceptEdits');
  assert.equal(r.repo, 'tiveron/vespera'); assert.equal(r.branch, 'worktree-feat'); assert.equal(r.pr, 12);
  assert.equal(r.ver, '2.1.90');
  assert.equal(r.types, 'Explore ×2, Plan');
  assert.equal(r.tool, 'Bash'); assert.equal(r.tool_ago_s, 5);
  assert.equal(r.prompts, 1); assert.equal(r.tools, 1);
  assert.equal(r.age_s, 15);
  assert.equal(r.msg, 'Permitir Edit?');
});

test('payload with 4 detailed runs stays small', () => {
  const s = createState();
  for (let i = 0; i < 6; i++) {
    ingestStatusline(s, sl({ session_id: `sess-${i}-xxxxxxxxxxxx`, session_name: 'Uma sessão com um nome bem comprido para testar o tamanho',
      context_window: { total_input_tokens: 150000, total_output_tokens: 32000, context_window_size: 1000000, used_percentage: 15 },
      cost: { total_cost_usd: 12.5, total_duration_ms: 9e6, total_api_duration_ms: 4e6, total_lines_added: 1234, total_lines_removed: 567 },
      workspace: { project_dir: '/x/projeto-com-nome-longo', repo: { owner: 'organizacao-grande', name: 'repositorio-longo' } },
      version: '2.1.300', effort: { level: 'xhigh' }, thinking: { enabled: true }, prompt_cache: { hit_ratio: 0.5 } }), T);
    ingestHook(s, { session_id: `sess-${i}-xxxxxxxxxxxx`, hook_event_name: 'Notification', notification_type: 'permission_prompt',
      message: 'Claude needs your permission to use Bash with a fairly long command that goes on and on and on and on' }, T);
  }
  const body = JSON.stringify(usageView(s, T + 5));
  assert.ok(body.length < 5000, `payload ${body.length} bytes`);
});

test('transcript fills tokens and model when statusLine has not run', async () => {
  const fs = await import('node:fs');
  const os = await import('node:os');
  const path = await import('node:path');
  const { lastUsage } = await import('../lib/transcript.mjs');
  const { ingestTranscript, prettyModel } = await import('../lib/state.mjs');
  const f = path.join(fs.mkdtempSync(path.join(os.tmpdir(), 'tr-')), 't.jsonl');
  const L = (o) => JSON.stringify(o);
  fs.writeFileSync(f, [
    'linha cortada {"usage"',
    L({ type: 'assistant', message: { model: 'claude-opus-5-5', usage: { input_tokens: 10, cache_creation_input_tokens: 2000, cache_read_input_tokens: 60000, output_tokens: 300 } } }),
    L({ type: 'assistant', isSidechain: true, message: { model: 'claude-haiku-5-5', usage: { input_tokens: 1, output_tokens: 1 } } }),
    L({ type: 'user', message: { content: 'oi' } }),
    '',
  ].join('\n'));
  const u = lastUsage(f);
  assert.deepEqual(u, { model_id: 'claude-opus-5-5', in_tok: 62010, out_tok: 300, cache_read: 60000 });
  assert.equal(lastUsage('/nao/existe.jsonl'), null);
  assert.equal(prettyModel('claude-sonnet-5-5'), 'Sonnet 5.5');
  assert.equal(prettyModel('claude-opus-4-20250514'), 'Opus 4');

  const s = createState();
  ingestHook(s, { session_id: 'x', hook_event_name: 'Stop', cwd: '/p/proj' }, T);
  ingestTranscript(s, 'x', u, T);
  const r = usageView(s, T).runs[0];
  assert.equal(r.in_tok, 62010);
  assert.equal(r.out_tok, 300);
  assert.equal(r.model, 'Opus 5.5');
  assert.equal(r.ctx_size, undefined);
});

test('background shells and subagents keep the session out of idle', () => {
  const s = createState();
  const h = (e, x = {}) => ingestHook(s, { session_id: 'b', cwd: '/p/app', hook_event_name: e, ...x }, T);
  h('UserPromptSubmit');
  h('Stop', {
    background_tasks: [
      { id: '1', type: 'shell', status: 'running', description: 'npm run dev' },
      { id: '2', type: 'shell', status: 'running', command: 'tail -f app.log' },
      { id: '3', type: 'shell', status: 'completed', command: 'npm test' },
    ],
    session_crons: [{ id: 'c', schedule: '0 9 * * *', recurring: true }],
  });
  let v = usageView(s, T + 1);
  assert.equal(v.runs[0].status, 'background');
  assert.equal(v.runs[0].bg_n, 2);
  assert.equal(v.runs[0].bg, '2 shells: npm run dev, tail -f app.log');
  assert.equal(v.runs[0].crons, 1);
  assert.equal(v.totals.runs, 1);
  h('SubagentStart', { agent_id: 'esquecido', agent_type: 'Plan' }); // SubagentStop perdido
  h('Stop', { background_tasks: [] });
  v = usageView(s, T + 2);
  assert.equal(v.runs[0].agents, 0);
  assert.equal(v.runs[0].status, 'idle');
  assert.equal(v.runs[0].bg_n, undefined);

  // subagente em segundo plano ainda ativo depois do Stop
  h('SubagentStart', { agent_id: 'a', agent_type: 'Explore' });
  h('Stop');
  assert.equal(usageView(s, T + 3).runs[0].status, 'background');
  h('SubagentStop', { agent_id: 'a', background_tasks: [] });
  assert.equal(usageView(s, T + 4).runs[0].status, 'idle');
});
