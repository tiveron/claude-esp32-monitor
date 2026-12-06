// Estado do monitor: limites da assinatura + sessões do Claude Code.
// Lógica pura (sem rede/disco) para poder testar sem hardware.

export const DEFAULTS = {
  staleAfterS: 15 * 60,      // leitura de limite mais velha que isso = "desatualizada"
  activeForS: 30 * 60,       // sessão sem sinal há mais que isso some da lista
  endedKeepS: 2 * 60,        // sessão encerrada ainda aparece por esse tempo
  maxRuns: 4,                // cards de execução enviados à placa
};

const nowS = () => Math.floor(Date.now() / 1000);

export function createState(saved) {
  return {
    limits: saved?.limits ?? { observed_at: null, five_hour: null, seven_day: null },
    sessions: saved?.sessions ?? {},
  };
}

function session(state, id, t) {
  if (!id) return null;
  let s = state.sessions[id];
  if (!s) {
    s = state.sessions[id] = {
      id, name: null, project: null, model: null,
      status: 'idle', pending: null, agents: {},
      ctx_pct: null, in_tokens: 0, out_tokens: 0, cost_usd: 0,
      started_at: t, working_since: null, last_seen: t,
    };
  }
  s.last_seen = t;
  return s;
}

function baseName(p) {
  if (!p || typeof p !== 'string') return null;
  const parts = p.replace(/[\\/]+$/, '').split(/[\\/]/);
  return parts[parts.length - 1] || null;
}

function windowOf(w) {
  if (!w || typeof w.used_percentage !== 'number') return null;
  return { pct: w.used_percentage, resets_at: w.resets_at ?? null };
}

// Entrada vinda da statusLine (JSON documentado em code.claude.com/docs/en/statusline).
export function ingestStatusline(state, j, t = nowS()) {
  const rl = j.rate_limits;
  if (rl && (rl.five_hour || rl.seven_day)) {
    // Limites são da conta inteira: a leitura mais recente vale para todas as sessões.
    state.limits = {
      observed_at: t,
      five_hour: windowOf(rl.five_hour) ?? state.limits.five_hour,
      seven_day: windowOf(rl.seven_day) ?? state.limits.seven_day,
    };
  }
  const s = session(state, j.session_id, t);
  if (!s) return;
  s.name = j.session_name ?? s.name;
  s.project = j.workspace?.repo?.name ?? baseName(j.workspace?.project_dir ?? j.cwd) ?? s.project;
  s.model = j.model?.display_name ?? s.model;
  const cw = j.context_window;
  if (cw) {
    if (typeof cw.used_percentage === 'number') s.ctx_pct = cw.used_percentage;
    s.in_tokens = cw.total_input_tokens ?? s.in_tokens;
    s.out_tokens = cw.total_output_tokens ?? s.out_tokens;
  }
  if (typeof j.cost?.total_cost_usd === 'number') s.cost_usd = j.cost.total_cost_usd;
  if (s.status === 'ended') s.status = 'idle'; // sessão retomada
}

// Entrada do usage-poller.mjs: { five_hour: {pct, resets_at}, seven_day: {...} } (resets_at em epoch s).
export function ingestLimits(state, j, t = nowS()) {
  const w = (x) => (x && typeof x.pct === 'number' ? { pct: x.pct, resets_at: x.resets_at ?? null } : null);
  const five = w(j.five_hour), week = w(j.seven_day);
  if (!five && !week) return;
  state.limits = {
    observed_at: t,
    five_hour: five ?? state.limits.five_hour,
    seven_day: week ?? state.limits.seven_day,
  };
}

const PENDING_NOTIFICATIONS = new Set(['permission_prompt', 'elicitation_dialog', 'agent_needs_input']);

