#!/usr/bin/env node
// Serviço do Claude Monitor. Sem dependências: só Node.js 18+.
//   POST /ingest/statusline  <- statusline.mjs (JSON da statusLine do Claude Code)
//   POST /ingest/hook        <- hooks HTTP do Claude Code (sessões, agentes, aprovações)
//   POST /ingest/limits      <- usage-poller.mjs (limites lidos direto da conta, incluem uso no app)
//   GET  /usage              -> JSON compacto para a placa
//   GET  /                   -> prévia da tela 480x480 no navegador
//   GET  /health, GET /debug/hooks (últimos 20 eventos de hook, brutos)
// Variáveis: PORT (8787), HOST (0.0.0.0), MONITOR_TOKEN (opcional, exigido nos POST),
//            STATE_FILE (data/state.json), USAGE_POLL_S (300; 0 desliga a leitura direta da conta)

import http from 'node:http';
import fs from 'node:fs';
import path from 'node:path';
import { fileURLToPath } from 'node:url';
import { createState, ingestStatusline, ingestHook, ingestLimits, usageView } from './lib/state.mjs';
import { fetchUsage } from './lib/oauth-usage.mjs';

const dir = path.dirname(fileURLToPath(import.meta.url));
const PORT = Number(process.env.PORT ?? 8787);
const HOST = process.env.HOST ?? '0.0.0.0';
const TOKEN = process.env.MONITOR_TOKEN || null;
const STATE_FILE = process.env.STATE_FILE ?? path.join(dir, 'data', 'state.json');
const PREVIEW = path.join(dir, 'public', 'preview.html');

let saved = null;
try { saved = JSON.parse(fs.readFileSync(STATE_FILE, 'utf8')); } catch {}
const state = createState(saved);
const recentHooks = []; // últimos eventos brutos, para conferir nomes de campos (GET /debug/hooks)

let saveTimer = null;
function scheduleSave() {
  if (saveTimer) return;
  saveTimer = setTimeout(() => {
    saveTimer = null;
    fs.mkdirSync(path.dirname(STATE_FILE), { recursive: true });
    const tmp = STATE_FILE + '.tmp';
    fs.writeFileSync(tmp, JSON.stringify(state), { mode: 0o600 });
    fs.renameSync(tmp, STATE_FILE);
  }, 1000);
}

function readBody(req, limit = 256 * 1024) {
  return new Promise((resolve, reject) => {
    let size = 0; const chunks = [];
    req.on('data', c => { size += c.length; if (size > limit) { reject(new Error('too large')); req.destroy(); } else chunks.push(c); });
    req.on('end', () => resolve(Buffer.concat(chunks).toString('utf8')));
    req.on('error', reject);
  });
}

function send(res, code, body, type = 'application/json; charset=utf-8') {
  res.writeHead(code, { 'Content-Type': type, 'Cache-Control': 'no-store', 'Access-Control-Allow-Origin': '*' });
  res.end(body);
}

const server = http.createServer(async (req, res) => {
  const url = new URL(req.url, 'http://x');
  try {
    if (req.method === 'GET' && url.pathname === '/usage') {
      return send(res, 200, JSON.stringify(usageView(state)));
    }
    if (req.method === 'GET' && url.pathname === '/health') {
      return send(res, 200, JSON.stringify({ ok: true, now: Math.floor(Date.now() / 1000) }));
    }
    if (req.method === 'GET' && url.pathname === '/debug/hooks') {
      const ip = req.socket.remoteAddress ?? '';
      if (!/^(::1|127\.|::ffff:127\.)/.test(ip)) return send(res, 403, '{"error":"somente localhost"}');
      return send(res, 200, JSON.stringify(recentHooks, null, 2));
    }
    if (req.method === 'GET' && (url.pathname === '/' || url.pathname === '/preview')) {
      return send(res, 200, fs.readFileSync(PREVIEW), 'text/html; charset=utf-8');
    }
    if (req.method === 'POST' && url.pathname.startsWith('/ingest/')) {
      if (TOKEN && req.headers['x-monitor-token'] !== TOKEN) return send(res, 401, '{"error":"token"}');
      const j = JSON.parse(await readBody(req));
      if (url.pathname === '/ingest/statusline') ingestStatusline(state, j);
      else if (url.pathname === '/ingest/limits') ingestLimits(state, j);
      else if (url.pathname === '/ingest/hook') {
        ingestHook(state, j);
        const { prompt, last_assistant_message, tool_input, tool_response, ...meta } = j; // sem conteúdo da conversa
        recentHooks.unshift({ at: new Date().toISOString(), event: meta }); recentHooks.length = Math.min(recentHooks.length, 20);
      }
      else return send(res, 404, '{"error":"not found"}');
      scheduleSave();
      // 204 sem corpo: o hook não recebe nenhuma decisão, só registramos o evento.
      res.writeHead(204); return res.end();
    }
    send(res, 404, '{"error":"not found"}');
  } catch (e) {
    send(res, 400, JSON.stringify({ error: String(e.message ?? e) }));
  }
});

// Leitura direta da conta: inclui uso no app e no claude.ai, sem depender do Claude Code aberto.
const USAGE_POLL_S = Number(process.env.USAGE_POLL_S ?? 300);
let lastUsageErr = null;
async function pollUsage() {
  let wait = USAGE_POLL_S;
  try {
    ingestLimits(state, await fetchUsage());
    scheduleSave();
    if (lastUsageErr) console.log('Leitura da conta voltou a funcionar');
    lastUsageErr = null;
  } catch (e) {
    if (e.status === 429) wait *= 2;
    if (e.message !== lastUsageErr) console.log(`Leitura da conta: ${e.message}`);
    lastUsageErr = e.message;
  }
  setTimeout(pollUsage, wait * 1000);
}
if (USAGE_POLL_S > 0) pollUsage();

server.listen(PORT, HOST, () => {
  console.log(`Claude Monitor em http://${HOST}:${PORT}  (prévia: http://localhost:${PORT}/ , dados: /usage)`);
});
