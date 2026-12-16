// GPT pelo Codex CLI da OpenAI: leitura do arquivo da sessão (rollout) e do uso da assinatura.
//
// O Codex grava cada sessão em ~/.codex/sessions/AAAA/MM/DD/rollout-*.jsonl. A cada resposta entra uma
// linha {"type":"event_msg","payload":{"type":"token_count","info":{...},"rate_limits":{...}}} com os
// tokens da sessão e o uso dos limites da assinatura (janela de 5 horas e semanal). O formato não é
// uma interface estável: campos ausentes só deixam a informação de fora.
//
// fetchCodexUsage lê o mesmo uso pelo endpoint que o /status do Codex consulta. Não é documentado e
// pode mudar. O token é lido a cada consulta, usado só nesta chamada e nunca gravado nem repassado.
import fs from 'node:fs';
import os from 'node:os';
import path from 'node:path';

const USAGE_URL = 'https://chatgpt.com/backend-api/wham/usage';
const BASELINE_TOKENS = 12000;   // o mesmo desconto que o Codex usa para mostrar o contexto

export function codexHome(env = process.env) {
  return env.CODEX_HOME || path.join(os.homedir(), '.codex');
}

// "gpt-5.2-codex" -> "GPT-5.2 Codex"; "o4-mini" fica como veio.
export function prettyGpt(id) {
  if (typeof id !== 'string' || !id) return null;
  const m = /^gpt-([\d.]+)(?:-(.+))?$/i.exec(id.trim());
  if (!m) return id.slice(0, 24);
  const rest = (m[2] ?? '').split('-').filter(Boolean)
    .map(w => (/^\d/.test(w) ? w : w[0].toUpperCase() + w.slice(1))).join(' ');
  return `GPT-${m[1]}${rest ? ' ' + rest : ''}`.slice(0, 24);
}

const num = (v) => (typeof v === 'number' && Number.isFinite(v) ? v : null);

// Uma janela do Codex -> { pct, resets_at } (o formato de ingestLimits) e o tamanho em minutos.
function codexWindow(w) {
  if (!w || num(w.used_percent) == null) return null;
  const mins = num(w.window_minutes) ?? (num(w.limit_window_seconds) != null ? Math.ceil(w.limit_window_seconds / 60) : null);
  const resets = num(w.resets_at) ?? num(w.reset_at);
  return { pct: Math.max(0, w.used_percent), resets_at: resets, mins };
}

// Primária e secundária -> five_hour e seven_day pelo tamanho da janela (até 5 h = curta).
export function codexLimits(primary, secondary) {
  const out = { five_hour: null, seven_day: null };
  const rest = [];
  for (const w of [codexWindow(primary), codexWindow(secondary)]) {
    if (!w) continue;
    if (w.mins == null) { rest.push(w); continue; }
    const k = w.mins <= 300 ? 'five_hour' : 'seven_day';
    if (!out[k]) out[k] = w; else rest.push(w);
  }
  for (const w of rest) { if (!out.five_hour) out.five_hour = w; else if (!out.seven_day) out.seven_day = w; }
  for (const k of ['five_hour', 'seven_day']) if (out[k]) out[k] = { pct: out[k].pct, resets_at: out[k].resets_at };
  return out.five_hour || out.seven_day ? out : null;
}

function readTail(file, maxBytes) {
  let fd;
  try {
    fd = fs.openSync(file, 'r');
    const size = fs.fstatSync(fd).size;
    const len = Math.min(size, maxBytes);
    const buf = Buffer.alloc(len);
    fs.readSync(fd, buf, 0, len, size - len);
    return buf.toString('utf8');
  } catch {
    return null;   // sessão já compactada (.jsonl.zst), sem arquivo ou sem permissão
  } finally {
    if (fd !== undefined) try { fs.closeSync(fd); } catch {}
  }
}