// Entrada vinda de hooks HTTP (code.claude.com/docs/en/hooks).
export function ingestHook(state, j, t = nowS()) {
  const s = session(state, j.session_id, t);
  if (!s) return;
  if (!s.project) s.project = baseName(j.cwd);
  const clearPending = () => { s.pending = null; };
  const working = () => { if (s.status !== 'working') s.working_since = t; s.status = 'working'; };

  switch (j.hook_event_name) {
    case 'SessionStart':
      s.status = 'idle'; clearPending(); s.agents = {};
      if (j.model) s.model = typeof j.model === 'string' ? j.model : (j.model.display_name ?? s.model);
      break;
    case 'UserPromptSubmit':
      clearPending(); working();
      break;
    case 'PostToolUse':
    case 'PostToolUseFailure':
    case 'PermissionDenied':
      clearPending(); working();
      break;
    case 'PermissionRequest':
      s.pending = { message: j.tool_name ? `Permitir ${j.tool_name}?` : 'Aprovação pendente', since: t };
      break;
    case 'Notification': {
      const type = j.notification_type ?? j.matcher;
      if (PENDING_NOTIFICATIONS.has(type)) {
        s.pending = { message: j.message ?? 'Aguardando você', since: t };
      } else if (type === 'idle_prompt') {
        s.status = 'idle';
      }
      break;
    }
    case 'SubagentStart':
      if (j.agent_id) s.agents[j.agent_id] = j.agent_type ?? 'agent';
      working();
      break;
    case 'SubagentStop':
      if (j.agent_id) delete s.agents[j.agent_id];
      break;
    case 'Stop':
      s.status = 'idle'; clearPending();
      break;
    case 'StopFailure':
      s.status = 'error'; clearPending();
      break;
    case 'SessionEnd':
      s.status = 'ended'; clearPending(); s.agents = {}; s.ended_at = t;
      break;
  }
}

function prune(state, t, o) {
  for (const [id, s] of Object.entries(state.sessions)) {
    const gone = s.status === 'ended' ? t - (s.ended_at ?? s.last_seen) > o.endedKeepS
                                      : t - s.last_seen > o.activeForS;
    if (gone) delete state.sessions[id];
  }
}

function view(w, t) {
  if (!w) return null;
  const expired = w.resets_at != null && w.resets_at <= t;
  // Quando a janela reinicia, o uso real recomeça do zero; a próxima leitura confirma.
  return {
    pct: expired ? 0 : Math.round(w.pct * 10) / 10,
    resets_at: expired ? null : w.resets_at,
    resets_in_s: expired || w.resets_at == null ? null : w.resets_at - t,
    expired,
  };
}

const ORDER = { working: 0, error: 1, idle: 2, ended: 3 };

// Resposta compacta de GET /usage, pensada para o ESP32 (ArduinoJson).
export function usageView(state, t = nowS(), opts = {}) {
  const o = { ...DEFAULTS, ...opts };
  prune(state, t, o);
  const L = state.limits;
  const age = L.observed_at == null ? null : t - L.observed_at;

  const sessions = Object.values(state.sessions);
  const runs = sessions
    .map(s => ({
      name: s.name ?? s.project ?? 'Claude Code',
      project: s.project,
      status: s.pending ? 'waiting' : s.status,
      agents: Object.keys(s.agents).length,
      model: s.model,
      ctx_pct: s.ctx_pct,
      elapsed_s: s.status === 'working' && s.working_since ? t - s.working_since : null,
      idle_s: t - s.last_seen,
      _rank: s.pending ? -1 : (ORDER[s.status] ?? 9),
      _seen: s.last_seen,
    }))
    .sort((a, b) => a._rank - b._rank || b._seen - a._seen);

  const pending = sessions.filter(s => s.pending)
    .map(s => ({ name: s.name ?? s.project ?? 'Claude Code', message: s.pending.message, since: s.pending.since }));

  const latest = sessions.slice().sort((a, b) => b.last_seen - a.last_seen)[0];

  return {
    now: t,
    tz_offset_s: -new Date(t * 1000).getTimezoneOffset() * 60, // fuso do PC, para a placa mostrar horas locais
    limits: {
      observed_at: L.observed_at,
      age_s: age,
      stale: age == null || age > o.staleAfterS,
      five_hour: view(L.five_hour, t),
      seven_day: view(L.seven_day, t),
    },
    totals: {
      runs: runs.filter(r => r.status === 'working' || r.status === 'waiting').length,
      agents: runs.reduce((n, r) => n + r.agents, 0),
      pending: pending.length,
    },
    runs: runs.slice(0, o.maxRuns).map(({ _rank, _seen, ...r }) => r),
    pending,
    last: latest ? {
      name: latest.name, model: latest.model, ctx_pct: latest.ctx_pct,
      in_tokens: latest.in_tokens, out_tokens: latest.out_tokens, cost_usd: latest.cost_usd,
    } : null,
  };
}
