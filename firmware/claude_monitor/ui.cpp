// Tela do Claude Monitor (LVGL 8.4, 480x480). Só LVGL: o acesso à rede fica no .ino.
#include "ui.h"
#include "lvgl.h"
#include <stdio.h>
#include <string.h>
#include <time.h>

LV_FONT_DECLARE(font_ui_14);
LV_FONT_DECLARE(font_ui_18);
LV_FONT_DECLARE(font_ui_18b);
LV_FONT_DECLARE(font_ui_26b);
LV_FONT_DECLARE(font_ui_32b);

#define C_BG     0x141413
#define C_CARD   0x1f1e1d
#define C_LINE   0x2c2b29
#define C_TXT    0xece9e2
#define C_DIM    0x9a968d
#define C_ACC    0xd97757
#define C_OK     0x5fd17a
#define C_WARN   0xe8a33d
#define C_BAD    0xe0604f
#define C_TAB_ON 0x5a3324

#define W 480
#define PANEL_Y 56
#define PANEL_H 372
#define TAB_Y 432

typedef struct {
    lv_obj_t *box, *name, *meta, *dot, *status;
} Card;

static MonitorData D;
static uint32_t (*clock_ms)(void) = NULL;
static void (*refresh_cb)(void) = NULL;

static lv_obj_t *badge;
static lv_obj_t *panels[3], *tabs[3];
static lv_obj_t *bar5, *bar7, *pct5, *pct7, *sub5, *sub7;
static lv_obj_t *cnt_runs, *cnt_agents, *cnt_pend;
static Card ov_cards[3], run_cards[MON_MAX_RUNS];
static lv_obj_t *ov_empty, *runs_empty, *banner, *banner_lbl;
static lv_obj_t *det_vals[8];

/* ---------- utilidades ---------- */

static int64_t now_s(void) {
    if (!D.valid) return 0;
    uint32_t ms = clock_ms ? clock_ms() : D.fetched_ms;
    return D.server_now + (int64_t)((uint32_t)(ms - D.fetched_ms) / 1000);
}

static void fmt_dur(char *out, size_t n, int64_t s) {
    if (s < 0) s = 0;
    long d = (long)(s / 86400), h = (long)(s % 86400 / 3600), m = (long)(s % 3600 / 60), sec = (long)(s % 60);
    if (d) snprintf(out, n, "%ldd %ldh", d, h);
    else if (h) snprintf(out, n, "%ldh %02ldm", h, m);
    else snprintf(out, n, "%ldm %02lds", m, sec);
}

static void fmt_int(char *out, size_t n, long v) {
    char raw[24];
    int len = snprintf(raw, sizeof(raw), "%ld", v < 0 ? -v : v);
    size_t o = 0;
    if (v < 0 && o + 1 < n) out[o++] = '-';
    for (int i = 0; i < len && o + 1 < n; i++) {
        out[o++] = raw[i];
        int left = len - i - 1;
        if (left && left % 3 == 0 && o + 1 < n) out[o++] = '.';
    }
    out[o] = 0;
}

static struct tm local_tm(int64_t epoch) {
    time_t t = (time_t)(epoch + D.tz_offset_s);
    struct tm tmv;
    gmtime_r(&t, &tmv);
    return tmv;
}

static void fmt_hhmm(char *out, size_t n, int64_t epoch) {
    struct tm t = local_tm(epoch);
    snprintf(out, n, "%02d:%02d", t.tm_hour, t.tm_min);
}

static void fmt_day_hhmm(char *out, size_t n, int64_t epoch) {
    static const char *days[] = {"dom", "seg", "ter", "qua", "qui", "sex", "sáb"};
    struct tm t = local_tm(epoch);
    snprintf(out, n, "%s, %02d:%02d", days[t.tm_wday % 7], t.tm_hour, t.tm_min);
}

