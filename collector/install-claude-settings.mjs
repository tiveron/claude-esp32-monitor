#!/usr/bin/env node
// Configura o Claude Code (statusLine + hooks) para alimentar o Claude Monitor sem apagar o resto
// do ~/.claude/settings.json. Faz backup antes. Rodar de novo não duplica nada.
//
//   node install-claude-settings.mjs --board http://IP-DA-PLACA   (sem serviço: envia direto à placa)
//   node install-claude-settings.mjs --url http://IP-DO-PC:8787   (com o server.mjs)
//   node install-claude-settings.mjs --remove

import fs from 'node:fs';
import os from 'node:os';
import path from 'node:path';
import { fileURLToPath } from 'node:url';

const dir = path.dirname(fileURLToPath(import.meta.url));
const file = path.join(os.homedir(), '.claude', 'settings.json');
const argv = process.argv.slice(2);
const opt = (name) => { const i = argv.indexOf(name); return i >= 0 ? argv[i + 1]?.replace(/\/$/, '') : null; };
const remove = argv.includes('--remove');
const board = opt('--board');
const base = opt('--url') ?? 'http://127.0.0.1:8787';
const posix = (p) => p.replace(/\\/g, '/');

const EVENTS = ['SessionStart', 'SessionEnd', 'UserPromptSubmit', 'PostToolUse', 'PostToolUseFailure',
  'PermissionRequest', 'PermissionDenied', 'Notification', 'SubagentStart', 'SubagentStop', 'Stop', 'StopFailure'];

let statusLine, hook;
if (board) {
  const relay = posix(path.join(dir, 'relay.mjs'));
  statusLine = { type: 'command', command: `node ${relay} statusline ${board}`, refreshInterval: 300 };
  hook = { type: 'command', command: `node ${relay} hook ${board}`, async: true, timeout: 10 };
} else {
  const sl = posix(path.join(dir, 'statusline.mjs'));
  statusLine = { type: 'command', command: opt('--url') ? `node ${sl} ${base}` : `node ${sl}` };
  hook = { type: 'http', url: `${base}/ingest/hook`, timeout: 2 };
}

let cfg = {};
if (fs.existsSync(file)) {
  cfg = JSON.parse(fs.readFileSync(file, 'utf8'));
  const bak = `${file}.bak-${new Date().toISOString().replace(/[:.]/g, '-')}`;
  fs.copyFileSync(file, bak);
  console.log(`Backup: ${bak}`);
} else {
  fs.mkdirSync(path.dirname(file), { recursive: true });
}

const ours = (h) => (h.type === 'http' && /\/ingest\/hook$/.test(h.url ?? '')) ||
                    (h.type === 'command' && /relay\.mjs hook/.test(h.command ?? ''));
const ourStatus = (s) => /statusline\.mjs|relay\.mjs statusline/.test(s?.command ?? '');

// Tira o que for nosso (versões antigas incluídas)
if (ourStatus(cfg.statusLine)) delete cfg.statusLine;
for (const ev of Object.keys(cfg.hooks ?? {})) {
  cfg.hooks[ev] = cfg.hooks[ev].filter(g => !g.hooks?.some(ours));
  if (!cfg.hooks[ev].length) delete cfg.hooks[ev];
}
if (cfg.hooks && !Object.keys(cfg.hooks).length) delete cfg.hooks;

if (!remove) {
  if (cfg.statusLine) console.log(`Atenção: já existe outra statusLine (${cfg.statusLine.command}). Ela foi mantida.`);
  else cfg.statusLine = statusLine;
  cfg.hooks ??= {};
  for (const ev of EVENTS) cfg.hooks[ev] = [...(cfg.hooks[ev] ?? []), { hooks: [{ ...hook }] }];
}

fs.writeFileSync(file, JSON.stringify(cfg, null, 2) + '\n');
console.log(remove ? 'Configuração do monitor removida.' : `Pronto (${board ? 'direto para a placa ' + board : 'serviço ' + base}): ${file}`);
console.log('Abra uma sessão nova do Claude Code para valer.');
