// Endereço da placa. Padrão: http://claude-monitor.local (a placa se anuncia por mDNS).
// Windows e macOS resolvem nomes .local sozinhos. No WSL, o Linux normalmente não resolve: aí pergunta
// ao Windows (powershell.exe) e guarda o IP em ~/.claude-monitor/board.json, para não repetir a cada
// chamada. Se a placa parar de responder, procura o nome de novo (no máximo a cada RECHECK_S).
import fs from 'node:fs';
import os from 'node:os';
import path from 'node:path';
import dns from 'node:dns';
import { execFile } from 'node:child_process';

export const DEFAULT_BOARD = 'http://claude-monitor.local';
const RECHECK_S = 120;      // entre buscas forçadas (placa desligada não pode deixar os hooks lentos)
const FAIL_RETRY_S = 60;    // nome não achado: espera isto antes de tentar de novo

export const isWsl = () => process.platform === 'linux' &&
  (!!process.env.WSL_DISTRO_NAME || /microsoft/i.test(os.release()));

function withTimeout(p, ms) {
  return Promise.race([p, new Promise((r) => setTimeout(() => r(null), ms).unref())]);
}

export async function systemLookup(host) {
  try {
    const r = await withTimeout(dns.promises.lookup(host, { family: 4 }), 1500);
    return r?.address ?? null;
  } catch { return null; }
}

const PS_PATHS = ['powershell.exe', '/mnt/c/Windows/System32/WindowsPowerShell/v1.0/powershell.exe'];

// Resolve pelo Windows (que entende mDNS desde o Windows 10).
export async function windowsLookup(host) {
  if (!/^[a-z0-9.-]+$/i.test(host)) return null;
  const cmd = `[System.Net.Dns]::GetHostAddresses('${host}') | Where-Object { $_.AddressFamily -eq 'InterNetwork' } | ` +
              'Select-Object -First 1 -ExpandProperty IPAddressToString';
  for (const exe of PS_PATHS) {
    const out = await new Promise((resolve) => {
      execFile(exe, ['-NoProfile', '-NonInteractive', '-Command', cmd], { timeout: 8000, windowsHide: true },
        (err, stdout) => resolve(err ? null : String(stdout).trim()));
    });
    if (out && /^\d+\.\d+\.\d+\.\d+$/.test(out)) return out;
  }
  return null;
}

function readCache(file) {
  try { return JSON.parse(fs.readFileSync(file, 'utf8')); } catch { return {}; }
}
function writeCache(file, obj) {
  try {
    fs.mkdirSync(path.dirname(file), { recursive: true, mode: 0o700 });
    const tmp = `${file}.${process.pid}.tmp`;
    fs.writeFileSync(tmp, JSON.stringify(obj), { mode: 0o600 });
    fs.renameSync(tmp, file);
  } catch {}
}

/**
 * Troca o nome .local pelo IP. Endereços com IP ou nome comum voltam como vieram.
 * Retorna { url, ip, cached } ou null se o nome não foi achado.
 * opts: dir (pasta do cache), now (s), force (ignora o cache), lookup/winLookup (para testes), wsl.
 */
export async function resolveBoard(boardUrl, opts = {}) {
  let u;
  try { u = new URL(boardUrl); } catch { return null; }
  const host = u.hostname.toLowerCase();
  if (!host.endsWith('.local')) return { url: boardUrl.replace(/\/$/, ''), ip: null, cached: false };

  const now = opts.now ?? Math.floor(Date.now() / 1000);
  const file = path.join(opts.dir ?? path.join(os.homedir(), '.claude-monitor'), 'board.json');
  const lookup = opts.lookup ?? systemLookup;
  const winLookup = opts.winLookup ?? windowsLookup;
  const wsl = opts.wsl ?? isWsl();
  const c = readCache(file);
  const same = c.host === host;
  const toUrl = (ip) => { const v = new URL(u); v.hostname = ip; return v.toString().replace(/\/$/, ''); };

  if (same && c.ip && !opts.force) return { url: toUrl(c.ip), ip: c.ip, cached: true };
  if (same && opts.force && c.checked_at != null && now - c.checked_at < RECHECK_S && c.ip) return { url: toUrl(c.ip), ip: c.ip, cached: true };
  if (same && !c.ip && c.failed_at && now - c.failed_at < FAIL_RETRY_S) return null;

  let ip = await lookup(host);
  if (!ip && wsl) ip = await winLookup(host);
  if (!ip) {
    // Mantém o último IP conhecido: a placa pode só estar desligada.
    if (same && c.ip) { writeCache(file, { ...c, checked_at: now }); return { url: toUrl(c.ip), ip: c.ip, cached: true }; }
    writeCache(file, { host, failed_at: now });
    return null;
  }
  writeCache(file, { host, ip, checked_at: now });
  return { url: toUrl(ip), ip, cached: false };
}