/* Só mexe no objeto quando algo muda: cada redesenho escreve na PSRAM e disputa banda com a tela RGB. */
static void set_text(lv_obj_t *l, const char *txt) {
    if (strcmp(lv_label_get_text(l), txt)) lv_label_set_text(l, txt);
}
static void set_text_color(lv_obj_t *o, uint32_t hex) {
    if (lv_obj_get_style_text_color(o, 0).full != lv_color_hex(hex).full) lv_obj_set_style_text_color(o, lv_color_hex(hex), 0);
}
static void set_bg_color(lv_obj_t *o, uint32_t hex, lv_style_selector_t sel) {
    if (lv_obj_get_style_bg_color(o, sel).full != lv_color_hex(hex).full) lv_obj_set_style_bg_color(o, lv_color_hex(hex), sel);
}
static void set_hidden(lv_obj_t *o, bool hidden) {
    if (lv_obj_has_flag(o, LV_OBJ_FLAG_HIDDEN) == hidden) return;
    if (hidden) lv_obj_add_flag(o, LV_OBJ_FLAG_HIDDEN);
    else lv_obj_clear_flag(o, LV_OBJ_FLAG_HIDDEN);
}

static lv_obj_t *label(lv_obj_t *parent, const lv_font_t *font, uint32_t color, lv_coord_t x, lv_coord_t y) {
    lv_obj_t *l = lv_label_create(parent);
    lv_obj_set_style_text_font(l, font, 0);
    lv_obj_set_style_text_color(l, lv_color_hex(color), 0);
    lv_obj_set_pos(l, x, y);
    lv_label_set_text(l, "");
    return l;
}

static lv_obj_t *box(lv_obj_t *parent, lv_coord_t x, lv_coord_t y, lv_coord_t w, lv_coord_t h, uint32_t bg) {
    lv_obj_t *o = lv_obj_create(parent);
    lv_obj_remove_style_all(o);
    lv_obj_set_pos(o, x, y);
    lv_obj_set_size(o, w, h);
    lv_obj_set_style_bg_color(o, lv_color_hex(bg), 0);
    lv_obj_set_style_bg_opa(o, LV_OPA_COVER, 0);
    lv_obj_clear_flag(o, LV_OBJ_FLAG_SCROLLABLE);
    return o;
}

static lv_obj_t *panel(lv_obj_t *parent) {
    lv_obj_t *p = box(parent, 0, PANEL_Y, W, PANEL_H, C_BG);
    lv_obj_set_style_bg_opa(p, LV_OPA_TRANSP, 0);
    return p;
}

/* ---------- componentes ---------- */

static void make_star(lv_obj_t *parent, lv_coord_t cx, lv_coord_t cy) {
    // Asterisco de 8 raios (4 linhas cruzadas).
    static lv_point_t pts[4][2] = {
        {{14, 0}, {14, 28}}, {{0, 14}, {28, 14}}, {{4, 4}, {24, 24}}, {{4, 24}, {24, 4}},
    };
    for (int i = 0; i < 4; i++) {
        lv_obj_t *ln = lv_line_create(parent);
        lv_line_set_points(ln, pts[i], 2);
        lv_obj_set_style_line_width(ln, 4, 0);
        lv_obj_set_style_line_rounded(ln, true, 0);
        lv_obj_set_style_line_color(ln, lv_color_hex(C_ACC), 0);
        lv_obj_set_pos(ln, cx - 14, cy - 14);
    }
}

