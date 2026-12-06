// Lê o uso da conta (5 horas e semana) com o login local do Claude Code.
// Usa o endpoint que o comando /usage do Claude Code consulta. Não é documentado e pode mudar.
// O token é lido a cada consulta, usado só nesta chamada e nunca gravado nem repassado.
import fs from 'node:fs';
import os from 'node:os';
import path from 'node:path';
import { execFile } from 'node:child_process';

const USAGE_URL = 'https://api.anthropic.com/api/oauth/usage';

function readFileCreds(p) {
  try { return fs.readFileSync(p, 'utf8'); } catch { return null; }
}

// No Windows, o Claude Code pode estar só no WSL: lê o arquivo pela distro padrão.
function readWslCreds() {
  return new Promise((resolve) => {
    execFile('wsl.exe', ['-e', 'sh', '-c', 'cat "$HOME/.claude/.credentials.json"'],
      { timeout: 15000, windowsHide: true }, (err, out) => resolve(err ? null : out));
  });
}

export async function readToken() {
  if (process.env.CLAUDE_CODE_OAUTH_TOKEN) return { token: process.env.CLAUDE_CODE_OAUTH_TOKEN, from: 'env' };
  let raw = null, from = null;
  const p = process.env.CLAUDE_CREDENTIALS ?? path.join(os.homedir(), '.claude', '.credentials.json');
  if ((raw = readFileCreds(p))) from = p;
  else if (process.platform === 'win32' && (raw = await readWslCreds())) from = 'WSL';
  if (!raw) throw new Error('login do Claude Code não encontrado (nem no Windows nem no WSL)');
  const j = JSON.parse(raw);
  const o = j.claudeAiOauth ?? j;
  if (!o.accessToken) throw new Error(`accessToken não encontrado (${from})`);
  if (o.expiresAt && o.expiresAt < Date.now()) throw new Error('login expirado: abra o `claude` uma vez para renovar');
  return { token: o.accessToken, from };
}

const toEpoch = (iso) => (iso ? Math.floor(Date.parse(iso) / 1000) : null);
const win = (w) => (w && typeof w.utilization === 'number' ? { pct: w.utilization, resets_at: toEpoch(w.resets_at) } : null);

// Retorna { five_hour, seven_day } no formato de ingestLimits, ou lança erro. err.status = 429 em excesso de consultas.
export async function fetchUsage() {
  const { token } = await readToken();
  const r = await fetch(USAGE_URL, {
    headers: { Authorization: `Bearer ${token}`, 'anthropic-beta': 'oauth-2025-04-20' },
    signal: AbortSignal.timeout(10000),
  });
  if (!r.ok) { const e = new Error(`Anthropic respondeu ${r.status}`); e.status = r.status; throw e; }
  const u = await r.json();
  const out = { five_hour: win(u.five_hour), seven_day: win(u.seven_day) };
  if (!out.five_hour && !out.seven_day) throw new Error('resposta sem five_hour/seven_day: o formato pode ter mudado');
  return out;
}
