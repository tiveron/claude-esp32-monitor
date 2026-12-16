// Testes da junção de várias máquinas (monitor_merge.h). Roda no build.sh antes do simulador.
#include "monitor_merge.h"
#include <assert.h>
#include <stdio.h>

static MonSlot slots[MON_MAX_MACHINES];
static MonitorData out;

static void post(const char *name, uint32_t at_ms, int64_t now, const char *st, int idle, float cost_today, int peak,
                 uint8_t prov = MON_PROV_CLAUDE) {
    int k = mon_slot_for(slots, name, prov, at_ms);
    MonitorData &d = slots[k].d;
    memset(&d, 0, sizeof d);
    snprintf(d.machine, sizeof d.machine, "%s", name);
    d.provider = prov;
    d.valid = true; d.server_now = now; d.fetched_ms = at_ms; d.tz_offset_s = -3 * 3600;
    d.has_obs = true; d.observed_at = now; d.five.present = true; d.five.pct = peak;
    d.run_count = 1; d.runs_total = 1;
    snprintf(d.runs[0].name, sizeof d.runs[0].name, "%s-run", name);
    snprintf(d.runs[0].status, sizeof d.runs[0].status, "%s", st);
    d.runs[0].idle_s = idle; d.runs[0].elapsed_s = -1; d.runs[0].tool_ago_s = -1; d.runs[0].age_s = -1; d.runs[0].machine = -1;
    d.hist.has = true;
    for (int i = 0; i < 7; i++) { d.hist.day[i] = -1; d.hist.day_cost[i] = 0; }
    for (int i = 0; i < 24; i++) d.hist.hour[i] = -1;
    d.hist.day[6] = (int8_t)peak; d.hist.day_cost[6] = cost_today; d.hist.today = cost_today;
    d.hist.day[5] = 10; d.hist.day_cost[5] = 1;
    if (prov == MON_PROV_GPT) d.hist.has = false;   // o coletor não manda histórico do GPT
    slots[k].used = true;
}

int main() {
    const int64_t T = 1765100000;   // 07/12/2025 06:33 em -03
    post("A", 1000, T, "idle", 30, 2, 40);
    post("B", 2000, T + 1, "waiting", 5, 3, 55);
    mon_merge(&out, slots, 3000);
    assert(out.machine_count == 2 && out.machines_total == 2 && out.run_count == 2);
    assert(!strcmp(out.runs[0].status, "waiting") && out.runs[0].machine == 1);   // aguardando vem antes
    assert(out.runs[1].idle_s == 32);                                              // tempo contado até agora
    assert(slots[0].color != slots[1].color);
    assert(out.five.pct == 55);                                                    // leitura mais nova
    assert(out.hist.today == 5 && out.hist.day[6] == 55 && out.hist.day_cost[5] == 2);

    // A some por 6 min: offline, sessões fora da tela, mas o custo continua somado
    post("B", 2000 + 360000, T + 361, "idle", 0, 3, 55);
    mon_merge(&out, slots, 2000 + 360000);
    assert(out.machine_count == 2 && !out.machines[0].online && out.machines[1].online);
    assert(out.run_count == 1 && out.machines_total == 1 && out.hist.today == 5);

    // 31 min: some da lista
    post("B", 2000 + 1860000, T + 1861, "idle", 0, 3, 55);
    mon_merge(&out, slots, 2000 + 1860000);
    assert(out.machine_count == 1);

    // B no dia seguinte: o dia de A anda uma casa para trás e o "hoje" dele não conta
    post("B", 2000 + 1870000, T + 86400, "idle", 0, 1, 20);
    mon_merge(&out, slots, 2000 + 1870000);
    assert(out.hist.today == 1 && out.hist.day[5] == 40 && out.hist.day_cost[5] == 3 && out.hist.day_cost[4] == 1);

    // Mais máquinas que vagas: a mais antiga cede o lugar
    post("C", 1900000, T + 86400, "idle", 0, 0, 20);
    post("D", 1900000, T + 86400, "idle", 0, 0, 20);
    post("E", 1910000, T + 86400, "idle", 0, 0, 20);
    post("F", 1910000, T + 86400, "idle", 0, 0, 20);
    post("G", 1910000, T + 86400, "idle", 0, 0, 20);
    int seen = 0;
    for (int i = 0; i < MON_MAX_MACHINES; i++) if (!strcmp(slots[i].d.machine, "A")) seen++;
    assert(seen == 0);

    // GPT: mesma máquina, vaga própria; limites separados dos do Claude, mesmo sendo mais novos
    memset(slots, 0, sizeof slots);
    memset(&out, 0, sizeof out);
    post("A", 1000, T, "idle", 30, 2, 40);
    post("A", 2000, T + 60, "working", 0, 0, 70, MON_PROV_GPT);
    mon_merge(&out, slots, 3000);
    assert(out.machine_count == 2 && out.run_count == 2);
    assert(out.five.pct == 40 && out.gpt_seen && out.gpt_has_obs && out.gpt_five.pct == 70);
    assert(!strcmp(out.machines[0].name, "A") && !strcmp(out.machines[1].name, "GPT"));
    assert(out.machines[1].provider == MON_PROV_GPT && out.machines[0].provider == MON_PROV_CLAUDE);
    assert(out.hist.today == 2);                                     // custo só do Claude
    assert(!strcmp(out.runs[0].status, "working") && out.runs[0].machine == 1);
    // Com outro computador, o GPT ganha o nome da máquina
    post("Notebook", 4000, T + 61, "idle", 0, 0, 41);
    mon_merge(&out, slots, 4000);
    assert(!strcmp(out.machines[1].name, "A · GPT") && out.five.pct == 41 && out.gpt_five.pct == 70);
    // Nome longo: corta o nome e mantém " · GPT"
    post("Notebook do escritório", 5000, T + 62, "idle", 0, 0, 20, MON_PROV_GPT);
    mon_merge(&out, slots, 5000);
    const char *nm = out.machines[3].name;
    assert(!strncmp(nm, "Notebook do esc", 15));
    assert(strlen(nm) < MON_MACHINE_LEN && !strcmp(nm + strlen(nm) - 7, " · GPT"));
    // Claude sem GPT: nada de GPT na tela
    memset(slots, 0, sizeof slots);
    memset(&out, 0, sizeof out);
    post("A", 1000, T, "idle", 30, 2, 40);
    mon_merge(&out, slots, 2000);
    assert(!out.gpt_seen);
    printf("merge_test ok\n");
    return 0;
}
