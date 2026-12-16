// Nome deste computador no painel da placa (várias máquinas mandam para a mesma placa).
// Ordem: variável CLAUDE_MONITOR_NAME, ~/.claude-monitor/config.json ({"name": "PC casa"}, gravado pelo
// install-claude-settings.mjs --name), e por fim o nome do computador (hostname, sem o domínio).
import fs from 'node:fs';
import os from 'node:os';
import path from 'node:path';

export const MAX_NAME = 20;   // a placa guarda até 23 bytes; acentos ocupam 2

export function cleanName(v) {
  if (typeof v !== 'string') return null;
  let s = v.replace(/[\u0000-\u001f]/g, ' ').replace(/\s+/g, ' ').trim();
  if (!s) return null;
  const chars = [...s];
  if (chars.length > MAX_NAME) s = chars.slice(0, MAX_NAME).join('').trim();
  while (Buffer.byteLength(s) > 23) s = [...s].slice(0, -1).join('');
  return s;
}

export function hostName(host = os.hostname()) {
  return cleanName(String(host ?? '').split('.')[0]) ?? 'PC';
}

const configFile = (dir) => path.join(dir, 'config.json');

export function readConfig(dir) {
  try { return JSON.parse(fs.readFileSync(configFile(dir), 'utf8')) ?? {}; } catch { return {}; }
}

// No Windows, sem apelido, o nome ganha " Win": o WSL costuma ter o mesmo hostname, e o Codex pode rodar
// nos dois ao mesmo tempo (cada um mandaria as suas sessões com o mesmo nome e um apagaria o outro).
export function machineName({ dir, env = process.env, host, platform = process.platform } = {}) {
  const named = cleanName(env.CLAUDE_MONITOR_NAME) ?? cleanName(readConfig(dir).name);
  if (named) return named;
  const h = hostName(host);
  return platform === 'win32' ? cleanName(`${[...h].slice(0, MAX_NAME - 4).join('').trim()} Win`) : h;
}

// name vazio ou null volta para o nome do computador.
export function saveMachineName(dir, name) {
  const cfg = readConfig(dir);
  const clean = cleanName(name);
  if (clean) cfg.name = clean; else delete cfg.name;
  fs.mkdirSync(dir, { recursive: true, mode: 0o700 });
  fs.writeFileSync(configFile(dir), JSON.stringify(cfg, null, 2) + '\n', { mode: 0o600 });
  return clean;
}
