// Medição no PC: quanto custa desenhar cada animação (tempo de CPU por quadro, área redesenhada).
// O PC é dezenas de vezes mais rápido que o ESP32-S3; compare as proporções, não os ms.
// Uso: ./build/bench [linhas_do_buffer]
#include "lvgl.h"
#include "ui.h"
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <time.h>

static lv_color_t fb[480 * 480];
static lv_color_t *buf1, *buf2;
static int tx = -1, ty = -1;
static uint32_t ms = 0;
static uint32_t clk(void) { return ms; }
static long px = 0, chunks = 0, frames = 0;
static double busy_ns = 0;

static void flush(lv_disp_drv_t *d, const lv_area_t *a, lv_color_t *c) {
    int w = a->x2 - a->x1 + 1;
    for (int y = a->y1; y <= a->y2; y++) { memcpy(&fb[y * 480 + a->x1], c, w * sizeof(lv_color_t)); c += w; }
    px += (long)w * (a->y2 - a->y1 + 1);
    chunks++;
    if (lv_disp_flush_is_last(d)) frames++;
    lv_disp_flush_ready(d);
}
static void rd(lv_indev_drv_t *d, lv_indev_data_t *data) {
    (void)d;
    if (tx >= 0) { data->point.x = tx; data->point.y = ty; data->state = LV_INDEV_STATE_PR; }
    else data->state = LV_INDEV_STATE_REL;
}
static double now_ns(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec * 1e9 + t.tv_nsec; }
static void step(int n_ms) {
    for (int i = 0; i < n_ms; i++) {
        lv_tick_inc(1); ms += 1;
        double t0 = now_ns(); lv_timer_handler(); busy_ns += now_ns() - t0;
    }
}
static void reset(void) { px = chunks = frames = 0; busy_ns = 0; }
static void report(const char *what, int dur_ms) {
    printf("%-28s quadros %3ld  pedaços %4ld  px/quadro %7ld  CPU/quadro %6.3f ms  CPU total %7.2f ms em %d ms\n",
           what, frames, chunks, frames ? px / frames : 0, frames ? busy_ns / 1e6 / frames : 0, busy_ns / 1e6, dur_ms);
}
static void tap(int x, int y) { tx = x; ty = y; step(60); tx = -1; step(60); }

static MonRun mkrun(const char *id, const char *name, const char *st) {
    MonRun r; memset(&r, 0, sizeof r);
    strcpy(r.id, id); strcpy(r.name, name); strcpy(r.project, name); strcpy(r.model, "Opus 4.5"); strcpy(r.status, st);
    r.agents = 2; r.elapsed_s = 100; r.idle_s = -1; r.ctx_pct = 42; r.ctx_size = 200000; r.in_tok = 84000; r.out_tok = 1200;
    r.cache_read = -1; r.cache_hit = -1; r.cost = 1.25f; r.dur_s = 600; r.api_s = 200; r.think = -1; r.tool_ago_s = -1; r.age_s = -1;
    return r;
}

int main(int argc, char **argv) {
    int lines = argc > 1 ? atoi(argv[1]) : 20;
    buf1 = (lv_color_t *)malloc(480 * lines * sizeof(lv_color_t));
    buf2 = (lv_color_t *)malloc(480 * lines * sizeof(lv_color_t));
    lv_init();
    static lv_disp_draw_buf_t db; lv_disp_draw_buf_init(&db, buf1, buf2, 480 * lines);
    static lv_disp_drv_t dd; lv_disp_drv_init(&dd); dd.hor_res = 480; dd.ver_res = 480; dd.flush_cb = flush; dd.draw_buf = &db;
    lv_disp_drv_register(&dd);
    static lv_indev_drv_t id; lv_indev_drv_init(&id); id.type = LV_INDEV_TYPE_POINTER; id.read_cb = rd; lv_indev_drv_register(&id);
    ui_set_clock(clk);
    ui_create();
    step(100);

    MonitorData d; memset(&d, 0, sizeof d);
    d.valid = true; d.server_now = 1765000000; d.fetched_ms = ms; d.tz_offset_s = -3 * 3600;
    d.has_obs = true; d.observed_at = d.server_now - 60;
    d.five = (MonWindow){true, 68, false, d.server_now + 2 * 3600};
    d.week = (MonWindow){true, 42, false, d.server_now + 3 * 86400};
    d.runs_total = 3; d.agents_total = 4; d.run_count = 3;
    d.runs[0] = mkrun("aaa", "Véspera", "working");
    d.runs[1] = mkrun("bbb", "Sinapse", "working");
    d.runs[2] = mkrun("ccc", "claude-esp32-monitor", "idle");
    strcpy(d.net_info, "IP 192.168.31.156");
    ui_set_data(&d);
    step(2000);
    printf("Buffer de desenho: %d linhas (%d pedaços por tela cheia), período de quadro %d ms\n",
           lines, (480 + lines - 1) / lines, LV_DISP_DEF_REFR_PERIOD);

    reset(); lv_obj_invalidate(lv_scr_act()); step(LV_DISP_DEF_REFR_PERIOD + 1); report("tela cheia (1 quadro)", LV_DISP_DEF_REFR_PERIOD + 1);
    reset(); tap(240, 418 + 27); step(300); report("troca de aba (deslizar)", 420);
    reset(); tap(80, 418 + 27); step(300); report("volta p/ visão geral", 420);
    reset(); step(2000); report("2 s parado (pulsos, mascote)", 2000);
    reset(); tap(240, 60 + 8 + 30); step(400); report("abre detalhe da sessão", 520);
    reset(); tap(38, 35); step(400); report("fecha detalhe", 520);
    d.run_count = 0; d.runs_total = d.agents_total = 0; d.server_now += 60; d.fetched_ms = ms;
    ui_set_data(&d); step(1500);
    reset(); step(2400); report("mascote grande respirando", 2400);
    // Custo puro de redesenhar a tela toda (melhor de 5 rodadas de 50 quadros)
    double best = 1e18;
    for (int k = 0; k < 5; k++) {
        double t0 = now_ns();
        for (int i = 0; i < 50; i++) { lv_obj_invalidate(lv_scr_act()); lv_refr_now(NULL); }
        double t = (now_ns() - t0) / 50;
        if (t < best) best = t;
    }
    printf("redesenho da tela inteira: %.3f ms por quadro (melhor de 5)\n", best / 1e6);
    return 0;
}
