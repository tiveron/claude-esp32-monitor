// Estado do monitor: limites da assinatura + sessões do Claude Code.
// Lógica pura (sem rede/disco) para poder testar sem hardware.

export const DEFAULTS = {
  staleAfterS: 15 * 60,      // leitura de limite mais velha que isso = "desatualizada"
  activeForS: 30 * 60,       // sessão sem sinal há mais que isso some da lista
  endedKeepS: 2 * 60,        // sessão encerrada ainda aparece por esse tempo
  maxRuns: 4,                // cards de execução enviados à placa
  label: 'Claude Code',      // nome da sessão sem nome nem pasta (o modo codex usa 'Codex')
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
      prompts: 0, tools: 0, last_tool: null, last_tool_at: null,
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
  // Detalhes da sessão (tela de detalhes na placa). Campos ausentes mantêm o valor anterior.
  const num = (v, old) => (typeof v === 'number' && Number.isFinite(v) ? v : old ?? null);
  const str = (v, old) => (typeof v === 'string' && v ? v : old ?? null);
  if (cw) {
    s.ctx_size = num(cw.context_window_size, s.ctx_size);
    const cu = cw.current_usage;
    if (cu && typeof cu.cache_read_input_tokens === 'number') s.cache_read = cu.cache_read_input_tokens;
  }
  s.model_id = str(j.model?.id, s.model_id);
  s.dur_ms = num(j.cost?.total_duration_ms, s.dur_ms);
  s.api_ms = num(j.cost?.total_api_duration_ms, s.api_ms);
  s.lines_add = num(j.cost?.total_lines_added, s.lines_add);
  s.lines_del = num(j.cost?.total_lines_removed, s.lines_del);
  s.cache_hit = num(j.prompt_cache?.hit_ratio, s.cache_hit);
  s.effort = str(j.effort?.level, s.effort);
  if (typeof j.thinking?.enabled === 'boolean') s.thinking = j.thinking.enabled;
  if (typeof j.fast_mode === 'boolean') s.fast = j.fast_mode;
  const repo = j.workspace?.repo;
  if (repo?.name) s.repo = repo.owner ? `${repo.owner}/${repo.name}` : repo.name;
  s.branch = str(j.worktree?.branch ?? j.worktree?.name ?? j.workspace?.git_worktree, null);
  s.pr = num(j.pr?.number, null);
  s.version = str(j.version, s.version);
  s.agent_name = str(j.agent?.name, s.agent_name);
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

// "claude-opus-5-5" -> "Opus 5.5" (quando só o id do modelo é conhecido).
export function prettyModel(id) {
  const m = /claude-(opus|sonnet|haiku|fable)-(\d+)(?:-(\d+))?/i.exec(id ?? '');
  if (!m) return null;
  return `${m[1][0].toUpperCase()}${m[1].slice(1).toLowerCase()} ${m[2]}${m[3] && m[3].length <= 2 ? '.' + m[3] : ''}`;
}

// Uso de tokens lido do transcript da sessão (relay.mjs, nos hooks). Serve quando a statusLine
// ainda não rodou para a sessão, por exemplo logo depois de atualizar o coletor ou com a sessão parada.
// u = { model_id, in_tok, out_tok, cache_read }
export function ingestTranscript(state, sessionId, u, t = nowS()) {
  const s = state.sessions[sessionId];
  if (!s || !u) return;
  if (typeof u.in_tok === 'number') s.in_tokens = u.in_tok;
  if (typeof u.out_tok === 'number') s.out_tokens = u.out_tok;
  if (typeof u.cache_read === 'number') s.cache_read = u.cache_read;
  if (u.model_id) {
    s.model_id ??= u.model_id;
    s.model ??= prettyModel(u.model_id);
  }
  s.tokens_at = t;
}

// Tarefas em segundo plano informadas pelos hooks Stop/SubagentStop (background_tasks).
const FINISHED = /complet|fail|kill|stop|cancel|done|error/i;
function readBackground(list) {
  if (!Array.isArray(list)) return null; // campo ausente (versão antiga): não sabemos
  return list
    .filter(x => x && !FINISHED.test(String(x.status ?? '')))
    .map(x => ({
      type: String(x.type ?? 'tarefa').slice(0, 20),
      desc: String(x.description || x.command || x.name || x.agent_type || '').slice(0, 60),
    }));
}

const PENDING_NOTIFICATIONS = new Set(['permission_prompt', 'elicitation_dialog', 'agent_needs_input']);

// Entrada vinda de hooks HTTP (code.claude.com/docs/en/hooks).
export function ingestHook(state, j, t = nowS()) {
  const s = session(state, j.session_id, t);
  if (!s) return;
  if (!s.project) s.project = baseName(j.cwd);
  if (typeof j.permission_mode === 'string') s.perm_mode = j.permission_mode;
  const clearPending = () => { s.pending = null; };
  const working = () => { if (s.status !== 'working') s.working_since = t; s.status = 'working'; };

  switch (j.hook_event_name) {
    case 'SessionStart':
      s.status = 'idle'; clearPending(); s.agents = {}; s.bg = [];
      if (j.model) s.model = typeof j.model === 'string' ? (prettyModel(j.model) ?? j.model) : (j.model.display_name ?? s.model);
      break;
    case 'UserPromptSubmit':
      s.prompts = (s.prompts ?? 0) + 1;
      clearPending(); working();
      break;
    case 'PostToolUse':
    case 'PostToolUseFailure':
      s.tools = (s.tools ?? 0) + 1;
      if (j.tool_name) { s.last_tool = j.tool_name; s.last_tool_at = t; }
      clearPending(); working();
      break;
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
      s.bg = readBackground(j.background_tasks) ?? s.bg;
      break;
    case 'Stop':
      s.status = 'idle'; clearPending();
      s.bg = readBackground(j.background_tasks) ?? s.bg;
      // Com a lista disponível e sem subagente nela, nenhum subagente segue rodando (evita contagem presa).
      if (Array.isArray(j.background_tasks) && !s.bg.some(x => x.type === 'subagent')) s.agents = {};
      s.crons = Array.isArray(j.session_crons) ? j.session_crons.length : s.crons;
      break;
    case 'StopFailure':
      s.status = 'error'; clearPending();
      break;
    case 'SessionEnd':
      s.status = 'ended'; clearPending(); s.agents = {}; s.bg = []; s.ended_at = t;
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

// Tipos dos subagentes ativos, ex.: "Explore ×2, Plan".
function agentTypes(agents) {
  const n = {};
  for (const type of Object.values(agents ?? {})) n[type] = (n[type] ?? 0) + 1;
  const txt = Object.entries(n).map(([k, c]) => (c > 1 ? `${k} ×${c}` : k)).join(', ');
  return txt ? txt.slice(0, 60) : null;
}

// Ex.: "2 shells: npm run dev, tail -f app.log".
const BG_NAMES = { shell: ['shell', 'shells'], subagent: ['subagente', 'subagentes'], monitor: ['monitor', 'monitores'] };
function bgText(bg) {
  if (!bg?.length) return null;
  const n = {};
  for (const x of bg) n[x.type] = (n[x.type] ?? 0) + 1;
  const kinds = Object.entries(n).map(([k, c]) => {
    const [one, many] = BG_NAMES[k] ?? [k, k];
    return `${c} ${c > 1 ? many : one}`;
  }).join(', ');
  const descs = bg.map(x => x.desc).filter(Boolean).join(', ');
  return `${kinds}${descs ? ': ' + descs : ''}`.slice(0, 120);
}

// Sessão sem turno ativo, mas com shells, subagentes ou outras tarefas ainda rodando.
const hasBackground = (s) => (s.bg?.length ?? 0) > 0 || Object.keys(s.agents ?? {}).length > 0;
const runStatus = (s) => (s.pending ? 'waiting' : s.status === 'idle' && hasBackground(s) ? 'background' : s.status);

const clip = (v, n) => (typeof v === 'string' ? v.slice(0, n) : v);

// Campos da tela de detalhes. Só vai o que existe, para o JSON da placa continuar pequeno.
function detail(s, t) {
  const d = {
    id: s.id?.slice(0, 8),
    ctx_size: s.ctx_size,
    in_tok: s.in_tokens || null,
    out_tok: s.out_tokens || null,
    cache_read: s.cache_read || null,
    cache_hit: s.cache_hit == null ? null : Math.round(s.cache_hit * 100),
    cost: s.cost_usd ? Math.round(s.cost_usd * 100) / 100 : null,
    dur_s: s.dur_ms == null ? null : Math.round(s.dur_ms / 1000),
    api_s: s.api_ms == null ? null : Math.round(s.api_ms / 1000),
    add: s.lines_add, del: s.lines_del,
    effort: s.effort,
    think: s.thinking, fast: s.fast || null,
    mode: s.perm_mode && s.perm_mode !== 'default' ? s.perm_mode : null,
    repo: clip(s.repo, 40), branch: clip(s.branch, 40), pr: s.pr,
    ver: s.version, agent: clip(s.agent_name, 30),
    types: agentTypes(s.agents),
    tool: clip(s.last_tool, 30), tool_ago_s: s.last_tool_at == null ? null : t - s.last_tool_at,
    prompts: s.prompts || null, tools: s.tools || null,
    age_s: s.started_at == null ? null : t - s.started_at,
    msg: s.pending ? clip(s.pending.message, 120) : null,
    bg_n: s.bg?.length || null,
    bg: bgText(s.bg),
    crons: s.crons || null,
  };
  for (const k of Object.keys(d)) if (d[k] == null) delete d[k];
  return d;
}

const ORDER = { waiting: -1, working: 0, background: 1, error: 2, idle: 3, ended: 4 };

// Resposta compacta de GET /usage, pensada para o ESP32 (ArduinoJson).
export function usageView(state, t = nowS(), opts = {}) {
  const o = { ...DEFAULTS, ...opts };
  prune(state, t, o);
  const L = state.limits;
  const age = L.observed_at == null ? null : t - L.observed_at;

  const sessions = Object.values(state.sessions);
  const runs = sessions
    .map(s => ({
      name: s.name ?? s.project ?? o.label,
      project: s.project,
      status: runStatus(s),
      agents: Object.keys(s.agents).length,
      model: s.model,
      ctx_pct: s.ctx_pct,
      elapsed_s: s.status === 'working' && s.working_since ? t - s.working_since : null,
      idle_s: t - s.last_seen,
      ...detail(s, t),
      _rank: ORDER[runStatus(s)] ?? 9,
      _seen: s.last_seen,
    }))
    .sort((a, b) => a._rank - b._rank || b._seen - a._seen);

  const pending = sessions.filter(s => s.pending)
    .map(s => ({ name: s.name ?? s.project ?? o.label, message: s.pending.message, since: s.pending.since }));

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
      runs: runs.filter(r => r.status === 'working' || r.status === 'waiting' || r.status === 'background').length,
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