static lv_obj_t *make_bar(lv_obj_t *parent, lv_coord_t x, lv_coord_t y) {
    lv_obj_t *b = lv_bar_create(parent);
    lv_obj_remove_style_all(b);
    lv_obj_set_pos(b, x, y);
    lv_obj_set_size(b, 268, 14);
    lv_bar_set_range(b, 0, 1000);
    lv_obj_set_style_bg_color(b, lv_color_hex(C_LINE), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(b, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_radius(b, 7, LV_PART_MAIN);
    lv_obj_set_style_bg_color(b, lv_color_hex(C_ACC), LV_PART_INDICATOR);
    lv_obj_set_style_bg_opa(b, LV_OPA_COVER, LV_PART_INDICATOR);
    lv_obj_set_style_radius(b, 7, LV_PART_INDICATOR);
    return b;
}

static Card make_card(lv_obj_t *parent, lv_coord_t y) {
    Card c;
    c.box = box(parent, 20, y, 440, 58, C_CARD);
    lv_obj_set_style_radius(c.box, 10, 0);
    lv_obj_set_style_border_width(c.box, 1, 0);
    lv_obj_set_style_border_color(c.box, lv_color_hex(C_LINE), 0);
    c.name = label(c.box, &font_ui_18b, C_TXT, 14, 6);
    lv_label_set_long_mode(c.name, LV_LABEL_LONG_DOT);
    lv_obj_set_width(c.name, 270);
    c.meta = label(c.box, &font_ui_14, C_DIM, 14, 33);
    lv_label_set_long_mode(c.meta, LV_LABEL_LONG_DOT);
    lv_obj_set_width(c.meta, 410);
    c.status = label(c.box, &font_ui_14, C_OK, 0, 8);
    lv_obj_set_width(c.status, 120);
    lv_obj_set_style_text_align(c.status, LV_TEXT_ALIGN_RIGHT, 0);
    lv_obj_set_pos(c.status, 440 - 14 - 120, 8);
    c.dot = box(c.box, 0, 13, 8, 8, C_OK);
    lv_obj_set_style_radius(c.dot, LV_RADIUS_CIRCLE, 0);
    lv_obj_add_flag(c.box, LV_OBJ_FLAG_HIDDEN);
    return c;
}

static void fill_card(Card *c, const MonRun *r, int64_t drift) {
    const char *st = "Ocioso";
    uint32_t col = C_DIM;
    if (!strcmp(r->status, "working")) { st = "Em execução"; col = C_OK; }
    else if (!strcmp(r->status, "waiting")) { st = "Aguardando você"; col = C_WARN; }
    else if (!strcmp(r->status, "error")) { st = "Erro"; col = C_BAD; }
    else if (!strcmp(r->status, "ended")) { st = "Encerrada"; }

    set_text(c->name, r->name);
    set_text(c->status, st);
    set_text_color(c->status, col);
    set_bg_color(c->dot, col, 0);
    lv_point_t sz;
    lv_txt_get_size(&sz, st, &font_ui_14, 0, 0, LV_COORD_MAX, LV_TEXT_FLAG_NONE);
    if (lv_obj_get_x(c->dot) != 440 - 14 - sz.x - 14) lv_obj_set_x(c->dot, 440 - 14 - sz.x - 14);

    char meta[128] = "", t[24];
    size_t n = 0;
    if (r->project[0] && strcmp(r->project, r->name)) n += snprintf(meta + n, sizeof(meta) - n, "%s", r->project);
    if (r->model[0]) n += snprintf(meta + n, sizeof(meta) - n, "%s%s", n ? " · " : "", r->model);
    if (r->agents) n += snprintf(meta + n, sizeof(meta) - n, "%s%d agente%s", n ? " · " : "", r->agents, r->agents > 1 ? "s" : "");
    if (r->elapsed_s >= 0) { fmt_dur(t, sizeof(t), r->elapsed_s + drift); n += snprintf(meta + n, sizeof(meta) - n, "%s%s", n ? " · " : "", t); }
    else if (r->idle_s >= 0) { fmt_dur(t, sizeof(t), r->idle_s + drift); n += snprintf(meta + n, sizeof(meta) - n, "%shá %s", n ? " · " : "", t); }
    set_text(c->meta, meta);
    set_hidden(c->box, false);
}

static void tab_cb(lv_event_t *e) {
    intptr_t idx = (intptr_t)lv_event_get_user_data(e);
    for (int i = 0; i < 3; i++) {
        if (i == idx) set_hidden(panels[i], false);
        else set_hidden(panels[i], true);
        lv_obj_set_style_bg_opa(tabs[i], i == idx ? LV_OPA_COVER : LV_OPA_TRANSP, 0);
        lv_obj_set_style_text_color(lv_obj_get_child(tabs[i], 0), lv_color_hex(i == idx ? C_TXT : C_DIM), 0);
    }
}

static void badge_cb(lv_event_t *e) {
    (void)e;
    if (refresh_cb) refresh_cb();
}

/* ---------- desenho ---------- */

static void render(void) {
    char buf[192], t[32];
    int64_t now = now_s();
    int64_t drift = D.valid ? now - D.server_now : 0;

    // Execuções antigas: sem notícia do Claude Code há 30 min, as sessões são consideradas encerradas.
    if (D.valid && drift > 30 * 60) {
        D.run_count = 0;
        D.runs_total = D.agents_total = D.pending_total = 0;
    }

    // Selo de leitura (canto superior direito)
    uint32_t badge_col = C_DIM;
    if (!D.valid) {
        snprintf(buf, sizeof(buf), D.net_info[0] ? "aguardando dados\n%s" : "aguardando dados", D.net_info);
        badge_col = C_WARN;
    } else if (!D.has_obs) {
        snprintf(buf, sizeof(buf), "sem leitura\nabra o Claude Code");
        badge_col = C_WARN;
    } else {
        fmt_hhmm(t, sizeof(t), D.observed_at);
        bool stale = (now - D.observed_at) > 15 * 60;
        char age[24];
        fmt_dur(age, sizeof(age), now - D.observed_at);
        snprintf(buf, sizeof(buf), "leitura %s\n%shá %s", t, stale ? LV_SYMBOL_WARNING " " : "", age);
        if (stale) badge_col = C_WARN;
    }
    set_text(badge, buf);
    set_text_color(badge, badge_col);

    // Barras de limite
    const MonWindow *ws[2] = {&D.five, &D.week};
    lv_obj_t *bars[2] = {bar5, bar7}, *pcts[2] = {pct5, pct7}, *subs[2] = {sub5, sub7};
    for (int i = 0; i < 2; i++) {
        const MonWindow *w = ws[i];
        bool expired = w->present && (w->expired || (w->resets_at && w->resets_at <= now));
        float pct = !w->present ? 0 : expired ? 0 : w->pct;
        if (pct > 100) pct = 100;
        if (lv_bar_get_value(bars[i]) != (int32_t)(pct * 10)) lv_bar_set_value(bars[i], (int32_t)(pct * 10), LV_ANIM_OFF);
        uint32_t col = pct >= 90 ? C_BAD : pct >= 75 ? C_WARN : C_ACC;
        set_bg_color(bars[i], col, LV_PART_INDICATOR);
        if (!w->present) {
            set_text(pcts[i], "--");
            set_text(subs[i], "sem leitura");
        } else {
            snprintf(buf, sizeof(buf), "%d%%", (int)(pct + 0.5f));
            set_text(pcts[i], buf);
            if (expired) snprintf(buf, sizeof(buf), "reiniciou · aguardando nova leitura");
            else if (!w->resets_at) buf[0] = 0;
            else if (i == 0) { fmt_dur(t, sizeof(t), w->resets_at - now); snprintf(buf, sizeof(buf), "reinicia em %s", t); }
            else { fmt_day_hhmm(t, sizeof(t), w->resets_at); snprintf(buf, sizeof(buf), "reinicia %s", t); }
            set_text(subs[i], buf);
        }
    }

    // Contadores
    { char _n[16]; snprintf(_n, sizeof(_n), "%d", D.runs_total); set_text(cnt_runs, _n); }
    { char _n[16]; snprintf(_n, sizeof(_n), "%d", D.agents_total); set_text(cnt_agents, _n); }
    { char _n[16]; snprintf(_n, sizeof(_n), "%d", D.pending_total); set_text(cnt_pend, _n); }
    set_text_color(cnt_pend, D.pending_total ? C_WARN : C_TXT);

    // Cards da visão geral (2 quando há banner, senão 3)
    bool has_pending = D.pending_total > 0;
    int ov_max = has_pending ? 2 : 3;
    for (int i = 0; i < 3; i++) {
        if (i < D.run_count && i < ov_max) fill_card(&ov_cards[i], &D.runs[i], drift);
        else set_hidden(ov_cards[i].box, true);
    }
    if (D.run_count) set_hidden(ov_empty, true);
    else set_hidden(ov_empty, false);

    if (has_pending) {
        if (D.pending_total == 1) snprintf(buf, sizeof(buf), LV_SYMBOL_WARNING "  %s: %s", D.pending_name, D.pending_msg);
        else snprintf(buf, sizeof(buf), LV_SYMBOL_WARNING "  %d aprovações pendentes", D.pending_total);
        set_text(banner_lbl, buf);
        set_hidden(banner, false);
    } else {
        set_hidden(banner, true);
    }

    // Aba Execuções
    for (int i = 0; i < MON_MAX_RUNS; i++) {
        if (i < D.run_count) fill_card(&run_cards[i], &D.runs[i], drift);
        else set_hidden(run_cards[i].box, true);
    }
    if (D.run_count) set_hidden(runs_empty, true);
    else set_hidden(runs_empty, false);

    // Aba Detalhes
    if (D.has_last) {
        set_text(det_vals[0], D.last_name);
        set_text(det_vals[1], D.last_model[0] ? D.last_model : "--");
        if (D.last_ctx_pct >= 0) { char _n[16]; snprintf(_n, sizeof(_n), "%d%%", (int)(D.last_ctx_pct + 0.5f)); set_text(det_vals[2], _n); }
        else set_text(det_vals[2], "--");
        fmt_int(t, sizeof(t), D.last_in_tokens);
        set_text(det_vals[3], t);
        fmt_int(t, sizeof(t), D.last_out_tokens);
        set_text(det_vals[4], t);
        snprintf(buf, sizeof(buf), "US$ %.2f", (double)D.last_cost);
        set_text(det_vals[5], buf);
    } else {
        for (int i = 0; i < 6; i++) set_text(det_vals[i], i ? "--" : "Nenhuma sessão observada");
    }
    if (D.has_obs) fmt_hhmm(t, sizeof(t), D.observed_at); else snprintf(t, sizeof(t), "--");
    set_text(det_vals[6], t);
    set_text(det_vals[7], D.net_info[0] ? D.net_info : "--");
}

static void tick_cb(lv_timer_t *t) {
    (void)t;
    render();
}

/* ---------- API ---------- */

void ui_set_clock(uint32_t (*ms_fn)(void)) { clock_ms = ms_fn; }
void ui_set_refresh_cb(void (*cb)(void)) { refresh_cb = cb; }

void ui_set_data(const MonitorData *d) {
    D = *d;
    render();
}

void ui_create(void) {
    memset(&D, 0, sizeof(D));
    lv_obj_t *scr = lv_scr_act();
    lv_obj_set_style_bg_color(scr, lv_color_hex(C_BG), 0);
    lv_obj_set_style_bg_opa(scr, LV_OPA_COVER, 0);
    lv_obj_clear_flag(scr, LV_OBJ_FLAG_SCROLLABLE);

    // Cabeçalho
    make_star(scr, 36, 30);
    lv_obj_t *title = label(scr, &font_ui_26b, C_TXT, 62, 14);
    lv_label_set_text(title, "Claude Monitor");
    badge = label(scr, &font_ui_14, C_DIM, W - 20 - 170, 12);
    lv_obj_set_width(badge, 170);
    lv_obj_set_style_text_align(badge, LV_TEXT_ALIGN_RIGHT, 0);
    lv_obj_add_flag(badge, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_ext_click_area(badge, 12);
    lv_obj_add_event_cb(badge, badge_cb, LV_EVENT_CLICKED, NULL);

    // Visão geral
    lv_obj_t *p = panels[0] = panel(scr);
    lv_label_set_text(label(p, &font_ui_18, C_TXT, 20, 6), "5 horas");
    bar5 = make_bar(p, 112, 11);
    pct5 = label(p, &font_ui_18b, C_TXT, 390, 5);
    lv_obj_set_width(pct5, 70);
    lv_obj_set_style_text_align(pct5, LV_TEXT_ALIGN_RIGHT, 0);
    sub5 = label(p, &font_ui_14, C_DIM, 112, 30);

    lv_label_set_text(label(p, &font_ui_18, C_TXT, 20, 60), "Semana");
    bar7 = make_bar(p, 112, 65);
    pct7 = label(p, &font_ui_18b, C_TXT, 390, 59);
    lv_obj_set_width(pct7, 70);
    lv_obj_set_style_text_align(pct7, LV_TEXT_ALIGN_RIGHT, 0);
    sub7 = label(p, &font_ui_14, C_DIM, 112, 84);

    const char *cnames[3] = {"Execuções", "Agentes", "Pendente"};
    lv_obj_t **cvals[3] = {&cnt_runs, &cnt_agents, &cnt_pend};
    for (int i = 0; i < 3; i++) {
        lv_coord_t x = 20 + i * 147;
        lv_obj_t *v = *cvals[i] = label(p, &font_ui_32b, C_TXT, x, 116);
        lv_obj_set_width(v, 147);
        lv_obj_set_style_text_align(v, LV_TEXT_ALIGN_CENTER, 0);
        lv_obj_t *n = label(p, &font_ui_14, C_DIM, x, 156);
        lv_obj_set_width(n, 147);
        lv_obj_set_style_text_align(n, LV_TEXT_ALIGN_CENTER, 0);
        lv_label_set_text(n, cnames[i]);
        if (i) box(p, x, 124, 1, 50, C_LINE);
    }
    for (int i = 0; i < 3; i++) ov_cards[i] = make_card(p, 186 + i * 62);
    ov_empty = label(p, &font_ui_14, C_DIM, 0, 240);
    lv_obj_set_width(ov_empty, W);
    lv_obj_set_style_text_align(ov_empty, LV_TEXT_ALIGN_CENTER, 0);
    lv_label_set_text(ov_empty, "Nenhuma sessão do Claude Code ativa");

    banner = box(p, 20, 314, 440, 48, 0x4a3412);
    lv_obj_set_style_radius(banner, 10, 0);
    lv_obj_set_style_border_width(banner, 1, 0);
    lv_obj_set_style_border_color(banner, lv_color_hex(0x8a6020), 0);
    banner_lbl = label(banner, &font_ui_18, 0xf3c46b, 14, 13);
    lv_label_set_long_mode(banner_lbl, LV_LABEL_LONG_DOT);
    lv_obj_set_width(banner_lbl, 412);
    lv_obj_add_flag(banner, LV_OBJ_FLAG_HIDDEN);

    // Execuções
    p = panels[1] = panel(scr);
    for (int i = 0; i < MON_MAX_RUNS; i++) run_cards[i] = make_card(p, 8 + i * 66);
    runs_empty = label(p, &font_ui_14, C_DIM, 0, 150);
    lv_obj_set_width(runs_empty, W);
    lv_obj_set_style_text_align(runs_empty, LV_TEXT_ALIGN_CENTER, 0);
    lv_label_set_text(runs_empty, "Nenhuma sessão do Claude Code ativa");
    lv_obj_add_flag(p, LV_OBJ_FLAG_HIDDEN);

    // Detalhes
    p = panels[2] = panel(scr);
    const char *keys[8] = {"Sessão", "Modelo", "Contexto", "Tokens entrada", "Tokens saída", "Custo estimado", "Última leitura", "Rede"};
    for (int i = 0; i < 8; i++) {
        lv_label_set_text(label(p, &font_ui_18, C_DIM, 20, 8 + i * 34), keys[i]);
        det_vals[i] = label(p, &font_ui_18, C_TXT, 180, 8 + i * 34);
        lv_label_set_long_mode(det_vals[i], LV_LABEL_LONG_DOT);
        lv_obj_set_width(det_vals[i], 280);
    }
    lv_obj_t *note = label(p, &font_ui_14, C_DIM, 20, 290);
    lv_obj_set_width(note, 440);
    lv_label_set_long_mode(note, LV_LABEL_LONG_WRAP);
    lv_label_set_text(note, "Só o Claude Code atualiza os limites. Uso no claude.ai ou em outras "
                            "ferramentas entra quando o Claude Code estiver aberto. A tela guarda a última leitura.");
    lv_obj_add_flag(p, LV_OBJ_FLAG_HIDDEN);

    // Abas
    box(scr, 0, TAB_Y - 1, W, 1, C_LINE);
    const char *tnames[3] = {"Visão geral", "Execuções", "Detalhes"};
    for (int i = 0; i < 3; i++) {
        lv_obj_t *b = tabs[i] = box(scr, i * 160, TAB_Y, 160, W - TAB_Y, C_TAB_ON);
        lv_obj_set_style_bg_opa(b, i == 0 ? LV_OPA_COVER : LV_OPA_TRANSP, 0);
        lv_obj_add_flag(b, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_t *l = label(b, &font_ui_18, i == 0 ? C_TXT : C_DIM, 0, 0);
        lv_label_set_text(l, tnames[i]);
        lv_obj_center(l);
        lv_obj_add_event_cb(b, tab_cb, LV_EVENT_CLICKED, (void *)(intptr_t)i);
    }

    render();
    lv_timer_create(tick_cb, 1000, NULL);
}
