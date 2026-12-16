#!/usr/bin/env node
// Configura os hooks do Codex CLI (OpenAI) para mostrar o GPT na placa, sem apagar o resto do
// ~/.codex/hooks.json. Faz backup antes. Rodar de novo não duplica nada.
//
//   node install-codex-hooks.mjs                              (envia direto à placa: http://claude-monitor.local)
//   node install-codex-hooks.mjs --board http://IP-DA-PLACA   (se o nome não funcionar na sua rede)
//   node install-codex-hooks.mjs --remove
//
// Depois, abra o Codex e aprove os hooks novos em /hooks (o Codex só roda hooks revisados).
// O nome da máquina é o mesmo do Claude (install-claude-settings.mjs --name).

import fs from 'node:fs';
import path from 'node:path';
import { fileURLToPath } from 'node:url';
import { DEFAULT_BOARD } from './lib/board.mjs';
import { codexHome } from './lib/codex.mjs';
import { machineName } from './lib/machine.mjs';
import os from 'node:os';

const dir = path.dirname(fileURLToPath(import.meta.url));
const file = path.join(codexHome(), 'hooks.json');
const argv = process.argv.slice(2);
const opt = (name) => { const i = argv.indexOf(name); return i >= 0 ? argv[i + 1]?.replace(/\/$/, '') : null; };
const remove = argv.includes('--remove');
const board = opt('--board') ?? DEFAULT_BOARD;
const URL_OK = /^https?:\/\/[A-Za-z0-9.\-]+(:\d{1,5})?$|^https?:\/\/\[[0-9A-Fa-f:]+\](:\d{1,5})?$/;
if (!URL_OK.test(board)) {
  console.error(`--board precisa ser só o endereço, como http://192.168.0.50 ou http://claude-monitor.local (recebi: ${board})`);
  process.exit(1);
}
const quote = (p) => `"${p.replace(/(["\\$`])/g, '\\$1')}"`;
const relay = quote(path.join(dir, 'relay.mjs').replace(/\\/g, '/'));

const EVENTS = ['SessionStart', 'SessionEnd', 'UserPromptSubmit', 'PostToolUse', 'PermissionRequest',
  'SubagentStart', 'SubagentStop', 'Stop'];
// SessionEnd sempre roda esperando: tempo curto para não segurar a saída do Codex.
const handler = (ev) => ({ type: 'command', command: `node ${relay} codex ${board}`, async: ev !== 'SessionEnd',
  timeout: ev === 'SessionEnd' ? 3 : 10 });

let cfg = {};
if (fs.existsSync(file)) {
  cfg = JSON.parse(fs.readFileSync(file, 'utf8'));
  const bak = `${file}.bak-${new Date().toISOString().replace(/[:.]/g, '-')}`;
  fs.copyFileSync(file, bak);
  console.log(`Backup: ${bak}`);
} else {
  fs.mkdirSync(path.dirname(file), { recursive: true });
}

const ours = (h) => h.type === 'command' && /relay\.mjs"? codex/.test(h.command ?? '');
for (const ev of Object.keys(cfg.hooks ?? {})) {
  cfg.hooks[ev] = cfg.hooks[ev].filter(g => !g.hooks?.some(ours));
  if (!cfg.hooks[ev].length) delete cfg.hooks[ev];
}
if (cfg.hooks && !Object.keys(cfg.hooks).length) delete cfg.hooks;

if (!remove) {
  cfg.hooks ??= {};
  for (const ev of EVENTS) cfg.hooks[ev] = [...(cfg.hooks[ev] ?? []), { hooks: [handler(ev)] }];
}

fs.writeFileSync(file, JSON.stringify(cfg, null, 2) + '\n');
if (remove) {
  console.log(`Hooks do monitor removidos: ${file}`);
} else {
  const monitorDir = process.env.CLAUDE_MONITOR_DIR ?? path.join(os.homedir(), '.claude-monitor');
  console.log(`Pronto (direto para a placa ${board}): ${file}`);
  console.log(`As sessões do Codex aparecem na placa com a etiqueta "GPT" e o nome desta máquina (${machineName({ dir: monitorDir })}).`);
  console.log('Abra o Codex e aprove os hooks novos em /hooks. Sem isso o Codex não os roda.');
  console.log('Para não consultar o uso no ChatGPT (endpoint não oficial): CODEX_USAGE_EVERY_S=0 no ambiente do Codex.');
}
