#!/usr/bin/env node
// statusLine do Claude Code: mostra uma linha no terminal e envia o JSON ao serviço do monitor.
// settings.json: { "statusLine": { "type": "command", "command": "node C:/caminho/collector/statusline.mjs" } }
// Endereço do serviço: 1º argumento, ou CLAUDE_MONITOR_URL, ou http://127.0.0.1:8787. Opcional: MONITOR_TOKEN.

const BASE = (process.argv[2] ?? process.env.CLAUDE_MONITOR_URL ?? 'http://127.0.0.1:8787').replace(/\/$/, '');
const TOKEN = process.env.MONITOR_TOKEN;

let raw = '';
process.stdin.setEncoding('utf8');
process.stdin.on('data', c => { raw += c; });
process.stdin.on('end', async () => {
  let j;
  try { j = JSON.parse(raw); } catch { console.log('Claude'); return; }

  console.log(line(j));

  try {
    await fetch(`${BASE}/ingest/statusline`, {
      method: 'POST',
      headers: { 'Content-Type': 'application/json', ...(TOKEN ? { 'X-Monitor-Token': TOKEN } : {}) },
      body: raw,
      signal: AbortSignal.timeout(800),
    });
  } catch {
    // Serviço fora do ar não pode atrapalhar o Claude Code.
  }
});

function hhmm(epoch) {
  const d = new Date(epoch * 1000);
  return `${String(d.getHours()).padStart(2, '0')}:${String(d.getMinutes()).padStart(2, '0')}`;
}

function line(j) {
  const parts = [j.model?.display_name ?? 'Claude'];
  const ctx = j.context_window?.used_percentage;
  if (typeof ctx === 'number') parts.push(`ctx ${Math.round(ctx)}%`);
  const f = j.rate_limits?.five_hour, w = j.rate_limits?.seven_day;
  if (f) parts.push(`5h ${Math.round(f.used_percentage)}%${f.resets_at ? ` (reset ${hhmm(f.resets_at)})` : ''}`);
  if (w) parts.push(`sem ${Math.round(w.used_percentage)}%`);
  return parts.join(' · ');
}
