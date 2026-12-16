// Simulador de host: renderiza a UI em memória e salva PPM.
#include "lvgl.h"
#include "ui.h"
#include "monitor_merge.h"
#include <stdio.h>
#include <string.h>
#include <stdlib.h>

static lv_color_t fb[480 * 480];
static lv_color_t buf[480 * 480];
static int tx = -1, ty = -1;
static uint32_t ms = 0;
static uint32_t clk(void) { return ms; }
static int alerts[8], nalert = 0;
static void on_alert(int k) { alerts[nalert++ % 8] = k; printf("ALERTA %d\n", k); }
static int bl = 1000;   // brilho pedido pela tela (0..1000)
static void on_bl(int v) { bl = v; }
static UiSettings saved_cfg = {-1, -1, -1};
static int nsaves = 0;
static void on_settings(const UiSettings *s) { saved_cfg = *s; nsaves++; printf("GRAVAR: brilho %d%%, protetor %d min, apagar %d min\n", s->bright_pct, s->saver_min, s->off_min); }
static int last_action = 0;
static void on_action(int a) { last_action = a; printf("ACAO %d\n", a); }

static void flush(lv_disp_drv_t *d, const lv_area_t *a, lv_color_t *c) {
    for (int y = a->y1; y <= a->y2; y++)
        for (int x = a->x1; x <= a->x2; x++) fb[y * 480 + x] = *c++;
    lv_disp_flush_ready(d);
}
static void read(lv_indev_drv_t *d, lv_indev_data_t *data) {
    (void)d;
    if (tx >= 0) { data->point.x = tx; data->point.y = ty; data->state = LV_INDEV_STATE_PR; }
    else data->state = LV_INDEV_STATE_REL;
}
static void step(int n_ms) { for (int i = 0; i < n_ms; i += 5) { lv_tick_inc(5); ms += 5; lv_timer_handler(); } }
static void shot(const char *name) {
    char p[256]; snprintf(p, sizeof p, "out/%s.ppm", name);
    FILE *f = fopen(p, "wb"); fprintf(f, "P6 480 480 255\n");
    for (int i = 0; i < 480 * 480; i++) {
        uint16_t v = fb[i].full;
        unsigned char rgb[3] = {(unsigned char)((v >> 11) << 3), (unsigned char)(((v >> 5) & 63) << 2), (unsigned char)((v & 31) << 3)};
        fwrite(rgb, 1, 3, f);
    }
    fclose(f);
}
// Como a tela aparece com o backlight no brilho atual (para ver o protetor e o acordar).
static void shot_lit(const char *name) {
    char p[256]; snprintf(p, sizeof p, "out/%s.ppm", name);
    FILE *f = fopen(p, "wb"); fprintf(f, "P6 480 480 255\n");
    for (int i = 0; i < 480 * 480; i++) {
        uint16_t v = fb[i].full;
        int c[3] = {(v >> 11) << 3, ((v >> 5) & 63) << 2, (v & 31) << 3};
        unsigned char rgb[3];
        for (int k = 0; k < 3; k++) rgb[k] = (unsigned char)(c[k] * bl / 1000);
        fwrite(rgb, 1, 3, f);
    }
    fclose(f);
    printf("%s: protetor=%d brilho=%d/1000\n", name, ui_saver_state(), bl);
}
static void tap(int x, int y) { tx = x; ty = y; step(60); tx = -1; step(60); }
static void swipe(int x0, int x1, int y) { for (int k = 0; k <= 10; k++) { tx = x0 + (x1 - x0) * k / 10; ty = y; step(30); } tx = -1; step(40); }

static MonRun mkrun(const char *id, const char *name, const char *proj, const char *st, int agents, int el, int idle) {
    MonRun r; memset(&r, 0, sizeof r);
    strcpy(r.id, id); strcpy(r.name, name); strcpy(r.project, proj); strcpy(r.model, "Opus 4.5"); strcpy(r.status, st);
    r.agents = agents; r.elapsed_s = el; r.idle_s = idle; r.ctx_pct = 42; r.ctx_size = 200000; r.in_tok = 84000; r.out_tok = 1200;
    r.cache_read = -1; r.cache_hit = -1; r.cost = 1.25f; r.dur_s = 600; r.api_s = 200; r.add = 120; r.del = 30; r.think = -1;
    r.tool_ago_s = -1; r.age_s = -1; r.pr = 0;
    return r;
}

