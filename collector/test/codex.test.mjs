import { test } from 'node:test';
import assert from 'node:assert/strict';
import fs from 'node:fs';
import os from 'node:os';
import path from 'node:path';
import { spawnSync } from 'node:child_process';
import { fileURLToPath } from 'node:url';
import { codexRollout, codexLimits, parseCodexUsage, prettyGpt, readCodexAuth } from '../lib/codex.mjs';

const here = path.dirname(fileURLToPath(import.meta.url));
const tmp = () => fs.mkdtempSync(path.join(os.tmpdir(), 'codex-'));

function rollout(dir, lines) {
  const f = path.join(dir, 'rollout-2026-12-16T10-00-00-abc.jsonl');
  fs.writeFileSync(f, lines.map(l => JSON.stringify(l)).join('\n') + '\n');
  return f;
}

const usage = (inp, cached, out, total) => ({ input_tokens: inp, cached_input_tokens: cached, output_tokens: out,
  reasoning_output_tokens: 0, total_tokens: total });

const SAMPLE = [
  { timestamp: '2026-12-16T10:00:00.000Z', type: 'session_meta', payload: { id: 'abc', cwd: '/home/u/app' } },
  { timestamp: '2026-12-16T10:00:01.000Z', type: 'turn_context', payload: { model: 'gpt-5.2-codex', cwd: '/home/u/app' } },
  { timestamp: '2026-12-16T10:00:05.000Z', type: 'event_msg', payload: { type: 'token_count', info: null,
    rate_limits: { limit_id: 'codex', primary: { used_percent: 10, window_minutes: 300, resets_at: 1797400000 },
      secondary: { used_percent: 3, window_minutes: 10080, resets_at: 1797900000 } } } },
  { timestamp: '2026-12-16T10:01:00.000Z', type: 'event_msg', payload: { type: 'token_count',
    info: { total_token_usage: usage(50000, 30000, 2000, 52000), last_token_usage: usage(40000, 30000, 1000, 70000),
      model_context_window: 272000 },
    rate_limits: { limit_id: 'codex', primary: { used_percent: 12.5, window_minutes: 300, resets_at: 1797400000 },
      secondary: { used_percent: 4, window_minutes: 10080, resets_at: 1797900000 } } } },
  { timestamp: '2026-12-16T10:01:01.000Z', type: 'event_msg', payload: { type: 'token_count', info: null,
    rate_limits: { limit_id: 'other_model', primary: { used_percent: 90, window_minutes: 300 } } } },
];

test('nome do modelo do GPT', () => {
  assert.equal(prettyGpt('gpt-5.2-codex'), 'GPT-5.2 Codex');
  assert.equal(prettyGpt('gpt-5-codex-mini'), 'GPT-5 Codex Mini');
  assert.equal(prettyGpt('gpt-5'), 'GPT-5');
  assert.equal(prettyGpt('o4-mini'), 'o4-mini');
  assert.equal(prettyGpt(null), null);
});

test('rollout: tokens, contexto, modelo e o limite do Codex (ignora outros limites)', () => {
  const r = codexRollout(rollout(tmp(), SAMPLE));
  assert.equal(r.model_id, 'gpt-5.2-codex');
  assert.equal(r.in_tok, 50000);
  assert.equal(r.out_tok, 2000);
  assert.equal(r.cache_read, 30000);
  assert.equal(r.ctx_size, 272000);
  assert.equal(r.ctx_pct, 22);   // (70000-12000)/(272000-12000)
  assert.deepEqual(r.limits, { five_hour: { pct: 12.5, resets_at: 1797400000 }, seven_day: { pct: 4, resets_at: 1797900000 } });
  assert.equal(r.limits_at, Date.parse('2026-12-16T10:01:00.000Z') / 1000);
});

test('rollout ausente ou sem dados úteis', () => {
  assert.equal(codexRollout(path.join(tmp(), 'nada.jsonl')), null);
  assert.equal(codexRollout(undefined), null);
  assert.equal(codexRollout(rollout(tmp(), [SAMPLE[0]])), null);
});

test('janelas sem tamanho preenchem o que falta, na ordem', () => {
  assert.deepEqual(codexLimits({ used_percent: 7 }, null), { five_hour: { pct: 7, resets_at: null }, seven_day: null });
  // Plano só com janela semanal
  assert.deepEqual(codexLimits({ used_percent: 20, window_minutes: 10080, resets_at: 5 }, null),
    { five_hour: null, seven_day: { pct: 20, resets_at: 5 } });
  assert.equal(codexLimits(null, null), null);
});

test('resposta do endpoint de uso do ChatGPT', () => {
  const u = parseCodexUsage({ plan_type: 'plus', rate_limit: {
    primary_window: { used_percent: 33, limit_window_seconds: 18000, reset_at: 100 },
    secondary_window: { used_percent: 8, limit_window_seconds: 604800, reset_at: 200 } } });
  assert.deepEqual(u, { five_hour: { pct: 33, resets_at: 100 }, seven_day: { pct: 8, resets_at: 200 } });
  assert.throws(() => parseCodexUsage({}), /rate_limit/);
});

test('login do Codex: só a conta do ChatGPT serve', () => {
  const home = tmp();
  assert.throws(() => readCodexAuth(home), /não encontrado/);
  fs.writeFileSync(path.join(home, 'auth.json'), JSON.stringify({ OPENAI_API_KEY: 'sk-x', tokens: null }));
  assert.throws(() => readCodexAuth(home), /conta do ChatGPT/);
  fs.writeFileSync(path.join(home, 'auth.json'), JSON.stringify({ tokens: { access_token: ' t ', account_id: 'acc' } }));
  assert.deepEqual(readCodexAuth(home), { token: 't', account: 'acc' });
});

test('relay codex: guarda à parte, não imprime nada e marca provider gpt', () => {
  const dir = tmp();
  const f = rollout(dir, SAMPLE);
  const run = (j) => spawnSync(process.execPath, [path.join(here, '..', 'relay.mjs'), 'codex', 'off'], {
    input: JSON.stringify(j), encoding: 'utf8',
    env: { ...process.env, CLAUDE_MONITOR_DIR: dir, CODEX_USAGE_EVERY_S: '0' },
  });
  const base = { session_id: 's1', transcript_path: f, cwd: '/home/u/app', model: 'gpt-5.2-codex' };
  let r = run({ ...base, hook_event_name: 'SessionStart', source: 'startup' });
  assert.equal(r.status, 0);
  assert.equal(r.stdout, '');
  r = run({ ...base, hook_event_name: 'UserPromptSubmit', prompt: 'oi' });
  assert.equal(r.stdout, '');
  const saved = JSON.parse(fs.readFileSync(path.join(dir, 'codex-state.json'), 'utf8'));
  const s = saved.state.sessions.s1;
  assert.equal(s.status, 'working');
  assert.equal(s.model, 'GPT-5.2 Codex');
  assert.equal(s.project, 'app');
  assert.equal(s.ctx_pct, 22);
  assert.equal(saved.state.limits.five_hour.pct, 12.5);
  assert.ok(!fs.existsSync(path.join(dir, 'state.json')), 'não mexe no estado do Claude');
});