// Últimos tokens, contexto, modelo e limites da sessão, lidos do fim do rollout (até 512 KB).
// Retorna null se nada foi achado. limits_at = hora (epoch s) da linha que trouxe os limites.
export function codexRollout(file, maxBytes = 512 * 1024) {
  const text = typeof file === 'string' ? readTail(file, maxBytes) : null;
  if (!text) return null;
  const lines = text.split('\n');
  let info = null, limits = null, limitsAt = null, model = null;
  for (let i = lines.length - 1; i >= 0 && !(info && limits && model); i--) {
    const line = lines[i];
    const tc = line.includes('"token_count"'), ctx = line.includes('"turn_context"');
    if (!tc && !ctx) continue;
    let e;
    try { e = JSON.parse(line); } catch { continue; }   // a primeira linha pode estar cortada
    const p = e.payload ?? e;
    if (ctx && !model && e.type === 'turn_context' && typeof p.model === 'string') model = p.model;
    if (!tc || p.type !== 'token_count') continue;
    if (!info && p.info?.total_token_usage) info = p.info;
    const rl = p.rate_limits;
    // Só o limite do próprio Codex (limit_id "codex" ou ausente nas versões antigas).
    if (!limits && rl && (rl.limit_id == null || rl.limit_id === 'codex')) {
      limits = codexLimits(rl.primary, rl.secondary);
      if (limits) limitsAt = e.timestamp ? Math.floor(Date.parse(e.timestamp) / 1000) || null : null;
    }
  }
  if (!info && !limits && !model) return null;
  const out = { model_id: model, limits, limits_at: limitsAt };
  if (info) {
    const tot = info.total_token_usage, last = info.last_token_usage ?? {};
    out.in_tok = num(tot.input_tokens);
    out.out_tok = num(tot.output_tokens);
    out.cache_read = num(tot.cached_input_tokens);
    const win = num(info.model_context_window);
    out.ctx_size = win;
    const used = num(last.total_tokens);
    if (win && used != null && win > BASELINE_TOKENS) {
      const eff = win - BASELINE_TOKENS;
      out.ctx_pct = Math.round(Math.min(100, Math.max(0, (used - BASELINE_TOKENS) / eff * 100)));
    }
  }
  return out;
}

// Login do Codex (entrar com a conta do ChatGPT). Login por chave de API não tem limite de assinatura.
export function readCodexAuth(home = codexHome()) {
  let j;
  try { j = JSON.parse(fs.readFileSync(path.join(home, 'auth.json'), 'utf8')); } catch {
    throw new Error('login do Codex não encontrado (~/.codex/auth.json)');
  }
  const token = typeof j.tokens?.access_token === 'string' ? j.tokens.access_token.trim() : '';
  if (!token) throw new Error('o Codex não está logado com a conta do ChatGPT');
  return { token, account: typeof j.tokens.account_id === 'string' ? j.tokens.account_id : null };
}

// Retorna { five_hour, seven_day } no formato de ingestLimits, ou lança erro (err.status com o HTTP).
export async function fetchCodexUsage({ home } = {}) {
  const { token, account } = readCodexAuth(home);
  const r = await fetch(USAGE_URL, {
    headers: {
      Authorization: `Bearer ${token}`,
      'User-Agent': 'codex-cli',
      ...(account ? { 'ChatGPT-Account-Id': account } : {}),
    },
    signal: AbortSignal.timeout(10000),
  });
  if (!r.ok) { const e = new Error(`ChatGPT respondeu ${r.status}`); e.status = r.status; throw e; }
  return parseCodexUsage(await r.json());
}

export function parseCodexUsage(u) {
  const rl = u?.rate_limit ?? u?.rateLimit;
  const out = rl ? codexLimits(rl.primary_window ?? rl.primary, rl.secondary_window ?? rl.secondary) : null;
  if (!out) throw new Error('resposta sem rate_limit: o formato pode ter mudado');
  return out;
}