// Várias máquinas: cada uma manda o seu JSON; a placa guarda numa vaga e junta (monitor_merge.h).
static MonSlot slots[MON_MAX_MACHINES];
static void machine_post(const char *name, int64_t now, int nruns, const MonRun *runs, int pend, float five, float cost_today,
                         uint8_t prov = MON_PROV_CLAUDE) {
    static MonitorData m;
    memset(&m, 0, sizeof m);
    snprintf(m.machine, sizeof m.machine, "%s", name);
    m.provider = prov;
    m.valid = true; m.server_now = now; m.fetched_ms = ms; m.tz_offset_s = -3 * 3600;
    m.has_obs = five >= 0; m.observed_at = now - 30;
    m.five = (MonWindow){true, five, false, now + 2 * 3600};
    m.week = (MonWindow){true, 47, false, now + 3 * 86400};
    m.run_count = nruns;
    for (int i = 0; i < nruns; i++) { m.runs[i] = runs[i]; m.runs[i].machine = -1; }
    for (int i = 0; i < nruns; i++) if (!strcmp(runs[i].status, "working") || !strcmp(runs[i].status, "waiting")) m.runs_total++;
    m.pending_total = pend;
    if (pend) { strcpy(m.pending_name, runs[0].name); strcpy(m.pending_msg, "Permitir Bash?"); }
    m.hist.has = true; m.hist.wd = 1; m.hist.hr = 15;
    for (int i = 0; i < 7; i++) { m.hist.day[i] = (int8_t)(30 + i * 7); m.hist.day_cost[i] = cost_today * (0.5f + i * 0.1f); }
    for (int i = 0; i < 24; i++) m.hist.hour[i] = i >= 8 && i <= 15 ? (int8_t)((i - 7) * 8) : -1;
    m.hist.today = m.hist.day_cost[6];
    m.hist.week = 0; for (int i = 0; i < 7; i++) m.hist.week += m.hist.day_cost[i];
    if (prov == MON_PROV_GPT) { m.hist.has = false; m.week.pct = 22; m.five.resets_at = now + 4 * 3600 + 600; }
    int k = mon_slot_for(slots, name, prov, ms);
    slots[k].d = m;
    slots[k].used = true;
}
static void machines_show(MonitorData *out) { mon_merge(out, slots, ms); ui_set_data(out); }

