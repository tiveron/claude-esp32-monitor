#!/usr/bin/env node
// Modo sem serviço: o Claude Code chama este script (statusLine e hooks) e ele envia a tela pronta
// direto para a placa. O estado entre chamadas fica em ~/.claude-monitor/state.json.
//
//   node relay.mjs statusline [http://claude-monitor.local]   (statusLine: imprime a linha e envia)
//   node relay.mjs hook [http://claude-monitor.local]         (hooks: registra o evento e envia)
//
// Sem endereço, usa http://claude-monitor.local (a placa se anuncia por mDNS). Um IP também serve.
//
// Com uma sessão aberta, a statusLine também lê o uso da conta (inclui o app) no máximo a cada
// USAGE_EVERY_S segundos (padrão 300). Opcional: MONITOR_TOKEN (cabeçalho X-Monitor-Token).
//
// Vários computadores podem mandar para a mesma placa: cada envio leva "machine" com o nome deste
// (lib/machine.mjs: CLAUDE_MONITOR_NAME, ~/.claude-monitor/config.json ou o hostname).

import fs from 'node:fs';
import os from 'node:os';
import path from 'node:path';
import { createState, ingestStatusline, ingestHook, ingestLimits, ingestTranscript, usageView } from './lib/state.mjs';
import { createHistory, recordHistory, historyView } from './lib/history.mjs';
import { fetchUsage } from './lib/oauth-usage.mjs';
import { lastUsage } from './lib/transcript.mjs';
import { DEFAULT_BOARD, resolveBoard } from './lib/board.mjs';
import { machineName } from './lib/machine.mjs';

const [mode, boardArg] = process.argv.slice(2);
const BOARD = (boardArg ?? process.env.CLAUDE_MONITOR_BOARD ?? DEFAULT_BOARD).replace(/\/$/, '');
const DIR = process.env.CLAUDE_MONITOR_DIR ?? path.join(os.homedir(), '.claude-monitor');
const STATE = path.join(DIR, 'state.json');
const LOCK = path.join(DIR, 'lock');
const HISTORY = path.join(DIR, 'history.json'); // aba Consumo: pico do 5h e custo por hora (8 dias)
const USAGE_EVERY_S = Number(process.env.USAGE_EVERY_S ?? 300);

const sleep = (ms) => new Promise(r => setTimeout(r, ms));

// Trava simples entre processos (hooks podem rodar ao mesmo tempo).
async function withLock(fn) {
  fs.mkdirSync(DIR, { recursive: true, mode: 0o700 });   // só o próprio usuário lê o estado
  for (let i = 0; i < 40; i++) {
    try { fs.mkdirSync(LOCK); break; } catch {
      try { if (Date.now() - fs.statSync(LOCK).mtimeMs > 3000) fs.rmdirSync(LOCK); } catch {}
      await sleep(25);
    }
  }
  try { return await fn(); } finally { try { fs.rmdirSync(LOCK); } catch {} }
}

function readJson(file) {
  try { return JSON.parse(fs.readFileSync(file, 'utf8')); } catch { return {}; }
}
function writeJson(file, obj) {
  const tmp = `${file}.${process.pid}.tmp`;
  fs.writeFileSync(tmp, JSON.stringify(obj), { mode: 0o600 });
  fs.renameSync(tmp, file);
}
const load = () => readJson(STATE);
const save = (obj) => writeJson(STATE, obj);

async function post(base, view) {
  await fetch(`${base}/usage`, {
    method: 'POST',
    headers: { 'Content-Type': 'application/json', ...(process.env.MONITOR_TOKEN ? { 'X-Monitor-Token': process.env.MONITOR_TOKEN } : {}) },
    body: JSON.stringify(view),
    signal: AbortSignal.timeout(1500),
  });
}

async function send(view) {
  if (!BOARD || BOARD === 'off') return;
  // Placa desligada ou fora da rede não pode atrapalhar o Claude Code: erros são ignorados.
  const target = await resolveBoard(BOARD, { dir: DIR }).catch(() => null);
  if (!target) return;
  try {
    await post(target.url, view);
  } catch {
    // O IP guardado pode ter mudado (roteador deu outro): procura o nome de novo e tenta mais uma vez.
    if (!target.cached) return;
    const again = await resolveBoard(BOARD, { dir: DIR, force: true }).catch(() => null);
    if (again && again.ip !== target.ip) await post(again.url, view).catch(() => {});
  }
}

function hhmm(epoch) {
  const d = new Date(epoch * 1000);
  return `${String(d.getHours()).padStart(2, '0')}:${String(d.getMinutes()).padStart(2, '0')}`;
}

function statusText(j, limits) {
  const parts = [j.model?.display_name ?? 'Claude'];
  const ctx = j.context_window?.used_percentage;
  if (typeof ctx === 'number') parts.push(`ctx ${Math.round(ctx)}%`);
  const f = limits?.five_hour, w = limits?.seven_day;
  if (f) parts.push(`5h ${Math.round(f.pct)}%${f.resets_at ? ` (reset ${hhmm(f.resets_at)})` : ''}`);
  if (w) parts.push(`sem ${Math.round(w.pct)}%`);
  return parts.join(' · ');
}

async function main() {
  let raw = '';
  for await (const c of process.stdin) raw += c;
  let j;
  try { j = JSON.parse(raw); } catch { if (mode === 'statusline') console.log('Claude'); return; }

  // Uso da conta pela API só na statusLine, sem segurar a trava durante a rede.
  let account = null;
  if (mode === 'statusline' && USAGE_EVERY_S > 0) {
    const last = load().usage_checked_at ?? 0;
    if (Date.now() / 1000 - last >= USAGE_EVERY_S) {
      try { account = await fetchUsage(); } catch { account = false; }
    }
  }

  // Nos hooks, o transcript dá os tokens mesmo antes de a statusLine rodar para a sessão.
  const usage = mode !== 'statusline' && typeof j.transcript_path === 'string' ? lastUsage(j.transcript_path) : null;

  const view = await withLock(async () => {
    const saved = load();
    const state = createState(saved.state);
    const now = Math.floor(Date.now() / 1000);
    if (mode === 'statusline') ingestStatusline(state, j, now);
    else {
      ingestHook(state, j, now);
      if (usage) ingestTranscript(state, j.session_id, usage, now);
    }
    if (account) ingestLimits(state, account, now);
    const v = usageView(state, now); // também remove sessões antigas do estado
    save({ state, usage_checked_at: account === null ? saved.usage_checked_at : now });
    // Histórico da aba Consumo: grava à parte e manda só o resumo para a placa.
    try {
      const hist = createHistory(readJson(HISTORY));
      if (recordHistory(hist, state, now, v.tz_offset_s)) writeJson(HISTORY, hist);
      v.hist = historyView(hist, now, v.tz_offset_s);
    } catch {}
    return v;
  });

  view.machine = machineName({ dir: DIR });

  if (mode === 'statusline') {
    const L = view.limits;
    console.log(statusText(j, L.five_hour || L.seven_day ? L : null));
  }
  await send(view);
}

main().catch(() => { if (mode === 'statusline') console.log('Claude'); });
