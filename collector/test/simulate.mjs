#!/usr/bin/env node
// Simula o Claude Code mandando dados para um serviço já rodando (node server.mjs).
// Uso: node test/simulate.mjs [http://127.0.0.1:8787]
const BASE = process.argv[2] ?? 'http://127.0.0.1:8787';
const t = Math.floor(Date.now() / 1000);
const post = (p, b) => fetch(BASE + p, { method: 'POST', headers: { 'Content-Type': 'application/json' }, body: JSON.stringify(b) });
const hook = (id, e, x = {}) => post('/ingest/hook', { session_id: id, cwd: `C:/code/${id}`, hook_event_name: e, ...x });

await post('/ingest/statusline', {
  session_id: 'vespera', session_name: 'Implementando inventário', cwd: 'C:/code/vespera',
  model: { display_name: 'Opus' }, context_window: { used_percentage: 34, total_input_tokens: 68000, total_output_tokens: 2100 },
  cost: { total_cost_usd: 1.37 },
  rate_limits: { five_hour: { used_percentage: 68, resets_at: t + 2 * 3600 + 840 }, seven_day: { used_percentage: 42, resets_at: t + 3 * 86400 } },
});
await hook('vespera', 'UserPromptSubmit');
await hook('vespera', 'SubagentStart', { agent_id: 'v1', agent_type: 'Explore' });
await hook('vespera', 'SubagentStart', { agent_id: 'v2', agent_type: 'Plan' });
await hook('vespera', 'Notification', { notification_type: 'permission_prompt', message: 'Permitir Bash?' });
await post('/ingest/statusline', { session_id: 'sinapse', session_name: 'Validando correção', cwd: 'C:/code/sinapse', model: { display_name: 'Sonnet' }, context_window: { used_percentage: 12 } });
await hook('sinapse', 'UserPromptSubmit');
await hook('sinapse', 'SubagentStart', { agent_id: 's1', agent_type: 'general-purpose' });
console.log(JSON.stringify(await (await fetch(BASE + '/usage')).json(), null, 2));
