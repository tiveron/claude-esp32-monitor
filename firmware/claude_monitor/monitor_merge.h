#pragma once
// Várias máquinas: cada computador manda o seu POST /usage (com "machine" = nome dele) e a placa guarda
// os dados de cada um numa vaga (MonSlot). mon_merge junta tudo no MonitorData que a tela mostra.
// O GPT (Codex CLI, "provider": "gpt") de um computador ocupa uma vaga própria: aparece como uma máquina
// a mais, com a etiqueta "GPT", e os limites dele ficam separados dos do Claude.
// Sem Arduino nem JSON, para o simulador (tools/sim) usar o mesmo código.
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "monitor_data.h"

#define MON_OFFLINE_S (5 * 60)   // sem notícias há mais que isso: máquina "offline" e as sessões dela saem da tela
#define MON_HIDE_S    (30 * 60)  // offline há mais que isso: o cabeçalho some da aba Execuções
#define MON_COLORS    4          // cores de máquina (paleta MACHINE_COLORS em ui.cpp)
#define MON_DEFAULT_MACHINE "PC" // coletor antigo, que não manda "machine"

typedef struct {
    bool used;
    uint8_t color;
    MonitorData d;      // d.machine = nome; d.fetched_ms = millis() da chegada; d.server_now = hora da chegada
} MonSlot;

static inline uint32_t mon_slot_age_s(const MonSlot *s, uint32_t now_ms) {
    return (uint32_t)(now_ms - s->d.fetched_ms) / 1000;
}

// Vaga da máquina (nome + provedor): a dela, senão uma livre, senão a que está há mais tempo calada. Uma
// vaga nova ganha a primeira cor que nenhuma outra máquina usa. Quem chama preenche d e marca used.
static inline int mon_slot_for(MonSlot *slots, const char *name, uint8_t provider, uint32_t now_ms) {
    int free_i = -1, old_i = 0;
    uint32_t old_age = 0;
    for (int i = 0; i < MON_MAX_MACHINES; i++) {
        if (!slots[i].used) { if (free_i < 0) free_i = i; continue; }
        if (!strcmp(slots[i].d.machine, name) && slots[i].d.provider == provider) return i;
        uint32_t a = mon_slot_age_s(&slots[i], now_ms);
        if (a >= old_age) { old_age = a; old_i = i; }
    }
    int i = free_i >= 0 ? free_i : old_i;
    bool taken[MON_COLORS] = {false};
    for (int k = 0; k < MON_MAX_MACHINES; k++)
        if (k != i && slots[k].used) taken[slots[k].color % MON_COLORS] = true;
    uint8_t c = 0;
    while (c < MON_COLORS - 1 && taken[c]) c++;
    slots[i].used = false;
    slots[i].color = c;
    return i;
}

static inline int mon_rank(const char *st) {
    static const char *order[] = {"waiting", "working", "background", "error", "idle", "ended"};
    for (int i = 0; i < 6; i++) if (!strcmp(st, order[i])) return i;
    return 6;
}

// Dia local (número de dias desde 1970) de quando a vaga recebeu os dados.
static inline int64_t mon_local_day(const MonitorData *d) {
    int64_t t = d->server_now + d->tz_offset_s;
    return t >= 0 ? t / 86400 : -1;
}

// Aba Consumo: o pico do limite de 5 horas é da conta (vale o maior); o custo soma as máquinas.
// Os dias de cada máquina são alinhados pelo dia de hoje da que mandou por último.
static inline void mon_merge_hist(MonHist *h, const MonSlot *slots, int ref) {
    const MonitorData *R = &slots[ref].d;
    int64_t today = mon_local_day(R);
    memset(h, 0, sizeof(*h));
    for (int i = 0; i < 7; i++) h->day[i] = -1;
    for (int i = 0; i < 24; i++) h->hour[i] = -1;
    h->has = true;
    h->wd = R->hist.wd;
    h->hr = R->hist.hr;
    for (int s = 0; s < MON_MAX_MACHINES; s++) {
        if (!slots[s].used || !slots[s].d.hist.has) continue;
        const MonHist *x = &slots[s].d.hist;
        int64_t diff = today - mon_local_day(&slots[s].d);
        if (diff < 0) diff = 0;
        if (diff >= 7) continue;
        for (int i = 0; i < 7; i++) {
            int j = i + (int)diff;
            if (j >= 7) break;
            if (x->day[j] > h->day[i]) h->day[i] = x->day[j];
            h->day_cost[i] += x->day_cost[j];
        }
        if (diff == 0) {
            for (int i = 0; i < 24; i++) if (x->hour[i] > h->hour[i]) h->hour[i] = x->hour[i];
            h->today += x->today;
        }
    }
    h->week = 0;
    for (int i = 0; i < 7; i++) h->week += h->day_cost[i];
}