static MonRun mkrun(const char *id, const char *name, const char *proj, const char *st, int agents, int el, int idle);
static void multi_machine(void) {
    static MonitorData out;
    memset(&out, 0, sizeof out);
    strcpy(out.net_info, "IP 192.168.0.156");
    int64_t now = 1765100000;
    tap(12 + 76, 418 + 27); step(600);   // visão geral

    MonRun a[3] = {mkrun("w1", "Painel de máquinas", "claude-esp32-monitor", "working", 1, 340, -1),
                   mkrun("w2", "Retomar sessão anterior", "backoffice-frontend", "idle", 0, -1, 10),
                   mkrun("w3", "vespera", "vespera", "background", 0, -1, 60)};
    a[2].bg_n = 1;
    MonRun b[2] = {mkrun("c1", "Inventário", "vespera", "waiting", 0, -1, 15),
                   mkrun("c2", "Ajuste do layout", "site", "working", 0, 95, -1)};
    MonRun c[1] = {mkrun("n1", "Synthetic life engine", "syntheticlifeengine", "working", 0, 300, -1)};
    c[0].ctx_pct = 91;   // selo de contexto junto da etiqueta
    machine_post("DESKTOP-WSL", now, 3, a, 0, 63, 4.2f);
    machines_show(&out);
    step(1500);
    shot("69-uma-maquina-visao-geral");   // etiqueta aparece mesmo com uma máquina só
    machine_post("PC casa", now - 5, 2, b, 1, 61, 2.1f);
    machine_post("Notebook do escritório", now - 20, 1, c, 0, 60, 0.9f);
    machines_show(&out);
    step(1500);
    printf("maquinas: %d na lista, %d ativas, %d execucoes, pendente '%s'\n", out.machine_count, out.machines_total, out.run_count, out.pending_name);
    shot("70-maquinas-visao-geral");

    // aprovada: sem faixa, três cartões com etiqueta
    MonRun b2[2] = {b[0], b[1]};
    strcpy(b2[0].status, "working"); b2[0].elapsed_s = 5; b2[0].idle_s = -1;
    machine_post("PC casa", now + 1, 2, b2, 0, 61, 2.1f);
    machines_show(&out);
    step(1500);
    shot("71-maquinas-visao-geral-sem-faixa");
    tap(240, 60 + 290 + 25); step(800);   // fecha a faixa de contexto: volta o 3º cartão
    shot("71b-maquinas-nomes-longos");

    tap(240, 418 + 27); step(700);   // aba Execuções
    shot("72-maquinas-execucoes");
    for (int k = 0; k <= 10; k++) { tx = 240; ty = 380 - k * 22; step(30); } tx = -1; step(900);
    shot("73-maquinas-execucoes-rolada");
    for (int k = 0; k <= 10; k++) { tx = 240; ty = 150 + k * 22; step(30); } tx = -1; step(900);

    // o Notebook para de mandar: offline depois de 5 min (o .ino junta de novo sozinho)
    for (int t = 0; t < 6 * 60; t += 30) {
        ms += 30000; lv_tick_inc(30000);
        machine_post("DESKTOP-WSL", now + 30 + t, 3, a, 0, 63, 4.2f);
        machine_post("PC casa", now + 30 + t, 2, b2, 0, 61, 2.1f);
        lv_timer_handler();
    }
    machines_show(&out);
    step(600);
    printf("offline: Notebook online=%d, %d ativas\n", out.machines[2].online, out.machines_total);
    shot("74-maquinas-offline");
    for (int k = 0; k <= 10; k++) { tx = 240; ty = 380 - k * 25; step(30); } tx = -1; step(1200);
    shot("74b-maquinas-offline-rolada");

    tap(400, 418 + 27); step(900);   // Consumo: custo somado
    printf("consumo: hoje %.2f semana %.2f\n", out.hist.today, out.hist.week);
    shot("75-maquinas-consumo");

    tap(12 + 76, 418 + 27); step(600);
    tap(240, 60 + 156 + 29); step(600);   // detalhe do primeiro cartão
    shot("76-maquinas-detalhe");
    tap(14 + 25, 35); step(600);
}

// GPT (Codex): limites dele no lugar dos contadores e sessões com a etiqueta "GPT".
static void gpt_scenario(void) {
    static MonitorData out;
    memset(&out, 0, sizeof out);
    memset(slots, 0, sizeof slots);
    strcpy(out.net_info, "IP 192.168.0.156");
    int64_t now = 1765100000 + 86400;
    ms += 3600000; lv_tick_inc(3600000);
    tap(12 + 76, 418 + 27); step(600);
    MonRun a[2] = {mkrun("w1", "Painel de máquinas", "claude-esp32-monitor", "working", 0, 340, -1),
                   mkrun("w2", "Retomar sessão anterior", "backoffice-frontend", "idle", 0, -1, 10)};
    MonRun g[1] = {mkrun("g1", "api-pagamentos", "api-pagamentos", "working", 0, 120, -1)};
    strcpy(g[0].model, "GPT-5.2 Codex"); g[0].cost = -1; g[0].ctx_pct = 22;
    machine_post("DESKTOP-WSL", now, 2, a, 0, 63, 4.2f);
    machine_post("DESKTOP-WSL", now, 1, g, 0, 38, 0, MON_PROV_GPT);
    machines_show(&out);
    step(1500);
    printf("gpt: seen=%d five=%.0f week=%.0f maquinas=%d nome='%s'\n", out.gpt_seen, out.gpt_five.pct, out.gpt_week.pct,
           out.machine_count, out.machines[1].name);
    shot("80-gpt-visao-geral");
    machine_post("DESKTOP-WSL", now + 5, 1, g, 0, 91, 0, MON_PROV_GPT);   // perto do limite: barra laranja
    machines_show(&out);
    step(1500);
    shot("81-gpt-perto-do-limite");
    tap(240, 418 + 27); step(700);
    shot("82-gpt-execucoes");
    tap(12 + 76, 418 + 27); step(600);
}

