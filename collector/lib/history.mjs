// Histórico de consumo para a aba "Consumo" da placa.
// Guarda, por hora local, o pico do limite de 5 horas e o custo gasto (US$) nas sessões do Claude Code.
// Lógica pura (sem disco): o relay.mjs grava o resultado em ~/.claude-monitor/history.json.
//
// Formato salvo: { v: 1, h: { "<hora local>": [pico5h | null, custoUsd] }, c: { "<session_id>": [custoTotal, epoch] } }
// "hora local" = floor((epoch + fuso) / 3600). Dia local = floor(hora / 24), hora do dia = hora % 24.

export const HISTORY_KEEP_DAYS = 8;
const FRESH_S = 15 * 60;   // leitura de limite mais velha que isso não entra no histórico

const r1 = (v) => Math.round(v * 10) / 10;
const r2 = (v) => Math.round(v * 100) / 100;

export function createHistory(saved) {
  return {
    v: 1,
    h: saved && typeof saved.h === 'object' && saved.h ? saved.h : {},
    c: saved && typeof saved.c === 'object' && saved.c ? saved.c : {},
  };
}

export const localHour = (t, off = 0) => Math.floor((t + off) / 3600);

function bucket(hist, lh) {
  return (hist.h[lh] ??= [null, 0]);
}

// Registra o momento atual a partir do estado do monitor (state.mjs).
// Devolve true se algo mudou (para o relay só gravar quando precisa).
export function recordHistory(hist, state, t, off = 0) {
  let changed = false;
  const lh = localHour(t, off);

  // Pico do limite de 5 horas nesta hora, só com leitura recente e janela ainda valendo.
  const L = state.limits;
  const f = L?.five_hour;
  if (f && typeof f.pct === 'number' && L.observed_at != null && t - L.observed_at <= FRESH_S
      && (f.resets_at == null || f.resets_at > t)) {
    const b = bucket(hist, lh);
    const p = r1(f.pct);
    if (b[0] == null || p > b[0]) { b[0] = p; changed = true; }
  }

  // Custo: o Claude Code informa o total acumulado da sessão; aqui entra só o que aumentou.
  for (const [id, s] of Object.entries(state.sessions ?? {})) {
    const cost = s.cost_usd;
    if (typeof cost !== 'number' || !Number.isFinite(cost) || cost <= 0) continue;
    const prev = hist.c[id]?.[0];
    let delta;
    if (prev == null) delta = cost;             // sessão nova para o histórico
    else if (cost < prev) delta = cost;         // contador recomeçou (sessão retomada)
    else delta = cost - prev;
    hist.c[id] = [cost, t];
    if (delta > 0.00001) {
      const b = bucket(hist, lh);
      b[1] = Math.round((b[1] + delta) * 10000) / 10000;
      changed = true;
    }
  }
  if (pruneHistory(hist, t, off)) changed = true;
  return changed;
}

// Apaga o que tem mais de HISTORY_KEEP_DAYS dias.
export function pruneHistory(hist, t, off = 0) {
  const minLh = localHour(t, off) - HISTORY_KEEP_DAYS * 24;
  const minT = t - HISTORY_KEEP_DAYS * 86400;
  let changed = false;
  for (const k of Object.keys(hist.h)) if (Number(k) < minLh) { delete hist.h[k]; changed = true; }
  for (const [id, v] of Object.entries(hist.c)) if (!Array.isArray(v) || v[1] < minT) { delete hist.c[id]; changed = true; }
  return changed;
}

// Resumo compacto para a placa (vai em "hist" no JSON de /usage). -1 = sem dado.
//   d:  pico diário do limite de 5 horas (%), 7 valores, do mais antigo ao de hoje
//   dc: custo por dia (US$), 7 valores na mesma ordem
//   h:  pico do limite de 5 horas por hora de hoje (%), 24 valores (0h..23h)
//   today, week: custo de hoje e dos últimos 7 dias (US$)
//   wd: dia da semana de hoje (0 = domingo), para os rótulos
//   hr: hora local agora (0..23)
export function historyView(hist, t, off = 0) {
  const lhNow = localHour(t, off);
  const today = Math.floor(lhNow / 24);
  const d = Array(7).fill(-1), dc = Array(7).fill(0), h = Array(24).fill(-1);
  let any = false;
  for (const [k, [p, c]] of Object.entries(hist.h)) {
    const lh = Number(k);
    const i = Math.floor(lh / 24) - today + 6;
    if (i < 0 || i > 6) continue;
    any = true;
    if (p != null && p > d[i]) d[i] = p;
    dc[i] += c || 0;
    if (i === 6 && p != null) {
      const hr = ((lh % 24) + 24) % 24;
      if (p > h[hr]) h[hr] = p;
    }
  }
  const week = dc.reduce((a, b) => a + b, 0);
  return {
    has: any,
    d: d.map(v => (v < 0 ? -1 : Math.round(v))),
    dc: dc.map(r2),
    h: h.map(v => (v < 0 ? -1 : Math.round(v))),
    today: r2(dc[6]),
    week: r2(week),
    wd: new Date(today * 86400 * 1000).getUTCDay(),
    hr: ((lhNow % 24) + 24) % 24,
  };
}
