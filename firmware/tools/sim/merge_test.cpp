// Testes da junção de várias máquinas (monitor_merge.h). Roda no build.sh antes do simulador.
#include "monitor_merge.h"
#include <assert.h>
#include <stdio.h>

static MonSlot slots[MON_MAX_MACHINES];
static MonitorData out;

static void post(const char *name, uint32_t at_ms, int64_t now, const char *st, int idle, float cost_today, int peak) {
    int k = mon_slot_for(slots, name, at_ms);
    MonitorData &d = slots[k].d;
    memset(&d, 0, sizeof d);
    snprintf(d.machine, sizeof d.machine, "%s", name);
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
    int seen = 0;
    for (int i = 0; i < MON_MAX_MACHINES; i++) if (!strcmp(slots[i].d.machine, "A")) seen++;
    assert(seen == 0);
    printf("merge_test ok\n");
    return 0;
}