// Junta as vagas em out. out mantém o que nenhuma vaga sabe (net_info; limites e histórico se ninguém
// mandou), para a tela não perder a última leitura da conta.
static inline void mon_merge(MonitorData *out, const MonSlot *slots, uint32_t now_ms) {
    int fresh = -1, lim = -1, glim = -1, hist = -1;
    uint32_t fresh_age = 0, hist_age = 0;
    for (int i = 0; i < MON_MAX_MACHINES; i++) {
        if (!slots[i].used) continue;
        const MonitorData *d = &slots[i].d;
        uint32_t a = mon_slot_age_s(&slots[i], now_ms);
        if (fresh < 0 || a < fresh_age) { fresh = i; fresh_age = a; }
        if (d->provider == MON_PROV_GPT) {   // limites do GPT: só das vagas do GPT
            if (d->has_obs && (glim < 0 || d->observed_at > slots[glim].d.observed_at)) glim = i;
            out->gpt_seen = true;
            continue;
        }
        if (d->has_obs && (lim < 0 || d->observed_at > slots[lim].d.observed_at)) lim = i;
        if (d->hist.has && (hist < 0 || a < hist_age)) { hist = i; hist_age = a; }
    }
    out->run_count = 0;
    out->runs_total = out->agents_total = out->pending_total = 0;
    out->machines_total = out->machine_count = 0;
    out->pending_name[0] = out->pending_msg[0] = 0;
    out->valid = fresh >= 0;
    if (!out->valid) return;

    const MonitorData *F = &slots[fresh].d;
    out->fetched_ms = now_ms;
    out->server_now = F->server_now + fresh_age;
    out->tz_offset_s = F->tz_offset_s;

    if (lim >= 0) {   // limites são da conta: vale a leitura mais nova, venha de onde vier
        const MonitorData *L = &slots[lim].d;
        out->has_obs = true;
        out->observed_at = L->observed_at;
        out->stale = L->stale;
        out->five = L->five;
        out->week = L->week;
    }
    out->has_last = F->has_last;
    memcpy(out->last_name, F->last_name, sizeof(out->last_name));
    memcpy(out->last_model, F->last_model, sizeof(out->last_model));
    out->last_ctx_pct = F->last_ctx_pct;
    out->last_in_tokens = F->last_in_tokens;
    out->last_out_tokens = F->last_out_tokens;
    out->last_cost = F->last_cost;
    if (glim >= 0) {
        const MonitorData *G = &slots[glim].d;
        out->gpt_has_obs = true;
        out->gpt_observed_at = G->observed_at;
        out->gpt_five = G->five;
        out->gpt_week = G->week;
    }
    if (hist >= 0) mon_merge_hist(&out->hist, slots, hist);

    // Máquinas na ordem das vagas (não pulam de lugar a cada atualização).
    int8_t midx[MON_MAX_MACHINES];
    uint32_t age[MON_MAX_MACHINES];
    for (int i = 0; i < MON_MAX_MACHINES; i++) {
        midx[i] = -1;
        if (!slots[i].used) continue;
        age[i] = mon_slot_age_s(&slots[i], now_ms);
        if (age[i] >= MON_HIDE_S) continue;
        int k = out->machine_count++;
        MonMachine *m = &out->machines[k];
        memcpy(m->name, slots[i].d.machine, sizeof(m->name));
        m->name[sizeof(m->name) - 1] = 0;
        m->color = slots[i].color;
        m->provider = slots[i].d.provider;
        m->online = age[i] < MON_OFFLINE_S;
        m->last_s = out->server_now - age[i];
        m->run_count = 0;
        midx[i] = (int8_t)k;
    }

    // Execuções das máquinas online, na mesma ordem do coletor: aguardando, rodando, 2º plano...
    uint8_t ps[MON_MAX_MACHINES * MON_MAX_RUNS], pr[MON_MAX_MACHINES * MON_MAX_RUNS];
    int n = 0;
    int pend_slot = -1;
    for (int i = 0; i < MON_MAX_MACHINES; i++) {
        if (midx[i] < 0 || !out->machines[midx[i]].online) continue;
        const MonitorData *d = &slots[i].d;
        out->runs_total += d->runs_total;
        out->agents_total += d->agents_total;
        out->pending_total += d->pending_total;
        if (d->run_count > 0) out->machines_total++;
        if (d->pending_total > 0 && (pend_slot < 0 || age[i] < age[pend_slot])) pend_slot = i;
        for (int r = 0; r < d->run_count && r < MON_MAX_RUNS; r++) { ps[n] = (uint8_t)i; pr[n] = (uint8_t)r; n++; }
    }
    for (int a = 1; a < n; a++) {   // ordena por estado e, no empate, pela atividade mais recente
        uint8_t s0 = ps[a], r0 = pr[a];
        const MonRun *x = &slots[s0].d.runs[r0];
        int64_t xi = (int64_t)x->idle_s + age[s0];
        int b = a - 1;
        while (b >= 0) {
            const MonRun *y = &slots[ps[b]].d.runs[pr[b]];
            int64_t yi = (int64_t)y->idle_s + age[ps[b]];
            int c = mon_rank(y->status) - mon_rank(x->status);
            if (c < 0 || (c == 0 && yi <= xi)) break;
            ps[b + 1] = ps[b]; pr[b + 1] = pr[b];
            b--;
        }
        ps[b + 1] = s0; pr[b + 1] = r0;
    }
    for (int a = 0; a < n && out->run_count < MON_MAX_RUNS; a++) {
        MonRun *r = &out->runs[out->run_count++];
        *r = slots[ps[a]].d.runs[pr[a]];
        int32_t add = (int32_t)age[ps[a]];   // os tempos contam a partir de agora, não da chegada
        if (r->elapsed_s >= 0) r->elapsed_s += add;
        if (r->idle_s >= 0) r->idle_s += add;
        if (r->tool_ago_s >= 0) r->tool_ago_s += add;
        if (r->age_s >= 0) r->age_s += add;
        r->machine = midx[ps[a]];
        out->machines[r->machine].run_count++;
    }

    // Nome do GPT na tela: "GPT" com um computador só; "PC casa · GPT" quando há mais de um.
    bool many = false;
    for (int k = 1; k < out->machine_count; k++)
        if (strcmp(out->machines[k].name, out->machines[0].name)) many = true;
    for (int k = 0; k < out->machine_count; k++) {
        MonMachine *m = &out->machines[k];
        if (m->provider != MON_PROV_GPT) continue;
        char base[MON_MACHINE_LEN];
        memcpy(base, m->name, sizeof(base));
        if (many) {
            int n = (int)strlen(base), max = (int)sizeof(m->name) - 8;   // " · GPT" = 7 bytes + fim
            if (n > max) { n = max; while (n > 0 && (base[n] & 0xC0) == 0x80) n--; }   // não corta acento ao meio
            while (n > 0 && base[n - 1] == ' ') n--;
            snprintf(m->name, sizeof(m->name), "%.*s · GPT", n, base);
        }
        else snprintf(m->name, sizeof(m->name), "GPT");
    }

    if (pend_slot >= 0) {
        const MonitorData *d = &slots[pend_slot].d;
        if (out->machine_count > 1)
            snprintf(out->pending_name, sizeof(out->pending_name), "%s · %s", out->machines[midx[pend_slot]].name, d->pending_name);
        else
            snprintf(out->pending_name, sizeof(out->pending_name), "%s", d->pending_name);
        memcpy(out->pending_msg, d->pending_msg, sizeof(out->pending_msg));
    }
}

// Máquinas que mudaram de online para offline (ou sumiram) desde a última junção: bits por vaga.
static inline uint32_t mon_online_mask(const MonSlot *slots, uint32_t now_ms) {
    uint32_t m = 0;
    for (int i = 0; i < MON_MAX_MACHINES; i++) {
        if (!slots[i].used) continue;
        uint32_t a = mon_slot_age_s(&slots[i], now_ms);
        if (a < MON_OFFLINE_S) m |= 1u << (i * 2);
        if (a < MON_HIDE_S) m |= 2u << (i * 2);
    }
    return m;
}