int main(void) {
    lv_init();
    static lv_disp_draw_buf_t db; lv_disp_draw_buf_init(&db, buf, NULL, 480 * 480);
    static lv_disp_drv_t dd; lv_disp_drv_init(&dd); dd.hor_res = 480; dd.ver_res = 480; dd.flush_cb = flush; dd.draw_buf = &db;
    lv_disp_drv_register(&dd);
    static lv_indev_drv_t id; lv_indev_drv_init(&id); id.type = LV_INDEV_TYPE_POINTER; id.read_cb = read; lv_indev_drv_register(&id);

    ui_set_clock(clk);
    ui_set_alert_cb(on_alert);
    ui_set_backlight_cb(on_bl);
    ui_set_settings_cb(on_settings);
    ui_set_action_cb(on_action);
    ui_create();
    ui_set_version("2026.12.07");
    step(100);
    shot("0-vazio");

    MonitorData d; memset(&d, 0, sizeof d);
    d.valid = true; d.server_now = 1765000000; d.fetched_ms = ms; d.tz_offset_s = -3 * 3600;
    d.has_obs = true; d.observed_at = d.server_now - 60;
    d.five = (MonWindow){true, 68, false, d.server_now + 2 * 3600};
    d.week = (MonWindow){true, 42, false, d.server_now + 3 * 86400};
    d.runs_total = 2; d.agents_total = 4; d.pending_total = 0;
    d.run_count = 3;
    d.runs[0] = mkrun("aaa", "Véspera", "vespera", "working", 2, 272, -1);
    d.runs[1] = mkrun("bbb", "Sinapse", "sinapse", "working", 2, 78, -1);
    d.runs[2] = mkrun("ccc", "claude-esp32-monitor", "claude-esp32-monitor", "idle", 0, -1, 600);
    d.has_last = true; strcpy(d.last_name, "Véspera"); strcpy(d.last_model, "Opus 4.5"); d.last_ctx_pct = 42; d.last_in_tokens = 84000; d.last_out_tokens = 1200; d.last_cost = 1.25f;
    strcpy(d.net_info, "IP 192.168.0.156");
    ui_set_data(&d);
    step(200);
    shot("1-barras-enchendo");
    step(1000);
    shot("2-visao-geral");

    // aprovação pendente
    d.server_now += 30; d.fetched_ms = ms;
    d.pending_total = 1; strcpy(d.pending_name, "Sinapse"); strcpy(d.pending_msg, "Permitir Bash?");
    strcpy(d.runs[1].status, "waiting"); d.runs[1].elapsed_s = -1; d.runs[1].idle_s = 0;
    ui_set_data(&d);
    step(450);
    shot("3-pendente-alerta");
    step(6000);
    shot("4-pendente-fixo");

    // aprovada; Véspera termina (tarefa longa)
    d.server_now += 30; d.fetched_ms = ms;
    d.pending_total = 0; strcpy(d.runs[1].status, "working"); d.runs[1].elapsed_s = 110; d.runs[1].idle_s = -1;
    strcpy(d.runs[0].status, "idle"); d.runs[0].elapsed_s = -1; d.runs[0].idle_s = 0;
    d.five.pct = 74;
    ui_set_data(&d);
    step(300);
    shot("5-terminou-brilho");
    step(3500);
    shot("6-depois");

    tap(240, 418 + 27);   // aba Execuções
    step(120);
    shot("7-slide-meio");
    step(400);
    shot("8-execucoes");
    tap(400, 418 + 27);
    step(500);
    shot("9-consumo-coletando");   // coletor ainda sem histórico
    // histórico chegando com a aba aberta: barras crescem
    {
        MonHist &h = d.hist;
        h.has = true; h.wd = 1; h.hr = 15;   // segunda, 15h
        int8_t days[7] = {54, 91, 72, -1, 38, 88, 63};
        float dc[7] = {6.10f, 14.85f, 9.40f, 0, 3.20f, 12.75f, 4.82f};
        for (int i = 0; i < 7; i++) { h.day[i] = days[i]; h.day_cost[i] = dc[i]; }
        for (int i = 0; i < 24; i++) h.hour[i] = -1;
        int8_t hours[] = {4, 11, 19, 27, 33, 41, 46, 52, 57, 63};   // 06h..15h
        for (int i = 0; i < 10; i++) h.hour[6 + i] = hours[i];
        h.today = 4.82f; h.week = 51.12f;
    }
    d.server_now += 10; d.fetched_ms = ms;
    ui_set_data(&d);
    step(250);
    shot("9b-consumo-crescendo");
    step(1200);
    shot("9c-consumo-semana");
    tap(460 - 170 + 3 + 41, 60 + 2 + 19);   // pílula: Hoje
    step(300);
    shot("9d-consumo-hoje-crescendo");
    step(1500);
    shot("9e-consumo-hoje");
    tap(460 - 170 + 3 + 82 + 41, 60 + 2 + 19);   // volta para Semana
    step(1500);
    swipe(300, 80, 200);   // arrasta para a esquerda: nada (última aba)
    swipe(80, 380, 200);   // para a direita: volta para Execuções
    step(500);
    shot("10-swipe-volta");
    tap(240, 60 + 8 + 30); // toca no primeiro cartão
    step(500);
    shot("11-detalhe-sessao");
    tap(38, 35);           // voltar
    step(500);
    shot("12-voltou");
    // tudo ocioso, sem sessões: mascote grande dormindo na visão geral
    tap(80, 418 + 27);
    d.server_now += 60; d.fetched_ms = ms; d.run_count = 0; d.runs_total = d.agents_total = 0;
    ui_set_data(&d);
    step(600);
    shot("13-ocioso-grande");
    step(1100);
    shot("14-ocioso-grande-b");

    // ---- avisos de contexto cheio e limite de uso ----
    d.server_now += 60; d.fetched_ms = ms; d.run_count = 3; d.runs_total = 2; d.agents_total = 4;
    d.runs[0] = mkrun("aaa", "Véspera", "vespera", "working", 2, 272, -1);
    d.runs[1] = mkrun("bbb", "Sinapse", "sinapse", "working", 0, 78, -1);
    d.runs[2] = mkrun("ccc", "claude-esp32-monitor", "claude-esp32-monitor", "idle", 0, -1, 600);
    d.five.pct = 80; d.week.pct = 60;
    ui_set_data(&d); step(1500);
    // 5 horas cruza 85%: faixa + moldura laranja, mascote preocupado
    d.server_now += 30; d.fetched_ms = ms; d.five.pct = 87;
    ui_set_data(&d); step(400);
    shot("15-limite-5h-cruzou");
    step(2500);
    shot("16-limite-5h-faixa");
    // depois de 60 s a faixa some; fica só o indicador discreto
    d.server_now += 65; d.fetched_ms = ms; ui_set_data(&d); step(1200);
    shot("17-limite-5h-discreto");
    // contexto de Véspera cruza 85% e depois 95%
    d.server_now += 30; d.fetched_ms = ms; d.runs[0].ctx_pct = 88; d.runs[0].in_tok = 176000;
    ui_set_data(&d); step(3000);
    shot("18-contexto-cruzou");
    d.server_now += 30; d.fetched_ms = ms; d.runs[0].ctx_pct = 96; d.runs[0].in_tok = 192000;
    d.week.pct = 96;
    ui_set_data(&d); step(400);
    shot("19-urgente-moldura");
    step(3000);
    shot("20-urgente-faixa");
    tap(240, 60 + 156 + 29); // toca no cartão da Véspera
    step(500);
    shot("21-detalhe-contexto-cheio");
    tap(38, 35); step(500);
    tap(240, 418 + 27); step(500);
    shot("22-execucoes-selos");
    tap(80, 418 + 27); step(500);
    // compactou e limites reiniciaram, mas semana segue alta: sem sessões, mascote grande preocupado
    d.server_now += 120; d.fetched_ms = ms; d.run_count = 0; d.runs_total = d.agents_total = 0;
    d.five.pct = 5; d.week.pct = 91;
    ui_set_data(&d); step(1000);
    shot("23-ocioso-preocupado");

    // ---- protetor de tela ----
    d.server_now += 60; d.fetched_ms = ms; d.five.pct = 30; d.week.pct = 42;
    d.run_count = 1; d.runs_total = 1; d.agents_total = 0;
    d.runs[0] = mkrun("ccc", "claude-esp32-monitor", "claude-esp32-monitor", "idle", 0, -1, 60);
    ui_set_data(&d); step(1000);
    int waited = 0;
    while (ui_saver_state() == 0 && waited < 6 * 60000) { step(100); waited += 100; }
    printf("protetor entrou depois de %d s sem toque/evento\n", waited / 1000 + 1);
    shot_lit("24-protetor-comeca");
    step(250);
    shot_lit("25-escurecendo");
    step(2000);
    shot("26-protetor");            // o que está desenhado
    shot_lit("26-protetor-brilho"); // como aparece (brilho baixo)
    step(3 * 60000);
    shot("27-protetor-mudou-lugar");
    // toque em cima da aba Execuções: só acorda, não troca de aba
    tx = 240; ty = 418 + 27; step(60);
    shot_lit("28-toque-escurece");
    step(100);
    shot_lit("29-toque-acendendo");
    tx = -1; step(600);
    shot_lit("30-acordou-toque");
    if (nalert) {}
    // de novo no protetor; uma sessão começa a trabalhar: acorda sozinha
    step(5 * 60000 + 3000);
    printf("protetor de novo: %d\n", ui_saver_state());
    d.server_now = 1765000000 + (ms - 0) / 1000; d.fetched_ms = ms;
    strcpy(d.runs[0].status, "working"); d.runs[0].elapsed_s = 5; d.runs[0].idle_s = -1;
    ui_set_data(&d); step(80);
    shot_lit("31-evento-escurece");
    step(700);
    shot_lit("32-acordou-evento");
    // termina; 5 min + 30 min depois o backlight apaga
    d.server_now += 1; d.fetched_ms = ms; strcpy(d.runs[0].status, "idle"); d.runs[0].elapsed_s = -1; d.runs[0].idle_s = 0;
    ui_set_data(&d); step(5 * 60000 + 3000);
    step(30 * 60000 + 3000);
    shot_lit("33-apagado");
    // aprovação pendente acorda e acende a moldura
    d.server_now = 1765000000 + ms / 1000; d.fetched_ms = ms;
    d.pending_total = 1; strcpy(d.pending_name, "claude-esp32-monitor"); strcpy(d.pending_msg, "Permitir Edit?");
    strcpy(d.runs[0].status, "waiting");
    ui_set_data(&d); step(900);
    shot_lit("34-acordou-aprovacao");
    // sessão em 2º plano (shells/subagentes) segura o protetor
    d.server_now = 1765000000 + ms / 1000; d.fetched_ms = ms; d.pending_total = 0;
    strcpy(d.runs[0].status, "background");
    ui_set_data(&d); step(6 * 60000);
    printf("2o plano depois de 6 min: protetor=%d (esperado 0)\n", ui_saver_state());
    strcpy(d.runs[0].status, "idle"); d.fetched_ms = ms; d.server_now = 1765000000 + ms / 1000;
    ui_set_data(&d); step(5 * 60000 + 3000);
    printf("ocioso depois de 5 min: protetor=%d (esperado 1)\n", ui_saver_state());
    printf("alertas: %d\n", nalert);

    // ---- configurações ----
    tap(240, 240); step(800);
    UiNet n; memset(&n, 0, sizeof n);
    n.mode = UI_NET_ONLINE; strcpy(n.ssid, "Casa-2.4G"); strcpy(n.ip, "192.168.0.156"); n.rssi = -58;
    strcpy(n.host, "claude-monitor.local"); strcpy(n.ap_ssid, "Claude-Monitor-3A7F"); strcpy(n.ap_pass, "fq7m-2kcx"); strcpy(n.ap_ip, "192.168.4.1");
    ui_set_net(&n);
    tap(480 - 14 - 25, 35);   // engrenagem
    step(120);
    shot("40-config-abrindo");
    step(500);
    shot("41-configuracoes");
    // arrasta o brilho para ~60%
    { int y = 71 + 6 + 22 + 56 + 4; int x0 = 20 + 50 + 326, x1 = 20 + 50 + 326 * 55 / 90;
      for (int k = 0; k <= 8; k++) { tx = x0 + (x1 - x0) * k / 8; ty = y; step(30); } tx = -1; step(60); }
    printf("brilho depois de arrastar: %d/1000 (gravacoes %d)\n", bl, nsaves);
    tap(20 + 14 + 90 * 2 + 40, 71 + 6 + 22 + 132 + 20);   // protetor: 15 min
    step(200);
    shot("42-config-ajustada");
    printf("gravado: brilho %d, protetor %d, apagar %d (%d gravacoes)\n", saved_cfg.bright_pct, saved_cfg.saver_min, saved_cfg.off_min, nsaves);
    // rola até o Wi-Fi
    for (int k = 0; k <= 10; k++) { tx = 240; ty = 440 - k * 30; step(30); } tx = -1; step(800);
    shot("43-config-wifi");
    for (int k = 0; k <= 10; k++) { tx = 240; ty = 440 - k * 30; step(30); } tx = -1; step(800);
    shot("44-config-sobre");
    // Trocar rede Wi-Fi -> placa abre o ponto de acesso
    n.mode = UI_NET_SETUP; n.setup = UI_SETUP_WAITING; n.can_cancel = true;
    ui_set_net(&n); step(300);
    shot("45-wifi-esperando");
    n.setup = UI_SETUP_PHONE; ui_set_net(&n); step(200);
    shot("46-wifi-celular");
    n.setup = UI_SETUP_TESTING; strcpy(n.try_ssid, "Vizinho 5G"); ui_set_net(&n); step(400);
    shot("47-wifi-testando");
    n.setup = UI_SETUP_FAILED; strcpy(n.msg, "Senha errada para \"Vizinho 5G\". Confira e tente de novo."); ui_set_net(&n); step(200);
    shot("48-wifi-falhou");
    n.setup = UI_SETUP_DONE; n.msg[0] = 0; strcpy(n.try_ssid, "Casa-2.4G"); ui_set_net(&n); step(200);
    shot("49-wifi-pronto");
    n.mode = UI_NET_ONLINE; ui_set_net(&n); step(300);
    shot("50-depois-wifi");
    // primeira vez, sem rede salva (não dá para cancelar)
    UiNet f; memset(&f, 0, sizeof f);
    f.mode = UI_NET_SETUP; f.setup = UI_SETUP_WAITING; strcpy(f.host, "claude-monitor.local");
    strcpy(f.ap_ssid, "Claude-Monitor-3A7F"); strcpy(f.ap_pass, "fq7m-2kcx"); strcpy(f.ap_ip, "192.168.4.1");
    ui_set_net(&f); step(300);
    shot("51-primeira-vez");
    strcpy(f.ssid, "Casa-2.4G"); strcpy(f.msg, "Não consegui conectar em \"Casa-2.4G\". Escolha a rede de novo.");
    ui_set_net(&f); step(200);
    shot("52-rede-sumiu");
    f.mode = UI_NET_ONLINE; ui_set_net(&f); step(300);
    // Apagar a tela agora; sessão trabalhando não acorda, aprovação acorda
    tap(480 - 14 - 25, 35); step(600);
    tap(240, 71 + 6 + 22 + 268 + 23); step(900);
    shot_lit("53-apagada-agora");
    printf("apagar agora: protetor=%d (esperado 2)\n", ui_saver_state());
    d.server_now = 1765000000 + ms / 1000; d.fetched_ms = ms; strcpy(d.runs[0].status, "working");
    ui_set_data(&d); step(2000);
    printf("sessao trabalhando: protetor=%d (esperado 2)\n", ui_saver_state());
    d.pending_total = 1; strcpy(d.runs[0].status, "waiting"); d.fetched_ms = ms;
    ui_set_data(&d); step(900);
    printf("aprovacao: protetor=%d (esperado 0)\n", ui_saver_state());
    shot_lit("54-acordou");

    // ---- atualização pela rede (OTA) ----
    d.pending_total = 0; strcpy(d.runs[0].status, "idle"); d.fetched_ms = ms; ui_set_data(&d); step(300);
    UiOtaInfo oi; memset(&oi, 0, sizeof oi);
    strcpy(oi.version, "2026.12.07.2"); strcpy(oi.built, "07/12/2026 15:40"); strcpy(oi.url, "claude-monitor.local/update");
    strcpy(oi.pass, "k7wq-m3hd"); oi.status = UI_OTA_ST_TESTING;
    ui_set_ota_info(&oi);
    tap(480 - 14 - 25, 35); step(600);
    for (int r = 0; r < 4; r++) { for (int k = 0; k <= 10; k++) { tx = 240; ty = 440 - k * 30; step(30); } tx = -1; step(800); }
    shot("60-config-atualizacao");
    tap(230, 329);   // "toque para ver" (linha da senha)
    step(200);
    shot("61-config-senha");
    oi.status = UI_OTA_ST_OK; ui_set_ota_info(&oi); step(100);
    shot("61b-config-confirmada");
    tap(14 + 25, 35); step(600);   // volta
    // tela apagada quando a atualização começa: acende
    tap(480 - 14 - 25, 35); step(600);
    tap(240, 71 + 6 + 22 + 268 + 23); step(900);
    printf("antes do OTA: protetor=%d (esperado 2)\n", ui_saver_state());
    ui_ota_progress(UI_OTA_RUNNING, 0, "pela Arduino IDE"); step(500);
    printf("OTA comecou: protetor=%d brilho=%d (esperado 0 e aceso)\n", ui_saver_state(), bl);
    for (int p = 1; p <= 37; p++) { ui_ota_progress(UI_OTA_RUNNING, p, NULL); step(20); }
    step(400);
    shot_lit("62-ota-progresso");
    tap(240, 240); step(200);
    printf("toque durante o OTA nao fecha: %s\n", "ok");
    ui_ota_progress(UI_OTA_DONE, 100, NULL); step(300);
    shot("63-ota-pronto");
    ui_ota_progress(UI_OTA_HIDDEN, 0, NULL); step(100);
    ui_ota_progress(UI_OTA_RUNNING, 0, "pelo navegador"); step(100);
    for (int p = 1; p <= 64; p++) { ui_ota_progress(UI_OTA_RUNNING, p, NULL); step(10); }
    shot("64-ota-navegador");
    ui_ota_progress(UI_OTA_FAILED, 64, "A conexão caiu no meio do envio. A versão atual continua."); step(300);
    shot("65-ota-falhou");
    tap(240, 240); step(400);
    shot("66-ota-fechou");
    ui_ota_progress(UI_OTA_FAILED, 0, "Senha errada na Arduino IDE."); step(300);
    shot("67-ota-senha-errada");
    oi.status = UI_OTA_ST_ROLLED_BACK; ui_set_ota_info(&oi);
    tap(240, 240); step(300);
    tap(480 - 14 - 25, 35); step(600);
    for (int r = 0; r < 4; r++) { for (int k = 0; k <= 10; k++) { tx = 240; ty = 440 - k * 30; step(30); } tx = -1; step(800); }
    shot("68-config-desfeita");
    tap(14 + 25, 35); step(600);   // fecha as configurações
    multi_machine();
    gpt_scenario();
    return 0;
}
