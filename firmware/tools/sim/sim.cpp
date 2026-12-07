// Simulador de host: renderiza a UI em memória e salva PPM.
#include "lvgl.h"
#include "ui.h"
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

int main(void) {
    lv_init();
    static lv_disp_draw_buf_t db; lv_disp_draw_buf_init(&db, buf, NULL, 480 * 480);
    static lv_disp_drv_t dd; lv_disp_drv_init(&dd); dd.hor_res = 480; dd.ver_res = 480; dd.flush_cb = flush; dd.draw_buf = &db;
    lv_disp_drv_register(&dd);
    static lv_indev_drv_t id; lv_indev_drv_init(&id); id.type = LV_INDEV_TYPE_POINTER; id.read_cb = read; lv_indev_drv_register(&id);

    ui_set_clock(clk);
    ui_set_alert_cb(on_alert);
    ui_set_backlight_cb(on_bl);
    ui_create();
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
    strcpy(d.net_info, "IP 192.168.31.156");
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
    shot("9-detalhes-aba");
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
    return 0;
}
