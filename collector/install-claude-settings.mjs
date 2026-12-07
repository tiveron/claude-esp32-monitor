#!/usr/bin/env node
// Configura o Claude Code (statusLine + hooks) para alimentar o Claude Monitor sem apagar o resto
// do ~/.claude/settings.json. Faz backup antes. Rodar de novo não duplica nada.
//
//   node install-claude-settings.mjs                              (envia direto à placa: http://claude-monitor.local)
//   node install-claude-settings.mjs --board http://IP-DA-PLACA   (se o nome não funcionar na sua rede)
//   node install-claude-settings.mjs --name "PC casa"             (nome deste computador na placa; padrão: hostname)
//   node install-claude-settings.mjs --url http://IP-DO-PC:8787   (modo antigo, com o server.mjs)
//   node install-claude-settings.mjs --remove

import fs from 'node:fs';
import os from 'node:os';
import path from 'node:path';
import { fileURLToPath } from 'node:url';
import { DEFAULT_BOARD, resolveBoard, isWsl } from './lib/board.mjs';
import { machineName, saveMachineName } from './lib/machine.mjs';

const dir = path.dirname(fileURLToPath(import.meta.url));
const file = path.join(os.homedir(), '.claude', 'settings.json');
const argv = process.argv.slice(2);
const opt = (name) => { const i = argv.indexOf(name); return i >= 0 ? argv[i + 1]?.replace(/\/$/, '') : null; };
const remove = argv.includes('--remove');
const board = opt('--board') ?? (opt('--url') ? null : DEFAULT_BOARD);
const base = opt('--url') ?? 'http://127.0.0.1:8787';
const posix = (p) => p.replace(/\\/g, '/');
// O comando vai para o settings.json e roda num shell: o caminho vai entre aspas e o endereço só
// pode ser http(s)://host[:porta], sem espaços nem caracteres que o shell interprete.
const quote = (p) => `"${p.replace(/(["\\$`])/g, '\\$1')}"`;
const URL_OK = /^https?:\/\/[A-Za-z0-9.\-]+(:\d{1,5})?$|^https?:\/\/\[[0-9A-Fa-f:]+\](:\d{1,5})?$/;
for (const [flag, v] of [['--board', opt('--board')], ['--url', opt('--url')]]) {
  if (v != null && !URL_OK.test(v)) {
    console.error(`${flag} precisa ser só o endereço, como http://192.168.0.50 ou http://claude-monitor.local (recebi: ${v})`);
    process.exit(1);
  }
}
const monitorDir = process.env.CLAUDE_MONITOR_DIR ?? path.join(os.homedir(), '.claude-monitor');

const EVENTS = ['SessionStart', 'SessionEnd', 'UserPromptSubmit', 'PostToolUse', 'PostToolUseFailure',
  'PermissionRequest', 'PermissionDenied', 'Notification', 'SubagentStart', 'SubagentStop', 'Stop', 'StopFailure'];

let statusLine, hook;
if (board) {
  const relay = quote(posix(path.join(dir, 'relay.mjs')));
  statusLine = { type: 'command', command: `node ${relay} statusline ${board}`, refreshInterval: 60 };
  hook = { type: 'command', command: `node ${relay} hook ${board}`, async: true, timeout: 10 };
} else {
  const sl = quote(posix(path.join(dir, 'statusline.mjs')));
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
                    (h.type === 'command' && /relay\.mjs"? hook/.test(h.command ?? ''));
const ourStatus = (s) => /statusline\.mjs|relay\.mjs"? statusline/.test(s?.command ?? '');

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
if (!remove && board) {
  // --name "PC casa" grava o apelido; --name "" volta ao nome do computador.
  if (argv.includes('--name')) saveMachineName(monitorDir, argv[argv.indexOf('--name') + 1] ?? '');
  console.log(`Nome desta máquina na placa: ${machineName({ dir: monitorDir })}` +
    (argv.includes('--name') ? '' : ' (para trocar: --name "PC casa")'));
}
console.log(remove ? 'Configuração do monitor removida.' : `Pronto (${board ? 'direto para a placa ' + board : 'serviço ' + base}): ${file}`);

// Confere se a placa responde agora (não impede a instalação).
if (!remove && board) {
  const t = await resolveBoard(board, { force: true }).catch(() => null);
  if (!t) {
    console.log(`Não achei ${new URL(board).hostname} agora. A placa está ligada e na mesma rede?` +
      (isWsl() ? ' (no WSL o nome é procurado pelo Windows)' : ''));
    console.log('Ela volta a ser procurada sozinha. Se o nome nunca funcionar, rode de novo com --board http://IP-DA-PLACA (o IP aparece na engrenagem da placa).');
  } else {
    let ok = false;
    try { ok = (await fetch(`${t.url}/usage`, { signal: AbortSignal.timeout(3000) })).ok; } catch {}
    console.log(ok ? `Placa encontrada${t.ip ? ` em ${t.ip}` : ''}.` : `${t.ip ?? t.url} não respondeu agora; confira se a placa está ligada.`);
  }
}
console.log('Abra uma sessão nova do Claude Code para valer.');
