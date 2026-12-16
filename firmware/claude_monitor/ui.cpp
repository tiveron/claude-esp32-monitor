// Tela do Claude Monitor (LVGL 8.4, 480x480). Só LVGL: o acesso à rede fica no .ino.
#include "ui.h"
#include "icons.h"
#include "mascot.h"
#include "monitor_merge.h"
#include "lvgl.h"
#include <stdio.h>
#include <string.h>
#include <time.h>
#include <stdlib.h>
#if __has_include(<esp_heap_caps.h>)
#include <esp_heap_caps.h>
#endif

LV_FONT_DECLARE(font_ui_14);
LV_FONT_DECLARE(font_ui_18);
LV_FONT_DECLARE(font_ui_18b);
LV_FONT_DECLARE(font_ui_26b);
LV_FONT_DECLARE(font_ui_32b);

#define C_BG       0x141413
#define C_CARD     0x1f1e1d
#define C_TILE     0x2a2927
#define C_LINE     0x2f2e2b
#define C_TXT      0xece9e2
#define C_DIM      0x9a968d
#define C_ACC      0xd97757
#define C_OK       0x5fd17a
#define C_WARN     0xe8a33d
#define C_BAD      0xe0604f
#define C_TAB_ON   0x6b3a27
#define C_BAN_BG   0x3b2a12
#define C_BAN_LINE 0x8a6020
#define C_BAN_TXT  0xf3c46b
#define C_CRIT_BG   0x3b1714   // faixa/selo de aviso urgente (vermelho)
#define C_CRIT_LINE 0x8a2e24
#define C_CRIT_TXT  0xf59a8c
#define C_GPT       0xcfcac0   // GPT (Codex): etiqueta das sessões e barras dos limites dele

#define W 480
// Cores das máquinas (etiqueta e cabeçalho), na ordem em que chegam. Longe das cores de estado.
static const uint32_t MACHINE_COLORS[MON_COLORS] = {0x6aa7f0, 0xb594f2, 0x4cc8d6, 0xe887b8};
#define MH_H   28              // cabeçalho de máquina na aba Execuções
#define MH_GAP 6               // espaço entre o cabeçalho e o primeiro cartão
#define GROUP_GAP 10           // espaço entre o último cartão de uma máquina e a próxima
#define PANEL_Y 60
#define PANEL_H 354
#define TAB_Y 418
#define TAB_H 54
#define TAB_W 152
#define SLIDE_MS 260
#define BAR_ANIM_MS 700
#define LONG_TASK_S 120        // tarefa que rodou mais que isso avisa quando termina

/* Avisos de contexto cheio e de limite de uso (em %). Ajuste à vontade.
   Nível 1 (laranja) a partir de WARN, nível 2 (vermelho) a partir de CRIT. */
#define WARN_CTX_PCT   85
#define CRIT_CTX_PCT   95
#define WARN_LIMIT_PCT 85
#define CRIT_LIMIT_PCT 95
#define WARN_HYST      3       // só desce de nível quando cair este tanto abaixo do limiar (evita piscar)
#define WARN_BANNER_S  60      // a faixa de aviso fica este tempo na visão geral (toque fecha antes)

/* Protetor de tela.
   Sem sessão trabalhando, sem aprovação pendente, sem aviso na tela e sem toque por saver_after_s:
   a tela escurece e mostra o robô dormindo com um relógio. Depois de mais saver_off_s o
   backlight apaga de vez (0 = nunca). Toque ou qualquer evento relevante acorda.
   Tempo do protetor, tempo para apagar e brilho normal agora se ajustam na tela de configurações
   (engrenagem no canto); os valores abaixo são o padrão de fábrica. */
#define SAVER_AFTER_S      (5 * 60)
#define SAVER_OFF_AFTER_S  (30 * 60)
#define BRIGHT_AWAKE       100     // brilho normal (%)
#define BRIGHT_MIN         10      // menor brilho normal aceito na tela de configurações
#define BRIGHT_SAVER       12      // brilho no protetor (%)
#define SAVER_DIM_MS       450     // escurece antes de trocar para o protetor
#define SAVER_RISE_MS      900     // acende devagar até o brilho do protetor
#define SAVER_OFF_MS       2500    // apaga devagar
#define WAKE_DIM_MS        120     // ao acordar: escurece rápido, troca a tela no escuro...
#define WAKE_RISE_MS       350     // ...e acende
#define SAVER_MOVE_MIN     1       // o robô e o relógio mudam de lugar a cada tantos minutos

typedef struct {
    lv_obj_t *box, *tile, *icon, *name, *meta, *meta_t, *dot, *halo, *status, *chip, *chip_lbl;
    lv_obj_t *mtag, *mtag_lbl;   // etiqueta com o nome da máquina (visão geral)
    bool pulsing;
    uint32_t flash_col;
} Card;

// Na PSRAM (ui_create): com várias máquinas a lista cresceu e a RAM interna fica para o Wi-Fi.
static MonitorData *D;
static uint32_t (*clock_ms)(void) = NULL;
static void (*refresh_cb)(void) = NULL;
static void (*alert_cb)(int kind) = NULL;

static lv_obj_t *badge;
static lv_obj_t *panels[3], *tabs[3], *tab_icons[3], *tab_lbls[3], *tab_ind, *tab_divs[2];
static int cur_tab = 0;
static lv_obj_t *bar5, *bar7, *pct5, *pct7, *sub5, *sub7;
static lv_obj_t *cnt_runs, *cnt_machines, *cnt_pend, *cnt_pend_icon;
// Com o GPT em uso, a linha dos contadores dá lugar aos limites dele (5 horas e semana).
static lv_obj_t *cnt_row, *gpt_row, *gpt_bar[2], *gpt_pct[2], *gpt_sub[2];
static lv_obj_t *mh_box[MON_MAX_MACHINES], *mh_dot[MON_MAX_MACHINES], *mh_name[MON_MAX_MACHINES], *mh_info[MON_MAX_MACHINES];
static Card ov_cards[3], run_cards[MON_MAX_RUNS];
static int ov_shown = 0;
static lv_obj_t *ov_empty, *runs_empty, *banner, *banner_lbl;
static lv_obj_t *frame[4];      // moldura de alerta (4 tiras finas: redesenha pouco)
static int frame_kind = 0;
static Mascot *mascot_small, *mascot_big;  // cabeçalho e, com tudo ocioso, grande no meio

/* Protetor de tela: escudo transparente na camada de cima (o toque que acorda não chega aos botões),
   conteúdo preto com o robô dormindo e o relógio. */
enum { SV_AWAKE, SV_ENTERING, SV_SAVER, SV_OFF, SV_WAKING };
static int sv_stage = SV_AWAKE;
static bool sv_covering = false;               // conteúdo do protetor visível (cobre a tela)
static lv_obj_t *sv_shield, *sv_box, *sv_clock, *sv_date;
static Mascot *mascot_saver;
static uint32_t sv_since = 0;                  // quando entrou no protetor (ms)
static int sv_spot = 0, sv_last_min = -1;
static void (*backlight_cb)(int pct) = NULL;
static int saver_after_s = SAVER_AFTER_S, saver_off_s = SAVER_OFF_AFTER_S, bright_awake = BRIGHT_AWAKE;
static bool sv_forced = false;                 // "Apagar a tela agora": só alertas acordam
static int saver_bright(void) { return bright_awake < BRIGHT_SAVER ? bright_awake : BRIGHT_SAVER; }
static int bl_pct = -1;                        // último brilho enviado
static int32_t bl_level = 1000;                // brilho na escala percebida (0..1000)

/* Avisos: nível atual de cada limite e do contexto de cada sessão (0 nada, 1 laranja, 2 vermelho).
   A faixa e a moldura só aparecem quando um nível SOBE; depois fica só o indicador discreto. */
static int lim_lvl[2];                         // 5 horas, semana
typedef struct { char id[12]; char name[48]; int lvl; } CtxWarn;
static CtxWarn ctxw[MON_MAX_RUNS];
static int ctxw_n = 0;
static bool warn_ready = false;                // primeira leitura só registra os níveis, sem alarde
static lv_obj_t *wbanner, *wbanner_icon, *wbanner_lbl;
static int64_t wb_until = 0;                   // faixa de aviso visível até (relógio do serviço)
static int wb_src = -1, wb_lvl = 0;            // 0 = 5 horas, 1 = semana, 2 = contexto de uma sessão
static char wb_id[12], wb_name[48];
static int frame_lvl = 1;

/* Tela de detalhes de uma execução (abre ao tocar num card). */
enum { R_PEND, R_BG, R_MODEL, R_AGENTS, R_TOOL, R_OUT, R_CACHE, R_COST, R_TIME, R_LINES, R_ACT, R_MODE, R_REPO, R_BRANCH, R_AGENT, R_SESS, R_COUNT };
static const char *row_keys[R_COUNT] = {
    "Aguardando", "2º plano", "Modelo", "Subagentes", "Ferramenta", "Saída", "Cache", "Custo", "Tempo",
    "Linhas", "Atividade", "Permissões", "Repositório", "Worktree", "Agente", "Sessão",
};
static lv_obj_t *dv_scr, *dv_title, *dv_dot, *dv_status, *dv_body, *dv_ctx_bar, *dv_ctx_pct, *dv_ctx_sub;
static lv_obj_t *dv_rows[R_COUNT], *dv_vals[R_COUNT];
static bool dv_open = false;
static bool st_open = false;   // tela de configurações aberta
static lv_obj_t *ota_scr;      // tela de atualização (camada de cima)
static bool ota_visible(void) { return ota_scr && !lv_obj_has_flag(ota_scr, LV_OBJ_FLAG_HIDDEN); }
static void st_close(bool animate);
static bool setup_visible(void);
static MonRun dv_run;          // cópia da execução mostrada (continua visível se ela sair da lista)
static bool dv_gone = false;
static char dv_mach[MON_MACHINE_LEN];   // máquina da execução mostrada
static int64_t dv_base = 0;    // server_now quando dv_run foi atualizado

/* Estado anterior, para perceber transições (terminou, nova aprovação). */
typedef struct {
    char id[12];
    char name[48];
    char status[12];
    int32_t elapsed_s;
} PrevRun;
static PrevRun prev[MON_MAX_RUNS];
static int prev_n = 0, prev_pending = 0;
static int64_t prev_now = 0;
static bool prev_valid = false;

/* ---------- utilidades ---------- */

static void *ui_big_calloc(size_t n) {
#if __has_include(<esp_heap_caps.h>)
    void *p = heap_caps_calloc(1, n, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (p) return p;
#endif
    return calloc(1, n);
}


static int64_t now_s(void) {
    if (!D->valid) return 0;
    uint32_t ms = clock_ms ? clock_ms() : D->fetched_ms;
    return D->server_now + (int64_t)((uint32_t)(ms - D->fetched_ms) / 1000);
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
    time_t t = (time_t)(epoch + D->tz_offset_s);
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

static lv_obj_t *icon(lv_obj_t *parent, const lv_font_t *font, const char *sym, uint32_t color, lv_coord_t x, lv_coord_t y) {
    lv_obj_t *l = label(parent, font, color, x, y);
    lv_label_set_text(l, sym);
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

// Cartão arredondado com borda sutil.
static lv_obj_t *card_box(lv_obj_t *parent, lv_coord_t x, lv_coord_t y, lv_coord_t w, lv_coord_t h) {
    lv_obj_t *o = box(parent, x, y, w, h, C_CARD);
    lv_obj_set_style_radius(o, 12, 0);
    lv_obj_set_style_border_width(o, 1, 0);
    lv_obj_set_style_border_color(o, lv_color_hex(C_LINE), 0);
    lv_obj_clear_flag(o, LV_OBJ_FLAG_CLICKABLE);
    return o;
}

static lv_obj_t *panel(lv_obj_t *parent) {
    lv_obj_t *p = box(parent, 0, PANEL_Y, W, PANEL_H, C_BG);
    lv_obj_set_style_bg_opa(p, LV_OPA_TRANSP, 0);
    lv_obj_clear_flag(p, LV_OBJ_FLAG_CLICKABLE);
    return p;
}

/* ---------- animações ---------- */

static void anim_x_cb(void *o, int32_t v) { lv_obj_set_x((lv_obj_t *)o, (lv_coord_t)v); }
static void anim_hide_cb(lv_anim_t *a) { lv_obj_add_flag((lv_obj_t *)a->var, LV_OBJ_FLAG_HIDDEN); }

// Desliza o objeto no eixo x; com hide_at_end ele some ao chegar.
static void slide(lv_obj_t *o, int32_t from, int32_t to, bool hide_at_end) {
    lv_anim_del(o, anim_x_cb);
    lv_obj_set_x(o, (lv_coord_t)from);
    set_hidden(o, false);
    lv_anim_t a;
    lv_anim_init(&a);
    lv_anim_set_var(&a, o);
    lv_anim_set_exec_cb(&a, anim_x_cb);
    lv_anim_set_values(&a, from, to);
    lv_anim_set_time(&a, SLIDE_MS);
    lv_anim_set_path_cb(&a, lv_anim_path_ease_out);
    if (hide_at_end) lv_anim_set_ready_cb(&a, anim_hide_cb);
    lv_anim_start(&a);
}

// Ponto pulsando: um halo que cresce e some atrás do ponto de status.
static void halo_cb(void *var, int32_t v) {
    Card *c = (Card *)var;
    lv_coord_t sz = (lv_coord_t)(8 + v * 12 / 1000);
    lv_coord_t cx = lv_obj_get_x(c->dot) + 4, cy = lv_obj_get_y(c->dot) + 4;
    lv_obj_set_size(c->halo, sz, sz);
    lv_obj_set_pos(c->halo, cx - sz / 2, cy - sz / 2);
    lv_obj_set_style_bg_opa(c->halo, (lv_opa_t)(170 * (1000 - v) / 1000), 0);
}

static void card_pulse(Card *c, bool on) {
    if (on == c->pulsing) return;
    c->pulsing = on;
    lv_anim_del(c, halo_cb);
    set_hidden(c->halo, !on);
    if (!on) return;
    lv_anim_t a;
    lv_anim_init(&a);
    lv_anim_set_var(&a, c);
    lv_anim_set_exec_cb(&a, halo_cb);
    lv_anim_set_values(&a, 0, 1000);
    lv_anim_set_time(&a, 1100);
    lv_anim_set_repeat_delay(&a, 250);
    lv_anim_set_repeat_count(&a, LV_ANIM_REPEAT_INFINITE);
    lv_anim_set_path_cb(&a, lv_anim_path_ease_out);
    lv_anim_start(&a);
}

// Brilho rápido no cartão quando a sessão termina (verde) ou falha (vermelho).
static void flash_cb(void *var, int32_t v) {
    Card *c = (Card *)var;
    lv_obj_set_style_border_color(c->box, lv_color_mix(lv_color_hex(c->flash_col), lv_color_hex(C_LINE), (uint8_t)v), 0);
    lv_obj_set_style_bg_color(c->box, lv_color_mix(lv_color_hex(c->flash_col), lv_color_hex(C_CARD), (uint8_t)(v / 4)), 0);
}

static void flash_end_cb(lv_anim_t *a) {
    Card *c = (Card *)a->var;
    lv_obj_set_style_border_width(c->box, 1, 0);
    lv_obj_set_style_border_color(c->box, lv_color_hex(C_LINE), 0);
    lv_obj_set_style_bg_color(c->box, lv_color_hex(C_CARD), 0);
}

static void card_flash(Card *c, uint32_t col) {
    c->flash_col = col;
    lv_anim_del(c, flash_cb);
    lv_obj_set_style_border_width(c->box, 2, 0);
    lv_anim_t a;
    lv_anim_init(&a);
    lv_anim_set_var(&a, c);
    lv_anim_set_exec_cb(&a, flash_cb);
    lv_anim_set_values(&a, 255, 0);
    lv_anim_set_time(&a, 1400);
    lv_anim_set_path_cb(&a, lv_anim_path_ease_in);
    lv_anim_set_ready_cb(&a, flash_end_cb);
    lv_anim_start(&a);
}

// Moldura colorida na borda da tela para chamar atenção.
static void frame_opa_cb(void *var, int32_t v) {
    (void)var;
    for (int i = 0; i < 4; i++) lv_obj_set_style_bg_opa(frame[i], (lv_opa_t)v, 0);
}

static void frame_hide(void) {
    lv_anim_del(frame, frame_opa_cb);
    for (int i = 0; i < 4; i++) set_hidden(frame[i], true);
    frame_kind = 0;
}

static void frame_end_cb(lv_anim_t *a) {
    (void)a;
    // Aprovação pendente: a moldura fica acesa até alguém responder. Fim de tarefa: some.
    if (frame_kind == UI_ALERT_PENDING && D->pending_total > 0) frame_opa_cb(NULL, 200);
    else frame_hide();
}

static void frame_show(int kind) {
    uint32_t col = kind == UI_ALERT_PENDING ? C_WARN : kind == UI_ALERT_ERROR ? C_BAD
                 : kind == UI_ALERT_WARN ? (frame_lvl >= 2 ? C_BAD : C_WARN) : C_OK;
    lv_anim_del(frame, frame_opa_cb);
    frame_kind = kind;
    for (int i = 0; i < 4; i++) {
        lv_obj_set_style_bg_color(frame[i], lv_color_hex(col), 0);
        set_hidden(frame[i], false);
    }
    lv_anim_t a;
    lv_anim_init(&a);
    lv_anim_set_var(&a, frame);
    lv_anim_set_exec_cb(&a, frame_opa_cb);
    lv_anim_set_values(&a, 40, 255);
    lv_anim_set_time(&a, 450);
    lv_anim_set_playback_time(&a, 450);
    lv_anim_set_repeat_count(&a, kind == UI_ALERT_PENDING ? 5 : kind == UI_ALERT_WARN ? 2 : 3);
    lv_anim_set_ready_cb(&a, frame_end_cb);
    lv_anim_start(&a);
}

/* ---------- componentes ---------- */

static lv_obj_t *make_bar(lv_obj_t *parent, lv_coord_t x, lv_coord_t y, lv_coord_t w, lv_coord_t h) {
    lv_obj_t *b = lv_bar_create(parent);
    lv_obj_remove_style_all(b);
    lv_obj_set_pos(b, x, y);
    lv_obj_set_size(b, w, h);
    lv_bar_set_range(b, 0, 1000);
    lv_obj_set_style_bg_color(b, lv_color_hex(C_LINE), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(b, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_radius(b, LV_RADIUS_CIRCLE, LV_PART_MAIN);
    lv_obj_set_style_bg_color(b, lv_color_hex(C_ACC), LV_PART_INDICATOR);
    lv_obj_set_style_bg_opa(b, LV_OPA_COVER, LV_PART_INDICATOR);
    lv_obj_set_style_radius(b, LV_RADIUS_CIRCLE, LV_PART_INDICATOR);
    lv_obj_set_style_anim_time(b, BAR_ANIM_MS, LV_PART_MAIN);  // enche devagar quando o valor muda
    return b;
}

static void set_bar(lv_obj_t *b, int32_t v) {
    if (lv_bar_get_value(b) != v) lv_bar_set_value(b, v, LV_ANIM_ON);
}

/* ---------- níveis de aviso ---------- */

// Nível 0/1/2 de uma porcentagem, com histerese para não ficar trocando perto do limiar.
static int warn_level(float pct, int warn, int crit, int prev) {
    if (pct < 0) return 0;
    int l = pct >= crit ? 2 : pct >= warn ? 1 : 0;
    if (l < prev) {
        if (prev >= 2 && pct >= crit - WARN_HYST) l = 2;
        else if (pct >= warn - WARN_HYST) l = 1;
    }
    return l;
}
static uint32_t lvl_col(int l) { return l >= 2 ? C_BAD : l == 1 ? C_WARN : C_ACC; }
static int ctx_level_of(const MonRun *r) {
    for (int i = 0; i < ctxw_n; i++)
        if (r->id[0] ? !strcmp(ctxw[i].id, r->id) : !strcmp(ctxw[i].name, r->name)) return ctxw[i].lvl;
    return 0;
}

static void card_cb(lv_event_t *e);

static Card make_card(lv_obj_t *parent, lv_coord_t y, int idx) {
    Card c;
    memset(&c, 0, sizeof(c));
    c.box = card_box(parent, 20, y, 440, 58);
    lv_obj_add_flag(c.box, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_style_bg_color(c.box, lv_color_hex(C_LINE), LV_STATE_PRESSED);
    lv_obj_add_event_cb(c.box, card_cb, LV_EVENT_CLICKED, (void *)(intptr_t)idx);

    c.tile = box(c.box, 8, 8, 40, 40, C_TILE);
    lv_obj_set_style_radius(c.tile, 10, 0);
    lv_obj_clear_flag(c.tile, LV_OBJ_FLAG_CLICKABLE);
    c.icon = icon(c.tile, &font_icon_22, ICON_CODE, C_TXT, 0, 0);
    lv_obj_center(c.icon);
    lv_obj_clear_flag(box(c.box, 57, 12, 1, 34, C_LINE), LV_OBJ_FLAG_CLICKABLE);

    c.name = label(c.box, &font_ui_18b, C_TXT, 68, 5);
    lv_label_set_long_mode(c.name, LV_LABEL_LONG_DOT);
    lv_obj_set_width(c.name, 220);
    c.meta = label(c.box, &font_ui_14, C_DIM, 68, 32);
    lv_label_set_long_mode(c.meta, LV_LABEL_LONG_DOT);
    lv_obj_set_width(c.meta, 440 - 68 - 12);
    // O tempo (que muda todo segundo) fica num rótulo só dele: assim a LVGL redesenha só esse pedacinho,
    // e não a linha inteira dos três cartões (era o tranco de 30-40 ms a cada segundo).
    c.meta_t = label(c.box, &font_ui_14, C_DIM, 68, 32);
    c.status = label(c.box, &font_ui_14, C_OK, 440 - 14 - 130, 8);
    lv_obj_set_width(c.status, 130);
    lv_obj_set_style_text_align(c.status, LV_TEXT_ALIGN_RIGHT, 0);
    c.halo = box(c.box, 0, 13, 8, 8, C_OK);
    lv_obj_set_style_radius(c.halo, LV_RADIUS_CIRCLE, 0);
    lv_obj_clear_flag(c.halo, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_flag(c.halo, LV_OBJ_FLAG_HIDDEN);
    c.dot = box(c.box, 0, 13, 8, 8, C_OK);
    lv_obj_set_style_radius(c.dot, LV_RADIUS_CIRCLE, 0);
    lv_obj_clear_flag(c.dot, LV_OBJ_FLAG_CLICKABLE);  // o toque vai para o card

    // Selo discreto de contexto quase cheio, à direita da linha de baixo.
    c.chip = box(c.box, 0, 31, 10, 20, C_BAN_BG);
    lv_obj_set_style_radius(c.chip, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_border_width(c.chip, 1, 0);
    lv_obj_set_style_border_color(c.chip, lv_color_hex(C_BAN_LINE), 0);
    lv_obj_clear_flag(c.chip, LV_OBJ_FLAG_CLICKABLE);
    c.chip_lbl = label(c.chip, &font_ui_14, C_BAN_TXT, 9, 0);
    lv_obj_add_flag(c.chip, LV_OBJ_FLAG_HIDDEN);

    // Etiqueta da máquina, no começo da linha de baixo.
    c.mtag = box(c.box, 68, 31, 10, 20, C_TILE);
    lv_obj_set_style_radius(c.mtag, 6, 0);
    lv_obj_clear_flag(c.mtag, LV_OBJ_FLAG_CLICKABLE);
    c.mtag_lbl = label(c.mtag, &font_ui_14, C_TXT, 7, 1);
    lv_obj_add_flag(c.mtag, LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_flag(c.box, LV_OBJ_FLAG_HIDDEN);
    return c;
}

static const char *status_text(const char *status, uint32_t *col) {
    *col = C_DIM;
    if (!strcmp(status, "working")) { *col = C_OK; return "Em execução"; }
    if (!strcmp(status, "waiting")) { *col = C_WARN; return "Aguardando você"; }
    if (!strcmp(status, "background")) { *col = C_ACC; return "Em 2º plano"; }
    if (!strcmp(status, "error")) { *col = C_BAD; return "Erro"; }
    if (!strcmp(status, "ended")) return "Encerrada";
    return "Ocioso";
}

static const char *status_icon(const char *status) {
    if (!strcmp(status, "working")) return ICON_CODE;
    if (!strcmp(status, "waiting")) return ICON_BELL;
    if (!strcmp(status, "background")) return ICON_LAYERS;
    if (!strcmp(status, "error")) return ICON_ERROR;
    if (!strcmp(status, "ended")) return ICON_CHECK;
    return ICON_IDLE;
}

static void hide_card(Card *c) {
    card_pulse(c, false);
    set_hidden(c->box, true);
}

static uint32_t machine_col(int idx) { return MACHINE_COLORS[(idx < 0 ? 0 : idx) % MON_COLORS]; }
static uint32_t mach_col(const MonMachine *m) { return m->provider == MON_PROV_GPT ? C_GPT : machine_col(m->color); }
static const MonMachine *machine_of(const MonRun *r) {
    return r->machine >= 0 && r->machine < D->machine_count ? &D->machines[r->machine] : NULL;
}

// tag: mostra a etiqueta com o nome da máquina (na aba Execuções o cabeçalho já diz de quem é).
static void fill_card(Card *c, const MonRun *r, int64_t drift, bool tag) {
    uint32_t col;
    const char *st = status_text(r->status, &col);

    set_text(c->name, r->name);
    set_text(c->status, st);
    set_text_color(c->status, col);
    set_bg_color(c->dot, col, 0);
    set_bg_color(c->halo, col, 0);
    set_text(c->icon, status_icon(r->status));
    set_text_color(c->icon, col == C_DIM ? C_TXT : col);
    lv_point_t sz;
    lv_txt_get_size(&sz, st, &font_ui_14, 0, 0, LV_COORD_MAX, LV_TEXT_FLAG_NONE);
    if (lv_obj_get_x(c->dot) != 440 - 14 - sz.x - 14) lv_obj_set_x(c->dot, 440 - 14 - sz.x - 14);

    char meta[128] = "", t[24], tm[32] = "";
    size_t n = 0;
    if (r->project[0] && strcmp(r->project, r->name)) n += snprintf(meta + n, sizeof(meta) - n, "%s", r->project);
    if (r->model[0]) n += snprintf(meta + n, sizeof(meta) - n, "%s%s", n ? " · " : "", r->model);
    if (r->agents) n += snprintf(meta + n, sizeof(meta) - n, "%s%d agente%s", n ? " · " : "", r->agents, r->agents > 1 ? "s" : "");
    if (r->bg_n && n < sizeof(meta)) n += snprintf(meta + n, sizeof(meta) - n, "%s%d em 2º plano", n ? " · " : "", r->bg_n);
    if (r->elapsed_s >= 0) { fmt_dur(t, sizeof(t), r->elapsed_s + drift); snprintf(tm, sizeof(tm), "%s", t); }
    else if (r->idle_s >= 0) { fmt_dur(t, sizeof(t), r->idle_s + drift); snprintf(tm, sizeof(tm), "há %s", t); }
    if (tm[0] && n && n < sizeof(meta)) n += snprintf(meta + n, sizeof(meta) - n, " · ");
    set_text(c->meta, meta);
    set_text(c->meta_t, tm);

    // Etiqueta da máquina na ponta direita da linha de baixo; o texto da esquerda encolhe (com "...")
    // para caber. Nome longo da máquina também vira "..." (no máximo TAG_MAX_W).
    const MonMachine *mc = tag ? machine_of(r) : NULL;
    int lvl = strcmp(r->status, "ended") ? ctx_level_of(r) : 0;   // selo de contexto quase cheio
    const lv_coord_t mx = 68;   // onde começa o texto da linha de baixo
    lv_coord_t right = 440 - 12;   // limite direito do texto (etiqueta e selo ficam depois dele)
    if (mc) {
        uint32_t col = mach_col(mc);
        set_text(c->mtag_lbl, mc->name);
        set_text_color(c->mtag_lbl, col);
        lv_color_t bg = lv_color_mix(lv_color_hex(col), lv_color_hex(C_CARD), 48);
        if (lv_obj_get_style_bg_color(c->mtag, 0).full != bg.full) lv_obj_set_style_bg_color(c->mtag, bg, 0);
        lv_point_t ms;
        lv_txt_get_size(&ms, mc->name, &font_ui_14, 0, 0, LV_COORD_MAX, LV_TEXT_FLAG_NONE);
        lv_coord_t tw = (lv_coord_t)(ms.x + 14);
        lv_coord_t tmax = lvl ? 96 : 130;   // com o selo de contexto, a etiqueta cede espaço
        if (tw > tmax) tw = tmax;
        if (lv_obj_get_width(c->mtag) != tw) {
            lv_obj_set_width(c->mtag, tw);
            lv_label_set_long_mode(c->mtag_lbl, LV_LABEL_LONG_DOT);
            lv_obj_set_size(c->mtag_lbl, tw - 14, font_ui_14.line_height);
        }
        lv_coord_t tx = (lv_coord_t)(440 - 12 - tw);
        if (lv_obj_get_x(c->mtag) != tx) lv_obj_set_x(c->mtag, tx);
        right = (lv_coord_t)(tx - 8);
    }
    set_hidden(c->mtag, !mc);

    // Contexto quase cheio: selo com a porcentagem (laranja ou vermelho), a linha de baixo encolhe.
    lv_coord_t meta_w = (lv_coord_t)(right - mx);
    if (lvl) {
        char ct[24];
        snprintf(ct, sizeof(ct), "contexto %d%%", (int)(r->ctx_pct + 0.5f));
        set_text(c->chip_lbl, ct);
        set_text_color(c->chip_lbl, lvl >= 2 ? C_CRIT_TXT : C_BAN_TXT);
        set_bg_color(c->chip, lvl >= 2 ? C_CRIT_BG : C_BAN_BG, 0);
        uint32_t lc = lvl >= 2 ? C_CRIT_LINE : C_BAN_LINE;
        if (lv_obj_get_style_border_color(c->chip, 0).full != lv_color_hex(lc).full)
            lv_obj_set_style_border_color(c->chip, lv_color_hex(lc), 0);
        lv_point_t cs;
        lv_txt_get_size(&cs, ct, &font_ui_14, 0, 0, LV_COORD_MAX, LV_TEXT_FLAG_NONE);
        lv_coord_t cw = (lv_coord_t)(cs.x + 18), cx = (lv_coord_t)(right - cw);
        if (lv_obj_get_width(c->chip) != cw) lv_obj_set_width(c->chip, cw);
        if (lv_obj_get_x(c->chip) != cx) lv_obj_set_x(c->chip, cx);
        meta_w = (lv_coord_t)(cx - mx - 8);
    }
    set_hidden(c->chip, !lvl);
    // Texto fixo à esquerda, tempo logo depois. Se não couber, o texto fixo ganha "..." e o tempo
    // fica numa vaga de largura constante (para a linha não ser redesenhada a cada segundo).
    lv_point_t ps, ts, rs;
    lv_txt_get_size(&ps, meta, &font_ui_14, 0, 0, LV_COORD_MAX, LV_TEXT_FLAG_NONE);
    lv_txt_get_size(&ts, tm, &font_ui_14, 0, 0, LV_COORD_MAX, LV_TEXT_FLAG_NONE);
    lv_txt_get_size(&rs, "há 00h 00m", &font_ui_14, 0, 0, LV_COORD_MAX, LV_TEXT_FLAG_NONE);
    lv_coord_t pw = (lv_coord_t)(ps.x + 1);
    if (pw + ts.x > meta_w) pw = (lv_coord_t)(meta_w - (rs.x > ts.x ? rs.x : ts.x));
    if (pw < 0) pw = 0;
    if (lv_obj_get_width(c->meta) != pw) lv_obj_set_width(c->meta, pw);
    if (lv_obj_get_x(c->meta_t) != mx + pw) lv_obj_set_x(c->meta_t, (lv_coord_t)(mx + pw));
    set_hidden(c->box, false);
    card_pulse(c, !strcmp(r->status, "working"));
}

/* ---------- aba Consumo ---------- */

// Gráfico de barras desenhado com objetos simples (sem lv_chart): poucas áreas para redesenhar.
#define CS_X       14          // área do gráfico dentro do cartão
#define CS_W       412
#define CS_TOP     46          // topo da barra de 100%
#define CS_H       104         // altura da barra de 100%
#define CS_BASE    (CS_TOP + CS_H)
#define CS_ANIM_MS 650
#define C_BAR_DIM  0x7a4636    // barras dos outros dias/horas (coral apagado)
#define C_BAR_RED  0x9a4136    // acima do aviso, fora de hoje (vermelho apagado)

static lv_obj_t *cs_panel, *cs_seg_ind, *cs_seg_lbl[2], *cs_cost[2], *cs_title, *cs_card;
static lv_obj_t *cs_bars[24], *cs_vals[7], *cs_xl[7], *cs_thr, *cs_legend, *cs_empty, *cs_empty_sub;
static lv_obj_t *cs_wk_bar, *cs_wk_pct, *cs_base;
static lv_point_t cs_thr_pts[2];
static int cs_mode = 1;          // 0 = Hoje (por hora), 1 = Semana (por dia)
static int cs_n = 0;             // barras em uso no modo atual
static int16_t cs_target[24];    // altura final de cada barra
static int8_t cs_shown[24];      // valor desenhado (para só animar o que mudou)
static int cs_shown_mode = -1;
static uint32_t cs_extra_delay = 0;   // ao abrir a aba deslizando, as barras esperam o fim do deslize
static const char *WEEKDAYS[7] = {"Dom", "Seg", "Ter", "Qua", "Qui", "Sex", "Sáb"};

static void cs_bar_cb(void *o, int32_t v) {
    lv_obj_t *b = (lv_obj_t *)o;
    lv_obj_set_height(b, (lv_coord_t)v);
    lv_obj_set_y(b, (lv_coord_t)(CS_BASE - v));
    lv_obj_t *lbl = (lv_obj_t *)lv_obj_get_user_data(b);
    if (lbl) lv_obj_set_y(lbl, (lv_coord_t)(CS_BASE - v - 19));
}

static void cs_money(char *out, size_t n, float v) {
    if (v >= 1000) snprintf(out, n, "US$ %.0f", (double)v);
    else snprintf(out, n, "US$ %.2f", (double)v);
}

// Desenha a aba. from_zero: barras crescem do zero (ao abrir a aba ou trocar Hoje/Semana).
static void cs_render(bool from_zero) {
    if (!cs_panel) return;
    const MonHist *H = &D->hist;
    char buf[48];
    bool visible = !lv_obj_has_flag(cs_panel, LV_OBJ_FLAG_HIDDEN);

    // Custos
    cs_money(buf, sizeof(buf), H->has ? H->today : 0);
    set_text(cs_cost[0], H->has ? buf : "--");
    cs_money(buf, sizeof(buf), H->has ? H->week : 0);
    set_text(cs_cost[1], H->has ? buf : "--");

    // Limite semanal atual (barra fina embaixo)
    const MonWindow *w = &D->week;
    int64_t now = now_s();
    bool wexp = w->present && (w->expired || (w->resets_at && w->resets_at <= now));
    float wp = !w->present || wexp ? 0 : w->pct;
    if (wp > 100) wp = 100;
    set_bar(cs_wk_bar, (int32_t)(wp * 10));
    set_bg_color(cs_wk_bar, lvl_col(lim_lvl[1]), LV_PART_INDICATOR);
    if (w->present) snprintf(buf, sizeof(buf), "%d%%", (int)(wp + 0.5f)); else snprintf(buf, sizeof(buf), "--");
    set_text(cs_wk_pct, buf);
    set_text_color(cs_wk_pct, lim_lvl[1] >= 2 ? C_CRIT_TXT : lim_lvl[1] ? C_BAN_TXT : C_TXT);

    // Dados do modo atual
    bool week = cs_mode == 1;
    int n = week ? 7 : 24;
    const int8_t *vals = week ? H->day : H->hour;
    int hi = week ? 6 : (H->hr >= 0 ? H->hr : -1);   // barra destacada (hoje / hora atual)
    int peak = -1;
    for (int i = 0; i < n; i++) if (vals[i] >= 0 && (peak < 0 || vals[i] > vals[peak])) peak = i;
    bool empty = !H->has || peak < 0;

    set_text(cs_title, week ? "Pico do limite de 5 horas por dia" : "Limite de 5 horas ao longo de hoje");
    set_hidden(cs_empty, !empty);
    if (empty) {
        set_text(cs_empty_sub, !H->has ? "O gráfico aparece conforme o Claude Code\nfor usado. Os dados ficam no seu PC."
                                       : week ? "Ainda sem leituras do limite nesta semana."
                                              : "Ainda sem leituras do limite hoje.");
    }
    set_hidden(cs_thr, empty);
    set_hidden(cs_legend, empty);
    set_hidden(cs_base, empty);

    bool mode_changed = cs_shown_mode != cs_mode;
    lv_coord_t slot = week ? CS_W / 7 : CS_W / 24;
    lv_coord_t bw = week ? 30 : 11;
    lv_coord_t x0 = CS_X + (CS_W - slot * n) / 2;
    for (int i = 0; i < 24; i++) {
        lv_obj_t *b = cs_bars[i];
        if (i >= n || empty) { lv_anim_del(b, cs_bar_cb); set_hidden(b, true); cs_shown[i] = -2; continue; }
        int v = vals[i];
        lv_obj_t *lbl = week ? cs_vals[i] : (i == peak ? cs_vals[0] : NULL);
        lv_obj_set_x(b, x0 + i * slot + (slot - bw) / 2);
        lv_obj_set_width(b, bw);
        lv_obj_set_user_data(b, lbl);
        uint32_t col = v < 0 ? C_LINE
                     : v >= WARN_LIMIT_PCT ? (i == hi ? C_BAD : C_BAR_RED)
                     : (i == hi ? C_ACC : C_BAR_DIM);
        set_bg_color(b, col, 0);
        int16_t h = v < 0 ? 3 : (int16_t)(3 + (CS_H - 3) * (v > 100 ? 100 : v) / 100);
        cs_target[i] = h;
        set_hidden(b, false);
        if (lbl) {
            lv_obj_set_x(lbl, x0 + i * slot + slot / 2 - 30);
            if (v >= 0) snprintf(buf, sizeof(buf), "%d%%", v); else buf[0] = 0;
            set_text(lbl, buf);
            set_text_color(lbl, v >= WARN_LIMIT_PCT ? C_CRIT_TXT : i == hi ? C_TXT : C_DIM);
            set_hidden(lbl, v < 0);
            lv_obj_set_y(lbl, (lv_coord_t)(CS_BASE - lv_obj_get_height(b) - 19));   // a animação, se houver, corrige
        }
        bool changed = from_zero || mode_changed || cs_shown[i] != v;
        cs_shown[i] = (int8_t)v;
        if (!changed) continue;
        lv_anim_del(b, cs_bar_cb);
        int32_t start = (from_zero || mode_changed) ? 0 : lv_obj_get_height(b);
        if (!visible) { cs_bar_cb(b, h); continue; }   // aba escondida: sem animação (ela anima ao abrir)
        cs_bar_cb(b, start);
        lv_anim_t a;
        lv_anim_init(&a);
        lv_anim_set_var(&a, b);
        lv_anim_set_exec_cb(&a, cs_bar_cb);
        lv_anim_set_values(&a, start, h);
        lv_anim_set_time(&a, CS_ANIM_MS);
        lv_anim_set_delay(&a, cs_extra_delay + ((from_zero || mode_changed) ? (week ? i * 35 : i * 10) : 0));
        lv_anim_set_path_cb(&a, lv_anim_path_ease_out);
        lv_anim_start(&a);
    }
    // Rótulos que não estão presos a uma barra
    for (int i = 0; i < 7; i++) {
        bool used = !empty && (week ? i < n : (i == 0 && peak >= 0));
        if (!used) set_hidden(cs_vals[i], true);
    }
    if (!week && !empty && peak >= 0) set_hidden(cs_vals[0], false);

    // Eixo x: dias da semana ou horas (0h, 6h, 12h, 18h, 23h)
    static const int HOUR_MARKS[5] = {0, 6, 12, 18, 23};
    for (int i = 0; i < 7; i++) {
        lv_obj_t *l = cs_xl[i];
        if (empty || (!week && i >= 5)) { set_hidden(l, true); continue; }
        set_hidden(l, false);
        int idx = week ? i : HOUR_MARKS[i];
        if (week) {
            if (i == 6) snprintf(buf, sizeof(buf), "Hoje");
            else snprintf(buf, sizeof(buf), "%s", H->wd >= 0 ? WEEKDAYS[((H->wd - 6 + i) % 7 + 7) % 7] : "");
        } else snprintf(buf, sizeof(buf), "%dh", idx);
        set_text(l, buf);
        lv_obj_set_x(l, x0 + idx * slot + slot / 2 - 30);
        set_text_color(l, idx == hi ? C_TXT : C_DIM);
    }
    cs_shown_mode = cs_mode;
}

static void cs_seg_paint(bool animate) {
    lv_coord_t x = 3 + cs_mode * 82;
    lv_anim_del(cs_seg_ind, anim_x_cb);
    if (animate) {
        lv_anim_t a;
        lv_anim_init(&a);
        lv_anim_set_var(&a, cs_seg_ind);
        lv_anim_set_exec_cb(&a, anim_x_cb);
        lv_anim_set_values(&a, lv_obj_get_x(cs_seg_ind), x);
        lv_anim_set_time(&a, 200);
        lv_anim_set_path_cb(&a, lv_anim_path_ease_out);
        lv_anim_start(&a);
    } else lv_obj_set_x(cs_seg_ind, x);
    for (int i = 0; i < 2; i++) set_text_color(cs_seg_lbl[i], i == cs_mode ? C_TXT : C_DIM);
}

static void cs_seg_cb(lv_event_t *e) {
    int m = (int)(intptr_t)lv_event_get_user_data(e);
    if (m == cs_mode) return;
    cs_mode = m;
    cs_seg_paint(true);
    cs_render(true);
}

static void make_consumo(lv_obj_t *p) {
    cs_panel = p;
    lv_label_set_text(label(p, &font_ui_18b, C_TXT, 20, 9), "Consumo");

    // Seletor em pílula: Hoje | Semana
    lv_obj_t *seg = card_box(p, 460 - 170, 2, 170, 38);
    lv_obj_set_style_radius(seg, LV_RADIUS_CIRCLE, 0);
    cs_seg_ind = box(seg, 3, 3, 82, 30, C_TAB_ON);
    lv_obj_set_style_radius(cs_seg_ind, LV_RADIUS_CIRCLE, 0);
    lv_obj_clear_flag(cs_seg_ind, LV_OBJ_FLAG_CLICKABLE);
    const char *names[2] = {"Hoje", "Semana"};
    for (int i = 0; i < 2; i++) {
        lv_obj_t *b = box(seg, 3 + i * 82, 0, 82, 36, C_BG);
        lv_obj_set_style_bg_opa(b, LV_OPA_TRANSP, 0);
        lv_obj_add_flag(b, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_set_ext_click_area(b, 8);
        lv_obj_add_event_cb(b, cs_seg_cb, LV_EVENT_CLICKED, (void *)(intptr_t)i);
        cs_seg_lbl[i] = label(b, &font_ui_14, C_DIM, 0, 0);
        lv_label_set_text(cs_seg_lbl[i], names[i]);
        lv_obj_center(cs_seg_lbl[i]);
    }

    // Custos (o Claude Code calcula pelo preço da API: com assinatura é só uma estimativa)
    const char *ctitles[2] = {"Custo hoje", "Custo 7 dias"};
    for (int i = 0; i < 2; i++) {
        lv_obj_t *c = card_box(p, 20 + i * 226, 48, 214, 66);
        lv_label_set_text(label(c, &font_ui_14, C_DIM, 14, 8), ctitles[i]);
        lv_obj_t *est = label(c, &font_ui_14, C_DIM, 214 - 14 - 90, 8);
        lv_obj_set_width(est, 90);
        lv_obj_set_style_text_align(est, LV_TEXT_ALIGN_RIGHT, 0);
        lv_label_set_text(est, "estimado");
        lv_obj_set_style_text_opa(est, LV_OPA_70, 0);
        cs_cost[i] = label(c, &font_ui_26b, C_TXT, 14, 28);
    }

    // Gráfico
    cs_card = card_box(p, 20, 122, 440, 192);
    lv_obj_t *c = cs_card;
    cs_title = label(c, &font_ui_14, C_DIM, 14, 8);
    cs_legend = label(c, &font_ui_14, C_WARN, 440 - 14 - 120, 8);
    lv_obj_set_width(cs_legend, 120);
    lv_obj_set_style_text_align(cs_legend, LV_TEXT_ALIGN_RIGHT, 0);
    { char t[24]; snprintf(t, sizeof(t), "- - aviso %d%%", WARN_LIMIT_PCT); lv_label_set_text(cs_legend, t); }
    lv_obj_set_style_text_opa(cs_legend, LV_OPA_80, 0);
    cs_base = box(c, CS_X, CS_BASE, CS_W, 1, C_LINE);   // linha de base
    for (int i = 0; i < 24; i++) {
        lv_obj_t *b = cs_bars[i] = box(c, CS_X, CS_BASE - 3, 10, 3, C_BAR_DIM);
        lv_obj_set_style_radius(b, 4, 0);
        lv_obj_clear_flag(b, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_set_user_data(b, NULL);
        cs_shown[i] = -2;
    }
    for (int i = 0; i < 7; i++) {
        cs_vals[i] = label(c, &font_ui_14, C_DIM, 0, CS_BASE - 22);
        lv_obj_set_width(cs_vals[i], 60);
        lv_obj_set_style_text_align(cs_vals[i], LV_TEXT_ALIGN_CENTER, 0);
        cs_xl[i] = label(c, &font_ui_14, C_DIM, 0, CS_BASE + 8);
        lv_obj_set_width(cs_xl[i], 60);
        lv_obj_set_style_text_align(cs_xl[i], LV_TEXT_ALIGN_CENTER, 0);
    }
    // Linha tracejada do aviso (mesma constante dos avisos de limite)
    lv_coord_t ty = CS_BASE - 3 - (CS_H - 3) * WARN_LIMIT_PCT / 100;
    cs_thr_pts[0].x = CS_X; cs_thr_pts[0].y = ty;
    cs_thr_pts[1].x = CS_X + CS_W; cs_thr_pts[1].y = ty;
    cs_thr = lv_line_create(c);
    lv_line_set_points(cs_thr, cs_thr_pts, 2);
    lv_obj_set_style_line_color(cs_thr, lv_color_hex(C_WARN), 0);
    lv_obj_set_style_line_width(cs_thr, 2, 0);
    lv_obj_set_style_line_dash_width(cs_thr, 6, 0);
    lv_obj_set_style_line_dash_gap(cs_thr, 6, 0);
    lv_obj_set_style_line_opa(cs_thr, LV_OPA_70, 0);
    lv_obj_clear_flag(cs_thr, LV_OBJ_FLAG_CLICKABLE);

    // Sem histórico ainda
    cs_empty = lv_obj_create(c);
    lv_obj_remove_style_all(cs_empty);
    lv_obj_set_size(cs_empty, 420, 150);
    lv_obj_set_pos(cs_empty, 10, 34);
    lv_obj_clear_flag(cs_empty, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_t *ei = icon(cs_empty, &font_icon_28, ICON_CHART, C_ACC, 0, 8);
    lv_obj_align(ei, LV_ALIGN_TOP_MID, 0, 8);
    lv_obj_t *et = label(cs_empty, &font_ui_18, C_TXT, 0, 0);
    lv_label_set_text(et, "Coletando dados");
    lv_obj_align(et, LV_ALIGN_TOP_MID, 0, 48);
    cs_empty_sub = label(cs_empty, &font_ui_14, C_DIM, 0, 78);
    lv_obj_set_width(cs_empty_sub, 420);
    lv_obj_set_style_text_align(cs_empty_sub, LV_TEXT_ALIGN_CENTER, 0);

    // Limite semanal atual
    lv_label_set_text(label(p, &font_ui_14, C_DIM, 22, 324), "Limite semanal agora");
    cs_wk_bar = make_bar(p, 190, 330, 210, 6);
    cs_wk_pct = label(p, &font_ui_14, C_TXT, 404, 324);
    lv_obj_set_width(cs_wk_pct, 56);
    lv_obj_set_style_text_align(cs_wk_pct, LV_TEXT_ALIGN_RIGHT, 0);

    cs_seg_paint(false);
}

/* ---------- navegação ---------- */

static void tab_style(int i, bool on) {
    set_text_color(tab_icons[i], on ? C_TXT : C_DIM);
    set_text_color(tab_lbls[i], on ? C_TXT : C_DIM);
}

/* Deslize das abas com "fotos".
   Redesenhar a aba inteira (cartões arredondados, textos, ícones) custa até ~90 ms por quadro nesta placa,
   e o deslize saía com 3 ou 4 quadros. Em vez disso: a aba que sai é copiada da própria tela (grab_cb,
   ~5 ms) ou fotografada, a que entra é fotografada uma vez (lv_snapshot), e o deslize move só as duas
   imagens, que a LVGL copia linha a linha. No fim as abas de verdade voltam no lugar das imagens. */
#define TAB_SNAPSHOT 1          // 0 = desliza as abas de verdade (como antes)

static ui_grab_cb_t grab_cb = NULL;
void ui_set_grab_cb(ui_grab_cb_t cb) { grab_cb = cb; }

static lv_color_t *snap_buf[2];
static lv_img_dsc_t snap_dsc[2];
static lv_obj_t *snap_img[2];
static int snap_show = -1;       // aba que aparece quando o deslize termina
static int snap_runs = 0;        // imagens ainda deslizando

static void snap_end(void) {
    for (int i = 0; i < 2; i++) if (snap_img[i]) { lv_anim_del(snap_img[i], anim_x_cb); set_hidden(snap_img[i], true); }
    if (snap_show >= 0) {
        lv_obj_set_x(panels[snap_show], 0);
        set_hidden(panels[snap_show], false);
    }
    snap_show = -1;
    snap_runs = 0;
}

static void snap_ready_cb(lv_anim_t *a) {
    (void)a;
    if (--snap_runs <= 0) snap_end();
}

// Foto da aba p em snap_buf[k] (fundo pintado com C_BG, como na tela). false = sem memória ou tamanho inesperado.
static bool snap_take(int k, lv_obj_t *p, bool from_screen) {
    const uint32_t size = W * PANEL_H * sizeof(lv_color_t);
    if (!snap_buf[k]) {
        snap_buf[k] = (lv_color_t *)lv_mem_alloc(size);   // na placa vai para a PSRAM (lv_mem_split.c)
        if (!snap_buf[k]) return false;
    }
    lv_img_dsc_t *d = &snap_dsc[k];
    if (from_screen && grab_cb && grab_cb(0, PANEL_Y, W, PANEL_H, snap_buf[k])) {
        memset(d, 0, sizeof(*d));
        d->header.cf = LV_IMG_CF_TRUE_COLOR;
        d->header.w = W;
        d->header.h = PANEL_H;
        d->data_size = size;
        d->data = (const uint8_t *)snap_buf[k];
        return true;
    }
    if (lv_snapshot_buf_size_needed(p, LV_IMG_CF_TRUE_COLOR) != size) return false;
    lv_obj_set_style_bg_opa(p, LV_OPA_COVER, 0);           // a aba é transparente; na foto, o fundo da tela
    lv_res_t r = lv_snapshot_take_to_buf(p, LV_IMG_CF_TRUE_COLOR, d, snap_buf[k], size);
    lv_obj_set_style_bg_opa(p, LV_OPA_TRANSP, 0);
    return r == LV_RES_OK;
}

static void snap_slide(int k, int32_t from, int32_t to) {
    lv_obj_t *o = snap_img[k];
    lv_img_set_src(o, &snap_dsc[k]);
    lv_img_cache_invalidate_src(&snap_dsc[k]);
    lv_obj_set_x(o, (lv_coord_t)from);
    set_hidden(o, false);
    lv_anim_t a;
    lv_anim_init(&a);
    lv_anim_set_var(&a, o);
    lv_anim_set_exec_cb(&a, anim_x_cb);
    lv_anim_set_values(&a, from, to);
    lv_anim_set_time(&a, SLIDE_MS);
    lv_anim_set_path_cb(&a, lv_anim_path_ease_out);
    lv_anim_set_ready_cb(&a, snap_ready_cb);
    lv_anim_start(&a);
    snap_runs++;
}

// Tenta deslizar com fotos; false = usa o deslize normal.
static bool snap_switch(int from_tab, int to_tab, int dir) {
#if TAB_SNAPSHOT
    if (snap_show >= 0) snap_end();                        // outro toque no meio do deslize: termina o anterior
    lv_obj_t *out = panels[from_tab], *in = panels[to_tab];
    if (lv_obj_get_x(out) != 0 || lv_obj_has_flag(out, LV_OBJ_FLAG_HIDDEN)) return false;
    if (!snap_img[0]) {
        lv_obj_t *scr = lv_obj_get_parent(out);
        for (int i = 0; i < 2; i++) {
            snap_img[i] = lv_img_create(scr);
            lv_obj_set_pos(snap_img[i], 0, PANEL_Y);
            lv_obj_clear_flag(snap_img[i], (lv_obj_flag_t)(LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE));
            lv_obj_add_flag(snap_img[i], LV_OBJ_FLAG_HIDDEN);
        }
    }
    // As imagens ficam na mesma altura das abas (abaixo de faixas, moldura de alerta e telas por cima).
    for (int i = 0; i < 2; i++) lv_obj_move_to_index(snap_img[i], lv_obj_get_index(panels[0]));
    lv_obj_set_x(in, 0);
    lv_obj_update_layout(in);
    if (!snap_take(0, out, true) || !snap_take(1, in, false)) { set_hidden(in, true); return false; }
    set_hidden(out, true);
    set_hidden(in, true);
    snap_show = to_tab;
    snap_slide(0, 0, -dir * W);
    snap_slide(1, dir * W, 0);
    return true;
#else
    (void)from_tab; (void)to_tab; (void)dir;
    return false;
#endif
}

static void switch_tab(int idx) {
    if (idx < 0 || idx > 2 || idx == cur_tab) return;
    int dir = idx > cur_tab ? 1 : -1;
    if (snap_show >= 0) snap_end();
    for (int i = 0; i < 3; i++) {
        if (i == idx || i == cur_tab) continue;
        lv_anim_del(panels[i], anim_x_cb);
        set_hidden(panels[i], true);
    }
    // Consumo: as barras voltam a zero antes da foto e crescem depois do deslize.
    lv_anim_del(panels[idx], anim_x_cb);
    lv_obj_set_x(panels[idx], (lv_coord_t)(dir * W));        // fora da tela, mas visível para a LVGL
    set_hidden(panels[idx], false);
    cs_extra_delay = SLIDE_MS;
    if (idx == 2) cs_render(true);
    cs_extra_delay = 0;
    if (!snap_switch(cur_tab, idx, dir)) {
        slide(panels[cur_tab], lv_obj_get_x(panels[cur_tab]), -dir * W, true);
        slide(panels[idx], dir * W, 0, false);
    }

    lv_anim_t a;
    lv_anim_del(tab_ind, anim_x_cb);
    lv_anim_init(&a);
    lv_anim_set_var(&a, tab_ind);
    lv_anim_set_exec_cb(&a, anim_x_cb);
    lv_anim_set_values(&a, lv_obj_get_x(tab_ind), 3 + idx * TAB_W);
    lv_anim_set_time(&a, SLIDE_MS);
    lv_anim_set_path_cb(&a, lv_anim_path_ease_out);
    lv_anim_start(&a);

    tab_style(cur_tab, false);
    tab_style(idx, true);
    // Divisórias só entre abas apagadas.
    set_hidden(tab_divs[0], idx == 0 || idx == 1);
    set_hidden(tab_divs[1], idx == 1 || idx == 2);
    cur_tab = idx;
}

static void tab_cb(lv_event_t *e) {
    switch_tab((int)(intptr_t)lv_event_get_user_data(e));
}

static void badge_cb(lv_event_t *e) {
    (void)e;
    if (refresh_cb) refresh_cb();
}

/* ---------- tela de detalhes ---------- */

static void fmt_tokens(char *out, size_t n, long v) {
    char t[24];
    fmt_int(t, sizeof(t), v);
    snprintf(out, n, "%s", t);
}

// Acrescenta texto com separador " · ".
static void add_part(char *buf, size_t n, size_t *len, const char *txt) {
    if (*len >= n - 1 || !txt[0]) return;
    int w = snprintf(buf + *len, n - *len, "%s%s", *len ? " · " : "", txt);
    if (w > 0) *len += (size_t)w;
    if (*len > n - 1) *len = n - 1;
}

static void set_row(int i, const char *txt, uint32_t col) {
    set_hidden(dv_rows[i], !txt || !txt[0]);
    if (!txt || !txt[0]) return;
    set_text(dv_vals[i], txt);
    set_text_color(dv_vals[i], col);
}

static const MonRun *find_run(const char *id, const char *name) {
    for (int i = 0; i < D->run_count; i++) {
        const MonRun *r = &D->runs[i];
        if (id[0] ? !strcmp(r->id, id) : !strcmp(r->name, name)) return r;
    }
    return NULL;
}

static void render_detail(int64_t now) {
    if (!dv_open) return;
    const MonRun *cur = find_run(dv_run.id, dv_run.name);
    if (cur) {
        if (memcmp(cur, &dv_run, sizeof(dv_run)) || dv_base != D->server_now) { dv_run = *cur; dv_base = D->server_now; }
        dv_gone = false;
        const MonMachine *mc = machine_of(cur);
        snprintf(dv_mach, sizeof(dv_mach), "%s", mc ? mc->name : "");
    } else {
        dv_gone = true;
    }
    const MonRun *r = &dv_run;
    int64_t drift = now - dv_base;
    char buf[192], t[32], u[64];
    size_t n;

    set_text(dv_title, r->name[0] ? r->name : "Claude Code");

    uint32_t col;
    const char *st = status_text(r->status, &col);
    n = 0; buf[0] = 0;
    if (dv_gone) { col = C_DIM; add_part(buf, sizeof(buf), &n, "Saiu da lista (sem sinal ou encerrada)"); }
    else {
        add_part(buf, sizeof(buf), &n, st);
        if (r->elapsed_s >= 0) { fmt_dur(t, sizeof(t), r->elapsed_s + drift); add_part(buf, sizeof(buf), &n, t); }
        else if (r->idle_s >= 0) { fmt_dur(t, sizeof(t), r->idle_s + drift); snprintf(u, sizeof(u), "último sinal há %s", t); add_part(buf, sizeof(buf), &n, u); }
    }
    if (dv_mach[0]) add_part(buf, sizeof(buf), &n, dv_mach);
    if (r->project[0] && strcmp(r->project, r->name)) add_part(buf, sizeof(buf), &n, r->project);
    set_text(dv_status, buf);
    set_text_color(dv_status, col);
    set_bg_color(dv_dot, col, 0);

    // Janela de contexto
    float pct = r->ctx_pct;
    if (pct > 100) pct = 100;
    int32_t bar = pct < 0 ? 0 : (int32_t)(pct * 10);
    if (lv_bar_get_value(dv_ctx_bar) != bar) lv_bar_set_value(dv_ctx_bar, bar, LV_ANIM_ON);
    int clvl = (dv_gone || !strcmp(r->status, "ended")) ? 0 : ctx_level_of(r);
    set_bg_color(dv_ctx_bar, lvl_col(clvl), LV_PART_INDICATOR);
    if (pct >= 0) snprintf(buf, sizeof(buf), "%d%%", (int)(pct + 0.5f)); else snprintf(buf, sizeof(buf), "--");
    set_text(dv_ctx_pct, buf);
    set_text_color(dv_ctx_pct, clvl >= 2 ? C_CRIT_TXT : clvl ? C_BAN_TXT : C_TXT);
    {
        lv_obj_t *card = lv_obj_get_parent(dv_ctx_bar);
        lv_color_t bc = lv_color_hex(clvl >= 2 ? C_CRIT_LINE : clvl ? C_BAN_LINE : C_LINE);
        if (lv_obj_get_style_border_color(card, 0).full != bc.full) lv_obj_set_style_border_color(card, bc, 0);
    }
    n = 0; buf[0] = 0;
    if (clvl >= 2) add_part(buf, sizeof(buf), &n, "Cheio: vai compactar logo");
    else if (clvl) add_part(buf, sizeof(buf), &n, "Quase cheio: considere /compact");
    if (r->in_tok >= 0) { fmt_tokens(t, sizeof(t), r->in_tok); snprintf(u, sizeof(u), "%s tokens em uso", t); add_part(buf, sizeof(buf), &n, u); }
    if (r->ctx_size > 0) { fmt_tokens(t, sizeof(t), r->ctx_size); snprintf(u, sizeof(u), "janela de %s", t); add_part(buf, sizeof(buf), &n, u); }
    if (!n) snprintf(buf, sizeof(buf), "%s", r->id[0] ? "aparece na próxima resposta do Claude nesta sessão"
                                                      : "dados de antes da atualização; aguardando o Claude Code");
    set_text(dv_ctx_sub, buf);
    set_text_color(dv_ctx_sub, clvl >= 2 ? C_CRIT_TXT : clvl ? C_BAN_TXT : C_DIM);

    // Linhas de detalhe (somem quando não há dado)
    set_row(R_PEND, r->msg, C_WARN);

    n = 0; buf[0] = 0;
    add_part(buf, sizeof(buf), &n, r->bg);
    if (r->crons) { snprintf(u, sizeof(u), "%d agendamento%s", r->crons, r->crons > 1 ? "s" : ""); add_part(buf, sizeof(buf), &n, u); }
    set_row(R_BG, buf, C_TXT);

    n = 0; buf[0] = 0;
    add_part(buf, sizeof(buf), &n, r->model);
    if (r->effort[0]) { snprintf(u, sizeof(u), "esforço %s", r->effort); add_part(buf, sizeof(buf), &n, u); }
    if (r->think == 1) add_part(buf, sizeof(buf), &n, "raciocínio");
    if (r->fast) add_part(buf, sizeof(buf), &n, "fast");
    set_row(R_MODEL, buf, C_TXT);

    if (r->agents) { snprintf(buf, sizeof(buf), r->types[0] ? "%d · %s" : "%d", r->agents, r->types); set_row(R_AGENTS, buf, C_TXT); }
    else set_row(R_AGENTS, NULL, C_TXT);

    if (r->tool[0]) {
        if (r->tool_ago_s >= 0) { fmt_dur(t, sizeof(t), r->tool_ago_s + drift); snprintf(buf, sizeof(buf), "%s · há %s", r->tool, t); }
        else snprintf(buf, sizeof(buf), "%s", r->tool);
        set_row(R_TOOL, buf, C_TXT);
    } else set_row(R_TOOL, NULL, C_TXT);

    if (r->out_tok >= 0) { fmt_tokens(t, sizeof(t), r->out_tok); snprintf(buf, sizeof(buf), "%s tokens na última resposta", t); set_row(R_OUT, buf, C_TXT); }
    else set_row(R_OUT, NULL, C_TXT);

    n = 0; buf[0] = 0;
    if (r->cache_read >= 0) { fmt_tokens(t, sizeof(t), r->cache_read); snprintf(u, sizeof(u), "%s tokens lidos", t); add_part(buf, sizeof(buf), &n, u); }
    if (r->cache_hit >= 0) { snprintf(u, sizeof(u), "%d%% de acerto", r->cache_hit); add_part(buf, sizeof(buf), &n, u); }
    set_row(R_CACHE, buf, C_TXT);

    if (r->cost >= 0) { snprintf(buf, sizeof(buf), "US$ %.2f (estimado)", (double)r->cost); char *c = strchr(buf, '.'); if (c) *c = ','; set_row(R_COST, buf, C_TXT); }
    else set_row(R_COST, NULL, C_TXT);

    n = 0; buf[0] = 0;
    if (r->dur_s >= 0) { fmt_dur(t, sizeof(t), r->dur_s); snprintf(u, sizeof(u), "sessão %s", t); add_part(buf, sizeof(buf), &n, u); }
    else if (r->age_s >= 0) { fmt_dur(t, sizeof(t), r->age_s + drift); snprintf(u, sizeof(u), "vista há %s", t); add_part(buf, sizeof(buf), &n, u); }
    if (r->api_s >= 0) { fmt_dur(t, sizeof(t), r->api_s); snprintf(u, sizeof(u), "API %s", t); add_part(buf, sizeof(buf), &n, u); }
    set_row(R_TIME, buf, C_TXT);

    if (r->add >= 0 || r->del >= 0) {
        fmt_int(t, sizeof(t), r->add < 0 ? 0 : r->add);
        fmt_int(u, sizeof(u), r->del < 0 ? 0 : r->del);
        snprintf(buf, sizeof(buf), "+%s / -%s", t, u);
        set_row(R_LINES, buf, C_TXT);
    } else set_row(R_LINES, NULL, C_TXT);

    n = 0; buf[0] = 0;
    if (r->prompts) { snprintf(u, sizeof(u), "%d pedido%s", r->prompts, r->prompts > 1 ? "s" : ""); add_part(buf, sizeof(buf), &n, u); }
    if (r->tools) { snprintf(u, sizeof(u), "%d ferramenta%s", r->tools, r->tools > 1 ? "s" : ""); add_part(buf, sizeof(buf), &n, u); }
    set_row(R_ACT, buf, C_TXT);

    set_row(R_MODE, r->mode, C_TXT);

    if (r->repo[0]) {
        if (r->pr > 0) snprintf(buf, sizeof(buf), "%s · PR #%d", r->repo, r->pr); else snprintf(buf, sizeof(buf), "%s", r->repo);
        set_row(R_REPO, buf, C_TXT);
    } else set_row(R_REPO, NULL, C_TXT);
    set_row(R_BRANCH, r->branch, C_TXT);
    set_row(R_AGENT, r->agent, C_TXT);

    n = 0; buf[0] = 0;
    add_part(buf, sizeof(buf), &n, r->id);
    if (r->ver[0]) { snprintf(u, sizeof(u), "v%s", r->ver); add_part(buf, sizeof(buf), &n, u); }
    set_row(R_SESS, buf, C_DIM);
}

static void open_detail(const MonRun *r) {
    dv_run = *r;
    dv_mach[0] = 0;
    dv_base = D->server_now;
    dv_gone = false;
    dv_open = true;
    lv_obj_scroll_to_y(dv_body, 0, LV_ANIM_OFF);
    render_detail(now_s());
    slide(dv_scr, W, 0, false);
}

static void close_detail(void) {
    if (!dv_open) return;
    dv_open = false;
    slide(dv_scr, lv_obj_get_x(dv_scr), W, true);
}

static void back_cb(lv_event_t *e) {
    (void)e;
    close_detail();
}

static void card_cb(lv_event_t *e) {
    intptr_t idx = (intptr_t)lv_event_get_user_data(e);
    if (idx >= 0 && idx < D->run_count) open_detail(&D->runs[idx]);
}

// Arrastar para o lado troca de aba; na tela de detalhes, arrastar para a direita volta.
static void gesture_cb(lv_event_t *e) {
    (void)e;
    lv_indev_t *in = lv_indev_get_act();
    if (!in) return;
    lv_dir_t dir = lv_indev_get_gesture_dir(in);
    if (setup_visible()) return;
    if (st_open) {
        if (dir == LV_DIR_RIGHT) { st_close(true); lv_indev_wait_release(in); }
        return;
    }
    if (dv_open) {
        if (dir == LV_DIR_RIGHT) { close_detail(); lv_indev_wait_release(in); }
        return;
    }
    if (dir == LV_DIR_LEFT) { switch_tab(cur_tab + 1); lv_indev_wait_release(in); }
    else if (dir == LV_DIR_RIGHT) { switch_tab(cur_tab - 1); lv_indev_wait_release(in); }
}

static void make_detail(lv_obj_t *scr) {
    dv_scr = box(scr, 0, 0, W, W, C_BG);

    // Cabeçalho: voltar + nome + status
    lv_obj_t *back = card_box(dv_scr, 14, 10, 50, 50);
    lv_obj_set_style_bg_color(back, lv_color_hex(C_LINE), LV_STATE_PRESSED);
    lv_obj_add_flag(back, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_ext_click_area(back, 10);
    lv_obj_add_event_cb(back, back_cb, LV_EVENT_CLICKED, NULL);
    lv_obj_center(icon(back, &font_icon_22, ICON_BACK, C_TXT, 0, 0));

    dv_title = label(dv_scr, &font_ui_18b, C_TXT, 78, 11);
    lv_label_set_long_mode(dv_title, LV_LABEL_LONG_DOT);
    lv_obj_set_width(dv_title, W - 78 - 20);
    dv_dot = box(dv_scr, 78, 43, 8, 8, C_OK);
    lv_obj_set_style_radius(dv_dot, LV_RADIUS_CIRCLE, 0);
    dv_status = label(dv_scr, &font_ui_14, C_OK, 92, 38);
    lv_label_set_long_mode(dv_status, LV_LABEL_LONG_DOT);
    lv_obj_set_width(dv_status, W - 92 - 20);
    box(dv_scr, 0, 70, W, 1, C_LINE);

    // Corpo rolável
    dv_body = lv_obj_create(dv_scr);
    lv_obj_remove_style_all(dv_body);
    lv_obj_set_pos(dv_body, 0, 71);
    lv_obj_set_size(dv_body, W, W - 71);
    lv_obj_set_flex_flow(dv_body, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_left(dv_body, 20, 0);
    lv_obj_set_style_pad_right(dv_body, 20, 0);
    lv_obj_set_style_pad_top(dv_body, 12, 0);
    lv_obj_set_style_pad_bottom(dv_body, 16, 0);
    lv_obj_set_style_pad_row(dv_body, 8, 0);
    lv_obj_set_scroll_dir(dv_body, LV_DIR_VER);
    lv_obj_set_scrollbar_mode(dv_body, LV_SCROLLBAR_MODE_ACTIVE);
    lv_obj_set_style_bg_color(dv_body, lv_color_hex(C_DIM), LV_PART_SCROLLBAR);
    lv_obj_set_style_bg_opa(dv_body, LV_OPA_50, LV_PART_SCROLLBAR);
    lv_obj_set_style_width(dv_body, 4, LV_PART_SCROLLBAR);

    // Bloco da janela de contexto
    lv_obj_t *ctx = card_box(dv_body, 0, 0, 440, 76);
    lv_label_set_text(label(ctx, &font_ui_18, C_TXT, 14, 8), "Janela de contexto");
    dv_ctx_pct = label(ctx, &font_ui_18b, C_TXT, 440 - 14 - 80, 7);
    lv_obj_set_width(dv_ctx_pct, 80);
    lv_obj_set_style_text_align(dv_ctx_pct, LV_TEXT_ALIGN_RIGHT, 0);
    dv_ctx_bar = make_bar(ctx, 14, 35, 412, 10);
    dv_ctx_sub = label(ctx, &font_ui_14, C_DIM, 14, 51);
    lv_label_set_long_mode(dv_ctx_sub, LV_LABEL_LONG_DOT);
    lv_obj_set_width(dv_ctx_sub, 412);

    for (int i = 0; i < R_COUNT; i++) {
        lv_obj_t *row = dv_rows[i] = lv_obj_create(dv_body);
        lv_obj_remove_style_all(row);
        lv_obj_set_size(row, 440, LV_SIZE_CONTENT);
        lv_obj_clear_flag(row, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_clear_flag(row, LV_OBJ_FLAG_SCROLLABLE);
        lv_obj_add_flag(row, LV_OBJ_FLAG_SCROLL_CHAIN_VER);
        lv_obj_t *k = label(row, &font_ui_14, C_DIM, 0, 3);
        lv_obj_set_width(k, 112);
        lv_label_set_text(k, row_keys[i]);
        dv_vals[i] = label(row, &font_ui_18, C_TXT, 118, 0);
        lv_obj_set_width(dv_vals[i], 440 - 118);
        lv_label_set_long_mode(dv_vals[i], LV_LABEL_LONG_WRAP);
        lv_obj_add_flag(row, LV_OBJ_FLAG_HIDDEN);
    }
    lv_obj_add_flag(dv_scr, LV_OBJ_FLAG_HIDDEN);
}

/* ---------- avisos ---------- */

static void raise_alert(int kind);

static float window_pct(const MonWindow *w, int64_t now) {
    if (!w->present || w->expired || (w->resets_at && w->resets_at <= now)) return 0;
    return w->pct > 100 ? 100 : w->pct;
}

// Recalcula os níveis. Quando um nível sobe (depois da primeira leitura), mostra a faixa por
// WARN_BANNER_S segundos e pisca a moldura duas vezes. O mais grave ganha; limite antes de contexto.
static void eval_warnings(int64_t now) {
    if (!D->valid) return;
    int best_lvl = 0, best_src = -1;
    const MonRun *best_run = NULL;
    const MonWindow *ws[2] = {&D->five, &D->week};
    for (int i = 0; i < 2; i++) {
        int nl = warn_level(window_pct(ws[i], now), WARN_LIMIT_PCT, CRIT_LIMIT_PCT, lim_lvl[i]);
        if (nl > lim_lvl[i] && nl > best_lvl) { best_lvl = nl; best_src = i; }
        lim_lvl[i] = nl;
    }
    CtxWarn next[MON_MAX_RUNS];
    int nn = 0;
    for (int i = 0; i < D->run_count && nn < MON_MAX_RUNS; i++) {
        const MonRun *r = &D->runs[i];
        if (!strcmp(r->status, "ended")) continue;
        int pl = ctx_level_of(r);
        int nl = warn_level(r->ctx_pct, WARN_CTX_PCT, CRIT_CTX_PCT, pl);
        if (nl > pl && nl > best_lvl) { best_lvl = nl; best_src = 2; best_run = r; }
        snprintf(next[nn].id, sizeof(next[nn].id), "%s", r->id);
        snprintf(next[nn].name, sizeof(next[nn].name), "%s", r->name);
        next[nn].lvl = nl;
        nn++;
    }
    memcpy(ctxw, next, sizeof(next));
    ctxw_n = nn;

    bool announce = warn_ready && best_src >= 0;
    warn_ready = true;
    if (!announce) return;
    wb_src = best_src;
    wb_lvl = best_lvl;
    wb_until = now + WARN_BANNER_S;
    if (best_run) {
        snprintf(wb_id, sizeof(wb_id), "%s", best_run->id);
        snprintf(wb_name, sizeof(wb_name), "%s", best_run->name);
    }
    // Não apaga a moldura de um pedido de permissão (mais urgente).
    if (!(frame_kind == UI_ALERT_PENDING && D->pending_total > 0)) { frame_lvl = best_lvl; raise_alert(UI_ALERT_WARN); }
    else if (alert_cb) alert_cb(UI_ALERT_WARN);
}

// Maior nível ativo (para o mascote ficar preocupado).
static int worst_level(void) {
    int l = lim_lvl[0] > lim_lvl[1] ? lim_lvl[0] : lim_lvl[1];
    for (int i = 0; i < ctxw_n; i++) if (ctxw[i].lvl > l) l = ctxw[i].lvl;
    return l;
}

// Texto da faixa de aviso; false se a faixa não deve aparecer.
static bool warn_banner_text(char *buf, size_t n, int64_t now, int *lvl) {
    if (wb_src < 0 || now >= wb_until) return false;
    char t[32];
    if (wb_src < 2) {
        *lvl = lim_lvl[wb_src];
        if (!*lvl) return false;                   // já caiu (reiniciou)
        const MonWindow *w = wb_src == 0 ? &D->five : &D->week;
        int pct = (int)(window_pct(w, now) + 0.5f);
        if (!w->resets_at) snprintf(buf, n, "%s: %d%% usado", wb_src == 0 ? "Limite de 5h" : "Limite semanal", pct);
        else if (wb_src == 0) { fmt_dur(t, sizeof(t), w->resets_at - now); snprintf(buf, n, "Limite de 5h: %d%% · reinicia em %s", pct, t); }
        else { fmt_day_hhmm(t, sizeof(t), w->resets_at); snprintf(buf, n, "Limite semanal: %d%% · reinicia %s", pct, t); }
        return true;
    }
    for (int i = 0; i < D->run_count; i++) {
        const MonRun *r = &D->runs[i];
        if (wb_id[0] ? strcmp(r->id, wb_id) : strcmp(r->name, wb_name)) continue;
        *lvl = ctx_level_of(r);
        if (!*lvl) return false;                   // compactou
        snprintf(buf, n, "%s: contexto %d%%%s", r->name, (int)(r->ctx_pct + 0.5f), *lvl >= 2 ? " · vai compactar" : " · quase cheio");
        return true;
    }
    return false;
}

static void wbanner_cb(lv_event_t *e) {
    (void)e;
    wb_until = 0;
    set_hidden(wbanner, true);
}

/* ---------- desenho ---------- */

// Estado geral: alguém esperando você > alguma sessão trabalhando > ocioso.
static void update_mascots(void) {
    int st = MASCOT_IDLE;
    for (int i = 0; i < D->run_count; i++) {
        if (!strcmp(D->runs[i].status, "waiting")) st = MASCOT_WAITING;
        else if (!strcmp(D->runs[i].status, "working") && st == MASCOT_IDLE) st = MASCOT_WORKING;
    }
    if (D->pending_total > 0) st = MASCOT_WAITING;
    mascot_set_state(mascot_small, st);
    mascot_set_state(mascot_big, st);
    int worry = worst_level();
    mascot_set_worry(mascot_small, worry);
    mascot_set_worry(mascot_big, worry);
    bool big = D->run_count == 0;
    set_hidden(mascot_obj(mascot_big), !big);
    bool covered = dv_open || st_open || setup_visible() || sv_covering || ota_visible();   // tela cheia por cima: robôs parados
    mascot_set_active(mascot_big, big && cur_tab == 0 && !covered);
    mascot_set_active(mascot_small, !covered);
}

// Aba Execuções: um cabeçalho por máquina (nome, quantas sessões ou "offline") e os cartões dela embaixo.
// Os cartões são os mesmos de sempre (run_cards[i] mostra D->runs[i]); só a posição muda.
static void place(lv_obj_t *o, lv_coord_t y) { if (lv_obj_get_y(o) != y) lv_obj_set_y(o, y); }

static void render_runs(int64_t now, int64_t drift) {
    char buf[64], t[24];
    lv_coord_t y = 8;
    bool placed[MON_MAX_RUNS] = {false};
    for (int k = 0; k < MON_MAX_MACHINES; k++) {
        if (k >= D->machine_count) { set_hidden(mh_box[k], true); continue; }
        const MonMachine *m = &D->machines[k];
        uint32_t col = mach_col(m);
        set_text(mh_name[k], m->name);
        set_text_color(mh_name[k], m->online ? col : C_DIM);
        set_bg_color(mh_dot[k], m->online ? col : C_DIM, 0);
        if (!m->online) {
            fmt_dur(t, sizeof(t), now - m->last_s);
            snprintf(buf, sizeof(buf), "offline · há %s", t);
        } else if (m->run_count) snprintf(buf, sizeof(buf), "%d sess%s", m->run_count, m->run_count > 1 ? "ões" : "ão");
        else snprintf(buf, sizeof(buf), "sem sessões");
        set_text(mh_info[k], buf);
        place(mh_box[k], y);
        set_hidden(mh_box[k], false);
        y += MH_H + MH_GAP;
        for (int i = 0; i < D->run_count; i++) {
            if (D->runs[i].machine != k) continue;
            fill_card(&run_cards[i], &D->runs[i], drift, false);
            place(run_cards[i].box, y);
            placed[i] = true;
            y += 66;
        }
        y += GROUP_GAP;
    }
    for (int i = 0; i < MON_MAX_RUNS; i++) {   // sem máquina conhecida (dados antigos): no fim, como antes
        if (placed[i]) continue;
        if (i < D->run_count) { fill_card(&run_cards[i], &D->runs[i], drift, false); place(run_cards[i].box, y); y += 66; }
        else hide_card(&run_cards[i]);
    }
    set_hidden(runs_empty, D->run_count > 0 || D->machine_count > 0);
}

static void render(void) {
    if (!D) return;
    char buf[192], t[32];
    int64_t now = now_s();
    int64_t drift = D->valid ? now - D->server_now : 0;

    // Execuções antigas: sem notícia do Claude Code há 30 min, as sessões são consideradas encerradas.
    if (D->valid && drift > 30 * 60) {
        D->run_count = 0;
        D->runs_total = D->agents_total = D->pending_total = D->machines_total = 0;
        for (int k = 0; k < D->machine_count; k++) { D->machines[k].online = false; D->machines[k].run_count = 0; }
    }

    // Selo de leitura (canto superior direito)
    uint32_t badge_col = C_DIM;
    if (!D->valid) {
        snprintf(buf, sizeof(buf), D->net_info[0] ? "aguardando dados\n%s" : "aguardando dados", D->net_info);
        badge_col = C_WARN;
    } else if (!D->has_obs) {
        snprintf(buf, sizeof(buf), "sem leitura\nabra o Claude Code");
        badge_col = C_WARN;
    } else {
        fmt_hhmm(t, sizeof(t), D->observed_at);
        bool stale = (now - D->observed_at) > 15 * 60;
        char age[24];
        fmt_dur(age, sizeof(age), now - D->observed_at);
        snprintf(buf, sizeof(buf), "leitura %s\n%shá %s", t, stale ? LV_SYMBOL_WARNING " " : "", age);
        if (stale) badge_col = C_WARN;
    }
    set_text(badge, buf);
    set_text_color(badge, badge_col);

    eval_warnings(now);

    // Barras de limite
    const MonWindow *ws[2] = {&D->five, &D->week};
    lv_obj_t *bars[2] = {bar5, bar7}, *pcts[2] = {pct5, pct7}, *subs[2] = {sub5, sub7};
    for (int i = 0; i < 2; i++) {
        const MonWindow *w = ws[i];
        bool expired = w->present && (w->expired || (w->resets_at && w->resets_at <= now));
        float pct = !w->present ? 0 : expired ? 0 : w->pct;
        if (pct > 100) pct = 100;
        set_bar(bars[i], (int32_t)(pct * 10));
        int lvl = lim_lvl[i];
        set_bg_color(bars[i], lvl_col(lvl), LV_PART_INDICATOR);
        set_text_color(pcts[i], lvl >= 2 ? C_CRIT_TXT : lvl ? C_BAN_TXT : C_TXT);
        set_text_color(subs[i], lvl >= 2 ? C_CRIT_TXT : lvl ? C_BAN_TXT : C_DIM);
        if (!w->present) {
            set_text(pcts[i], "--");
            set_text(subs[i], "sem leitura");
        } else {
            snprintf(buf, sizeof(buf), "%d%%", (int)(pct + 0.5f));
            set_text(pcts[i], buf);
            if (expired) snprintf(buf, sizeof(buf), "reiniciou · aguardando nova leitura");
            else {
                const char *pre = lvl >= 2 ? "quase esgotado · " : lvl ? "perto do limite · " : "";
                if (!w->resets_at) snprintf(buf, sizeof(buf), "%.*s", lvl ? (int)strlen(pre) - 3 : 0, pre);
                else if (i == 0) { fmt_dur(t, sizeof(t), w->resets_at - now); snprintf(buf, sizeof(buf), "%sreinicia em %s", pre, t); }
                else { fmt_day_hhmm(t, sizeof(t), w->resets_at); snprintf(buf, sizeof(buf), "%sreinicia %s", pre, t); }
            }
            set_text(subs[i], buf);
        }
    }

    // Contadores
    { char _n[16]; snprintf(_n, sizeof(_n), "%d", D->runs_total); set_text(cnt_runs, _n); }
    { char _n[16]; snprintf(_n, sizeof(_n), "%d", D->machines_total); set_text(cnt_machines, _n); }
    { char _n[16]; snprintf(_n, sizeof(_n), "%d", D->pending_total); set_text(cnt_pend, _n); }
    set_text_color(cnt_pend, D->pending_total ? C_WARN : C_TXT);
    set_text_color(cnt_pend_icon, D->pending_total ? C_WARN : C_ACC);

    // GPT (Codex): no lugar dos contadores, desde que algum computador mandou dados dele.
    set_hidden(cnt_row, D->gpt_seen);
    set_hidden(gpt_row, !D->gpt_seen);
    if (D->gpt_seen) {
        const MonWindow *gw[2] = {&D->gpt_five, &D->gpt_week};
        bool gstale = !D->gpt_has_obs || (now - D->gpt_observed_at) > 15 * 60;
        char age[24] = "";
        if (D->gpt_has_obs && gstale) fmt_dur(age, sizeof(age), now - D->gpt_observed_at);
        for (int i = 0; i < 2; i++) {
            const MonWindow *w = gw[i];
            bool expired = w->present && (w->expired || (w->resets_at && w->resets_at <= now));
            float pct = !w->present || expired ? 0 : w->pct;
            if (pct > 100) pct = 100;
            int lvl = pct >= CRIT_LIMIT_PCT ? 2 : pct >= WARN_LIMIT_PCT ? 1 : 0;
            set_bar(gpt_bar[i], (int32_t)(pct * 10));
            set_bg_color(gpt_bar[i], lvl ? lvl_col(lvl) : C_GPT, LV_PART_INDICATOR);
            set_text_color(gpt_pct[i], lvl >= 2 ? C_CRIT_TXT : lvl ? C_BAN_TXT : C_TXT);
            if (!w->present) {
                set_text(gpt_pct[i], "--");
                set_text(gpt_sub[i], "sem leitura");
                set_text_color(gpt_sub[i], C_DIM);
                continue;
            }
            snprintf(buf, sizeof(buf), "%d%%", (int)(pct + 0.5f));
            set_text(gpt_pct[i], buf);
            // Leitura velha (Codex parado e sem consulta ao ChatGPT): mostra a idade em vez do reinício.
            if (age[0]) snprintf(buf, sizeof(buf), LV_SYMBOL_WARNING " leitura há %s", age);
            else if (expired) snprintf(buf, sizeof(buf), "reiniciou");
            else if (!w->resets_at) buf[0] = 0;
            else if (i == 0) { fmt_dur(t, sizeof(t), w->resets_at - now); snprintf(buf, sizeof(buf), "reinicia em %s", t); }
            else { fmt_day_hhmm(t, sizeof(t), w->resets_at); snprintf(buf, sizeof(buf), "reinicia %s", t); }
            set_text(gpt_sub[i], buf);
            set_text_color(gpt_sub[i], age[0] ? C_WARN : lvl >= 2 ? C_CRIT_TXT : lvl ? C_BAN_TXT : C_DIM);
        }
    }

    // Faixa de aviso (contexto/limite): só logo depois de cruzar o limiar, e abaixo da de aprovação.
    bool has_pending = D->pending_total > 0;
    int wlvl = 0;
    bool show_warn = !has_pending && warn_banner_text(buf, sizeof(buf), now, &wlvl);
    if (show_warn) {
        set_text(wbanner_lbl, buf);
        bool crit = wlvl >= 2;
        set_bg_color(wbanner, crit ? C_CRIT_BG : C_BAN_BG, 0);
        lv_color_t lc = lv_color_hex(crit ? C_CRIT_LINE : C_BAN_LINE);
        if (lv_obj_get_style_border_color(wbanner, 0).full != lc.full) lv_obj_set_style_border_color(wbanner, lc, 0);
        set_text_color(wbanner_lbl, crit ? C_CRIT_TXT : C_BAN_TXT);
        set_text_color(wbanner_icon, crit ? C_CRIT_TXT : C_BAN_TXT);
    }
    set_hidden(wbanner, !show_warn);

    // Cards da visão geral (2 quando há faixa, senão 3)
    ov_shown = (has_pending || show_warn) ? 2 : 3;
    for (int i = 0; i < 3; i++) {
        if (i < D->run_count && i < ov_shown) fill_card(&ov_cards[i], &D->runs[i], drift, true);
        else hide_card(&ov_cards[i]);
    }
    set_text(ov_empty, D->gpt_seen ? "Nenhuma sessão do Claude Code ou do Codex ativa" : "Nenhuma sessão do Claude Code ativa");
    set_hidden(ov_empty, D->run_count > 0);
    update_mascots();

    if (has_pending) {
        if (D->pending_total == 1) snprintf(buf, sizeof(buf), "%s: %s", D->pending_name, D->pending_msg);
        else snprintf(buf, sizeof(buf), "%d aprovações pendentes", D->pending_total);
        set_text(banner_lbl, buf);
        set_hidden(banner, false);
    } else {
        set_hidden(banner, true);
        if (frame_kind == UI_ALERT_PENDING) frame_hide();
    }

    // Aba Execuções
    render_runs(now, drift);

    // Aba Consumo
    cs_render(false);

    render_detail(now);
}

/* ---------- alertas ---------- */

static void saver_wake(void);

static void raise_alert(int kind) {
    saver_wake();
    frame_show(kind);
    if (alert_cb) alert_cb(kind);
}

static bool same_run(const char *id, const char *name, const MonRun *r) {
    return id[0] ? !strcmp(r->id, id) : !strcmp(r->name, name);
}

// Compara com a atualização anterior: sessão que parou de trabalhar brilha no cartão;
// tarefa longa que terminou e aprovação nova acendem a moldura e chamam o bipe.
static void detect_changes(void) {
    if (!D->valid) return;
    if (prev_valid) {
        int alert = 0;
        for (int p = 0; p < prev_n; p++) {
            if (strcmp(prev[p].status, "working")) continue;
            for (int i = 0; i < D->run_count; i++) {
                const MonRun *r = &D->runs[i];
                if (!same_run(prev[p].id, prev[p].name, r)) continue;
                if (!strcmp(r->status, "working") || !strcmp(r->status, "waiting")) break;
                bool err = !strcmp(r->status, "error");
                uint32_t col = err ? C_BAD : C_OK;
                if (i < ov_shown) card_flash(&ov_cards[i], col);
                card_flash(&run_cards[i], col);
                int64_t ran = prev[p].elapsed_s >= 0 ? prev[p].elapsed_s + (D->server_now - prev_now) : 0;
                if (err) alert = UI_ALERT_ERROR;
                else if (ran >= LONG_TASK_S && !alert) alert = UI_ALERT_DONE;
                break;
            }
        }
        if (D->pending_total > prev_pending) alert = UI_ALERT_PENDING;  // pedido de permissão tem prioridade
        if (alert) raise_alert(alert);
    }
    prev_valid = true;
    prev_n = D->run_count;
    prev_pending = D->pending_total;
    prev_now = D->server_now;
    for (int i = 0; i < D->run_count; i++) {
        snprintf(prev[i].id, sizeof(prev[i].id), "%s", D->runs[i].id);
        snprintf(prev[i].name, sizeof(prev[i].name), "%s", D->runs[i].name);
        snprintf(prev[i].status, sizeof(prev[i].status), "%s", D->runs[i].status);
        prev[i].elapsed_s = D->runs[i].elapsed_s;
    }
}

static void st_render(void);
static void tick_cb(lv_timer_t *t) {
    (void)t;
    render();
    if (st_open) st_render();
}

/* ---------- protetor de tela ---------- */

/* Brilho: as rampas andam numa escala "percebida" (0..1000) e o PWM recebe o quadrado dela,
   assim o escurecer parece uniforme ao olho. bl_out vai de 0 a 1000 (fração do PWM). */
static int32_t pct_to_level(int pct) {
    int32_t l = 0;
    while (l < 1000 && (l * l) / 100 < pct * 100) l++;   // l² / 1e6 ≈ pct / 100
    return l;
}

static void bl_apply(int32_t level) {
    if (level < 0) level = 0;
    if (level > 1000) level = 1000;
    bl_level = level;
    int out = (int)((level * level + 500) / 1000);
    if (out == bl_pct) return;
    bl_pct = out;
    if (backlight_cb) backlight_cb(out);
}

static void bl_anim_cb(void *var, int32_t v) { (void)var; bl_apply(v); }

// Rampa de brilho até pct (em ms); ready é chamado no fim. delay dá tempo de a LVGL redesenhar no escuro.
static void bl_ramp(int pct, uint32_t ms, uint32_t delay, lv_anim_ready_cb_t ready) {
    lv_anim_del(&bl_level, bl_anim_cb);
    int32_t to = pct_to_level(pct);
    lv_anim_t a;
    lv_anim_init(&a);
    lv_anim_set_var(&a, &bl_level);
    lv_anim_set_exec_cb(&a, bl_anim_cb);
    lv_anim_set_values(&a, bl_level, to);
    lv_anim_set_time(&a, ms ? ms : 1);
    lv_anim_set_delay(&a, delay);
    lv_anim_set_path_cb(&a, lv_anim_path_ease_in_out);
    if (ready) lv_anim_set_ready_cb(&a, ready);
    lv_anim_start(&a);
}

// Lugares por onde o robô passeia (não fica sempre no mesmo ponto da tela).
static const lv_point_t SV_SPOTS[] = {{150, 92}, {92, 52}, {206, 128}, {110, 140}, {196, 46}, {150, 110}};
#define SV_NSPOTS (int)(sizeof(SV_SPOTS) / sizeof(SV_SPOTS[0]))

static void anim_y_cb(void *o, int32_t v) { lv_obj_set_y((lv_obj_t *)o, (lv_coord_t)v); }

static void saver_move(bool animate) {
    sv_spot = (sv_spot + 1) % SV_NSPOTS;
    lv_coord_t x = SV_SPOTS[sv_spot].x, y = SV_SPOTS[sv_spot].y;
    lv_anim_del(sv_box, anim_x_cb);
    lv_anim_del(sv_box, anim_y_cb);
    if (!animate) { lv_obj_set_pos(sv_box, x, y); return; }
    // Desliza devagar: só a caixinha do robô redesenha, e a tela está escura.
    lv_anim_t a;
    lv_anim_init(&a);
    lv_anim_set_var(&a, sv_box);
    lv_anim_set_time(&a, 2400);
    lv_anim_set_path_cb(&a, lv_anim_path_ease_in_out);
    lv_anim_set_exec_cb(&a, anim_x_cb);
    lv_anim_set_values(&a, lv_obj_get_x(sv_box), x);
    lv_anim_start(&a);
    lv_anim_set_exec_cb(&a, anim_y_cb);
    lv_anim_set_values(&a, lv_obj_get_y(sv_box), y);
    lv_anim_start(&a);
}

// Relógio do protetor: hora do serviço (NTP na placa) no fuso do PC. Sem dados, só o robô.
static void saver_clock(void) {
    if (!D->valid) {
        set_hidden(sv_clock, true);
        set_hidden(sv_date, true);
        return;
    }
    static const char *days[] = {"dom", "seg", "ter", "qua", "qui", "sex", "sáb"};
    static const char *months[] = {"jan", "fev", "mar", "abr", "mai", "jun", "jul", "ago", "set", "out", "nov", "dez"};
    struct tm t = local_tm(now_s());
    char buf[32];
    snprintf(buf, sizeof(buf), "%02d:%02d", t.tm_hour, t.tm_min);
    set_text(sv_clock, buf);
    snprintf(buf, sizeof(buf), "%s, %d %s", days[t.tm_wday % 7], t.tm_mday, months[t.tm_mon % 12]);
    set_text(sv_date, buf);
    set_hidden(sv_clock, false);
    set_hidden(sv_date, false);
    int min = t.tm_hour * 60 + t.tm_min;
    if (sv_last_min >= 0 && min != sv_last_min && min % SAVER_MOVE_MIN == 0 && sv_stage == SV_SAVER) saver_move(true);
    sv_last_min = min;
}

// Mostra/esconde o conteúdo do protetor (feito com a tela escura, então a troca não aparece).
static void saver_cover(bool on) {
    sv_covering = on;
    lv_obj_set_style_bg_opa(sv_shield, on ? LV_OPA_COVER : LV_OPA_TRANSP, 0);
    set_hidden(sv_box, !on);
    mascot_set_active(mascot_saver, on && sv_stage != SV_OFF);
    if (on) { sv_last_min = -1; saver_move(false); saver_clock(); }
    update_mascots();   // pausa/retoma os robôs de baixo
}

static uint32_t ui_ms(void) { return clock_ms ? clock_ms() : lv_tick_get(); }

static void saver_shown_cb(lv_anim_t *a) { (void)a; if (sv_stage == SV_ENTERING) { sv_stage = SV_SAVER; sv_since = ui_ms(); } }

static void saver_dark_cb(lv_anim_t *a) {
    (void)a;
    if (sv_stage != SV_ENTERING) return;
    saver_cover(true);
    bl_ramp(saver_bright(), SAVER_RISE_MS, 60, saver_shown_cb);
}

static void saver_enter(void) {
    sv_stage = SV_ENTERING;
    set_hidden(sv_shield, false);    // a partir daqui o toque é do protetor
    bl_ramp(0, SAVER_DIM_MS, 0, saver_dark_cb);
}

static void saver_off_cb(lv_anim_t *a) {
    (void)a;
    if (sv_stage != SV_OFF) return;
    mascot_set_active(mascot_saver, false);   // tela apagada: nada para desenhar
}

static void saver_awake_cb(lv_anim_t *a) {
    (void)a;
    if (sv_stage != SV_WAKING) return;
    sv_stage = SV_AWAKE;
    // Se o dedo ainda está na tela, o escudo fica até ele sair (o toque não vira clique).
    lv_indev_t *in = lv_indev_get_next(NULL);
    bool held = in && in->proc.state == LV_INDEV_STATE_PRESSED && in->proc.types.pointer.act_obj == sv_shield;
    if (!held) set_hidden(sv_shield, true);
}

static void saver_lit_cb(lv_anim_t *a) {
    (void)a;
    if (sv_stage != SV_WAKING) return;
    saver_cover(false);
    render();
    bl_ramp(bright_awake, WAKE_RISE_MS, 60, saver_awake_cb);
}

static void saver_wake(void) {
    lv_disp_trig_activity(NULL);
    sv_forced = false;
    if (sv_stage == SV_AWAKE || sv_stage == SV_WAKING) return;
    sv_stage = SV_WAKING;
    if (sv_covering) bl_ramp(0, bl_level ? WAKE_DIM_MS : 1, 0, saver_lit_cb);
    else bl_ramp(bright_awake, WAKE_RISE_MS, 0, saver_awake_cb);   // ainda escurecendo: só volta
}

static void shield_cb(lv_event_t *e) {
    lv_event_code_t code = lv_event_get_code(e);
    if (code == LV_EVENT_PRESSED) saver_wake();
    else if ((code == LV_EVENT_RELEASED || code == LV_EVENT_PRESS_LOST) && sv_stage == SV_AWAKE) set_hidden(sv_shield, true);
}

// Algo em andamento ou pedindo atenção? Sessão trabalhando, em 2º plano (shells/subagentes) ou
// esperando você, aprovação pendente, faixa de aviso na tela ou moldura de alerta piscando.
static bool ui_busy(void) {
    if (D->pending_total > 0 || frame_kind || setup_visible() || ota_visible()) return true;
    if (!lv_obj_has_flag(wbanner, LV_OBJ_FLAG_HIDDEN) || !lv_obj_has_flag(banner, LV_OBJ_FLAG_HIDDEN)) return true;
    for (int i = 0; i < D->run_count; i++) {
        const char *st = D->runs[i].status;
        if (!strcmp(st, "working") || !strcmp(st, "waiting") || !strcmp(st, "background")) return true;
    }
    return false;
}

static void saver_check(void) {
    if (ui_busy() && !sv_forced) { saver_wake(); return; }
    if (sv_stage == SV_AWAKE && saver_after_s > 0 && lv_disp_get_inactive_time(NULL) >= (uint32_t)saver_after_s * 1000) saver_enter();
    else if (sv_stage == SV_SAVER) {
        saver_clock();
        if (saver_off_s > 0 && ui_ms() - sv_since >= (uint32_t)saver_off_s * 1000) {
            sv_stage = SV_OFF;
            bl_ramp(0, SAVER_OFF_MS, 0, saver_off_cb);
        }
    }
}

static void saver_timer_cb(lv_timer_t *t) { (void)t; saver_check(); }

static void saver_create(void) {
    sv_shield = lv_obj_create(lv_layer_top());
    lv_obj_remove_style_all(sv_shield);
    lv_obj_set_size(sv_shield, W, W);
    lv_obj_set_style_bg_color(sv_shield, lv_color_hex(0x000000), 0);
    lv_obj_set_style_bg_opa(sv_shield, LV_OPA_TRANSP, 0);
    lv_obj_clear_flag(sv_shield, (lv_obj_flag_t)(LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_GESTURE_BUBBLE | LV_OBJ_FLAG_EVENT_BUBBLE));
    lv_obj_add_flag(sv_shield, (lv_obj_flag_t)(LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_HIDDEN));
    lv_obj_add_event_cb(sv_shield, shield_cb, LV_EVENT_ALL, NULL);

    sv_box = lv_obj_create(sv_shield);
    lv_obj_remove_style_all(sv_box);
    lv_obj_set_size(sv_box, 180, 262);
    lv_obj_clear_flag(sv_box, (lv_obj_flag_t)(LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE));
    mascot_saver = mascot_create(sv_box, 16, 20, 0);
    mascot_set_active(mascot_saver, false);
    sv_clock = label(sv_box, &font_ui_32b, 0x8a857b, 0, 178);
    lv_obj_set_width(sv_clock, 180);
    lv_obj_set_style_text_align(sv_clock, LV_TEXT_ALIGN_CENTER, 0);
    sv_date = label(sv_box, &font_ui_14, 0x5f5b54, 0, 220);
    lv_obj_set_width(sv_date, 180);
    lv_obj_set_style_text_align(sv_date, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_add_flag(sv_box, LV_OBJ_FLAG_HIDDEN);

    lv_timer_create(saver_timer_cb, 250, NULL);
}

/* ---------- configurações ---------- */

static void (*settings_cb)(const UiSettings *s) = NULL;
static void (*action_cb)(int action) = NULL;
static UiNet NET;
static char fw_version[32] = "";
static lv_obj_t *st_scr, *st_body, *st_bright_sl, *st_bright_val, *st_net_vals[4], *st_net_btn_lbl, *st_about[5];
static lv_obj_t *st_ota_note;
static UiOtaInfo OTA;
static bool ota_pass_shown = false;

typedef struct {
    lv_obj_t *btn[5], *lbl[5];
    int vals[5], n;
    int *target;            // minutos (variável guardada em segundos)
} Seg;
static Seg seg_saver, seg_off;
static const int SAVER_CHOICES[] = {1, 5, 15, 30, 0};
static const char *SAVER_NAMES[] = {"1 min", "5 min", "15 min", "30 min", "Nunca"};
static const int OFF_CHOICES[] = {10, 30, 60, 0};
static const char *OFF_NAMES[] = {"10 min", "30 min", "1 hora", "Nunca"};

static void notify_settings(void) {
    UiSettings v = {bright_awake, saver_after_s / 60, saver_off_s / 60};
    if (settings_cb) settings_cb(&v);
}

static void seg_paint(Seg *g) {
    int cur = *g->target / 60;
    for (int i = 0; i < g->n; i++) {
        bool on = g->vals[i] == cur;
        set_bg_color(g->btn[i], on ? C_TAB_ON : C_TILE, 0);
        set_text_color(g->lbl[i], on ? C_TXT : C_DIM);
    }
}

static void seg_cb(lv_event_t *e) {
    Seg *g = (Seg *)lv_event_get_user_data(e);
    lv_obj_t *b = lv_event_get_target(e);
    for (int i = 0; i < g->n; i++) {
        if (g->btn[i] != b) continue;
        if (*g->target == g->vals[i] * 60) return;
        *g->target = g->vals[i] * 60;
        seg_paint(g);
        notify_settings();
    }
}

static lv_obj_t *button(lv_obj_t *parent, lv_coord_t x, lv_coord_t y, lv_coord_t w, lv_coord_t h, uint32_t bg) {
    lv_obj_t *b = box(parent, x, y, w, h, bg);
    lv_obj_set_style_radius(b, 10, 0);
    lv_obj_set_style_bg_color(b, lv_color_hex(C_LINE), LV_STATE_PRESSED);
    lv_obj_add_flag(b, LV_OBJ_FLAG_CLICKABLE);
    return b;
}

static void make_seg(Seg *g, lv_obj_t *parent, lv_coord_t y, const int *vals, const char **names, int n, int *target) {
    g->n = n;
    g->target = target;
    lv_coord_t gap = 8, w = (412 - gap * (n - 1)) / n;
    for (int i = 0; i < n; i++) {
        g->vals[i] = vals[i];
        g->btn[i] = button(parent, 14 + i * (w + gap), y, w, 40, C_TILE);
        lv_obj_add_event_cb(g->btn[i], seg_cb, LV_EVENT_CLICKED, g);
        g->lbl[i] = label(g->btn[i], &font_ui_18, C_DIM, 0, 0);
        lv_label_set_text(g->lbl[i], names[i]);
        lv_obj_center(g->lbl[i]);
    }
    seg_paint(g);
}

// Valor da escolha mais próxima (a flash pode ter um número fora da lista).
static int nearest(const int *vals, int n, int v) {
    int best = vals[0];
    for (int i = 0; i < n; i++) {
        if (vals[i] == 0 && v == 0) return 0;
        if (vals[i] && v && abs(vals[i] - v) < abs(best - v)) best = vals[i];
    }
    return v == 0 ? best : best;
}

static void bright_show(void) {
    char t[8];
    snprintf(t, sizeof(t), "%d%%", bright_awake);
    set_text(st_bright_val, t);
}

static void bright_cb(lv_event_t *e) {
    lv_event_code_t code = lv_event_get_code(e);
    if (code == LV_EVENT_VALUE_CHANGED) {
        bright_awake = lv_slider_get_value(st_bright_sl);
        bright_show();
        if (sv_stage == SV_AWAKE) { lv_anim_del(&bl_level, bl_anim_cb); bl_apply(pct_to_level(bright_awake)); }
    } else if (code == LV_EVENT_RELEASED || code == LV_EVENT_PRESS_LOST) {
        notify_settings();   // grava só quando o dedo sai
    }
}

static const char *signal_text(int rssi) {
    return rssi >= -60 ? "ótimo" : rssi >= -70 ? "bom" : rssi >= -80 ? "fraco" : "muito fraco";
}

static void st_render(void) {
    if (!st_scr) return;
    char t[96];
    const UiNet *n = &NET;
    if (n->mode == UI_NET_ONLINE) {
        set_text(st_net_vals[0], n->ssid);
        if (n->rssi) snprintf(t, sizeof(t), "%s (%d dBm)", signal_text(n->rssi), n->rssi);
        else snprintf(t, sizeof(t), "--");
        set_text(st_net_vals[1], t);
        set_text(st_net_vals[2], n->ip[0] ? n->ip : "--");
    } else {
        set_text(st_net_vals[0], n->ssid[0] ? n->ssid : "nenhuma salva");
        set_text(st_net_vals[1], n->mode == UI_NET_SETUP ? "configurando" : "conectando...");
        set_text(st_net_vals[2], "--");
    }
    set_text(st_net_vals[3], n->host[0] ? n->host : "--");
    set_text(st_about[0], OTA.version[0] ? OTA.version : fw_version[0] ? fw_version : "--");
    set_text(st_about[1], OTA.built[0] ? OTA.built : "--");
    fmt_dur(t, sizeof(t), ui_ms() / 1000);
    set_text(st_about[2], t);
    set_text(st_about[3], OTA.url[0] ? OTA.url : "--");
    if (OTA.pass_hidden) set_text(st_about[4], "a do secrets.h");
    else if (!OTA.pass[0]) set_text(st_about[4], "--");
    else set_text(st_about[4], ota_pass_shown ? OTA.pass : "toque para ver");
    set_text_color(st_about[4], ota_pass_shown || OTA.pass_hidden ? C_TXT : C_ACC);
    const char *note = OTA.status == UI_OTA_ST_TESTING ? "Versão nova em teste: fica se conectar ao Wi-Fi em até 3 min."
                     : OTA.status == UI_OTA_ST_ROLLED_BACK ? "A última atualização não iniciou e a placa voltou para esta versão."
                     : "";
    set_text(st_ota_note, note);
    set_text_color(st_ota_note, OTA.status == UI_OTA_ST_ROLLED_BACK ? C_WARN : C_OK);
    set_hidden(st_ota_note, !note[0]);
}

static void ota_pass_cb(lv_event_t *e) {
    (void)e;
    ota_pass_shown = !ota_pass_shown;
    st_render();
}

static void st_open_cb(lv_event_t *e) {
    (void)e;
    if (st_open) return;
    st_open = true;
    lv_obj_scroll_to_y(st_body, 0, LV_ANIM_OFF);
    ota_pass_shown = false;   // senha escondida a cada vez que abre
    st_render();
    slide(st_scr, W, 0, false);
    update_mascots();
}

static void st_close(bool animate) {
    if (!st_open) return;
    st_open = false;
    if (animate) slide(st_scr, lv_obj_get_x(st_scr), W, true);
    else { lv_anim_del(st_scr, anim_x_cb); set_hidden(st_scr, true); }
    update_mascots();
}

static void st_back_cb(lv_event_t *e) { (void)e; st_close(true); }

static void off_now_cb(lv_anim_t *a) {
    (void)a;
    if (sv_stage != SV_OFF || !sv_forced) return;
    st_close(false);       // tela já escura: fecha sem animar
    saver_cover(true);
}

// "Apagar a tela agora": vai direto para o backlight apagado. Toque acorda; sessões trabalhando não,
// só alertas (aprovação pendente, tarefa longa terminando, aviso de limite).
static void off_now_btn_cb(lv_event_t *e) {
    (void)e;
    sv_forced = true;
    sv_stage = SV_OFF;
    set_hidden(sv_shield, false);
    bl_ramp(0, 600, 0, off_now_cb);
}

static void wifi_btn_cb(lv_event_t *e) {
    (void)e;
    if (action_cb) action_cb(UI_ACT_WIFI_SETUP);
}

static lv_obj_t *section(lv_obj_t *parent, const char *txt) {
    lv_obj_t *l = label(parent, &font_ui_14, C_DIM, 0, 0);
    lv_label_set_text(l, txt);
    lv_obj_set_style_pad_left(l, 4, 0);
    lv_obj_set_style_pad_top(l, 6, 0);
    return l;
}

// Linhas "chave  valor" dentro de um cartão; devolve os rótulos de valor.
static void kv_rows(lv_obj_t *card, lv_coord_t y0, const char **keys, int n, lv_obj_t **vals) {
    for (int i = 0; i < n; i++) {
        lv_coord_t y = y0 + i * 36;
        if (i) box(card, 14, y - 5, 412, 1, C_LINE);
        lv_label_set_text(label(card, &font_ui_18, C_DIM, 14, y + 2), keys[i]);
        vals[i] = label(card, &font_ui_18, C_TXT, 150, y + 2);
        lv_label_set_long_mode(vals[i], LV_LABEL_LONG_DOT);
        lv_obj_set_width(vals[i], 412 - 136);
    }
}

static lv_obj_t *wide_button(lv_obj_t *parent, lv_coord_t y, const char *ic, const char *txt, uint32_t col, lv_event_cb_t cb, lv_obj_t **lbl_out) {
    lv_obj_t *b = button(parent, 14, y, 412, 46, C_TILE);
    lv_obj_add_event_cb(b, cb, LV_EVENT_CLICKED, NULL);
    lv_obj_t *row = lv_obj_create(b);
    lv_obj_remove_style_all(row);
    lv_obj_set_size(row, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(row, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(row, 10, 0);
    lv_obj_clear_flag(row, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_center(row);
    icon(row, &font_icon_22, ic, col, 0, 0);
    lv_obj_t *l = label(row, &font_ui_18, col, 0, 0);
    lv_label_set_text(l, txt);
    if (lbl_out) *lbl_out = l;
    return b;
}

static void make_settings(lv_obj_t *scr) {
    st_scr = box(scr, 0, 0, W, W, C_BG);

    lv_obj_t *back = card_box(st_scr, 14, 10, 50, 50);
    lv_obj_set_style_bg_color(back, lv_color_hex(C_LINE), LV_STATE_PRESSED);
    lv_obj_add_flag(back, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_ext_click_area(back, 10);
    lv_obj_add_event_cb(back, st_back_cb, LV_EVENT_CLICKED, NULL);
    lv_obj_center(icon(back, &font_icon_22, ICON_BACK, C_TXT, 0, 0));
    lv_label_set_text(label(st_scr, &font_ui_26b, C_TXT, 78, 19), "Configurações");
    box(st_scr, 0, 70, W, 1, C_LINE);

    st_body = lv_obj_create(st_scr);
    lv_obj_remove_style_all(st_body);
    lv_obj_set_pos(st_body, 0, 71);
    lv_obj_set_size(st_body, W, W - 71);
    lv_obj_set_flex_flow(st_body, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_left(st_body, 20, 0);
    lv_obj_set_style_pad_right(st_body, 20, 0);
    lv_obj_set_style_pad_top(st_body, 6, 0);
    lv_obj_set_style_pad_bottom(st_body, 20, 0);
    lv_obj_set_style_pad_row(st_body, 8, 0);
    lv_obj_set_scroll_dir(st_body, LV_DIR_VER);
    lv_obj_set_scrollbar_mode(st_body, LV_SCROLLBAR_MODE_ACTIVE);
    lv_obj_set_style_bg_color(st_body, lv_color_hex(C_DIM), LV_PART_SCROLLBAR);
    lv_obj_set_style_bg_opa(st_body, LV_OPA_50, LV_PART_SCROLLBAR);
    lv_obj_set_style_width(st_body, 4, LV_PART_SCROLLBAR);

    // Tela
    section(st_body, "TELA");
    lv_obj_t *c = card_box(st_body, 0, 0, 440, 320);
    icon(c, &font_icon_22, ICON_SUN, C_ACC, 14, 12);
    lv_label_set_text(label(c, &font_ui_18, C_TXT, 46, 12), "Brilho");
    st_bright_val = label(c, &font_ui_18b, C_TXT, 426 - 70, 12);
    lv_obj_set_width(st_bright_val, 70);
    lv_obj_set_style_text_align(st_bright_val, LV_TEXT_ALIGN_RIGHT, 0);
    icon(c, &font_icon_18, ICON_SUN_DIM, C_DIM, 14, 50);
    st_bright_sl = lv_slider_create(c);
    lv_obj_set_pos(st_bright_sl, 50, 56);
    lv_obj_set_size(st_bright_sl, 326, 8);
    lv_slider_set_range(st_bright_sl, BRIGHT_MIN, 100);
    lv_obj_set_style_bg_color(st_bright_sl, lv_color_hex(C_TILE), LV_PART_MAIN);
    lv_obj_set_style_bg_color(st_bright_sl, lv_color_hex(C_ACC), LV_PART_INDICATOR);
    lv_obj_set_style_bg_color(st_bright_sl, lv_color_hex(C_TXT), LV_PART_KNOB);
    lv_obj_set_style_pad_all(st_bright_sl, 7, LV_PART_KNOB);
    lv_obj_set_ext_click_area(st_bright_sl, 18);
    lv_obj_clear_flag(st_bright_sl, LV_OBJ_FLAG_GESTURE_BUBBLE);
    lv_obj_add_event_cb(st_bright_sl, bright_cb, LV_EVENT_ALL, NULL);
    icon(c, &font_icon_22, ICON_SUN, C_DIM, 398, 48);
    box(c, 14, 88, 412, 1, C_LINE);

    icon(c, &font_icon_22, ICON_TIMER, C_ACC, 14, 100);
    lv_label_set_text(label(c, &font_ui_18, C_TXT, 46, 100), "Protetor de tela depois de");
    make_seg(&seg_saver, c, 132, SAVER_CHOICES, SAVER_NAMES, 5, &saver_after_s);
    icon(c, &font_icon_22, ICON_IDLE, C_ACC, 14, 186);
    lv_label_set_text(label(c, &font_ui_18, C_TXT, 46, 186), "Apagar a tela depois de mais");
    make_seg(&seg_off, c, 218, OFF_CHOICES, OFF_NAMES, 4, &saver_off_s);
    wide_button(c, 268, ICON_SCREEN_OFF, "Apagar a tela agora", C_TXT, off_now_btn_cb, NULL);

    // Wi-Fi
    section(st_body, "WI-FI");
    c = card_box(st_body, 0, 0, 440, 216);
    static const char *nkeys[4] = {"Rede", "Sinal", "Endereço IP", "Nome na rede"};
    kv_rows(c, 12, nkeys, 4, st_net_vals);
    wide_button(c, 158, ICON_WIFI, "Trocar rede Wi-Fi", C_TXT, wifi_btn_cb, &st_net_btn_lbl);
    lv_obj_t *hint = label(st_body, &font_ui_14, C_DIM, 0, 0);
    lv_obj_set_width(hint, 436);
    lv_obj_set_style_pad_left(hint, 4, 0);
    lv_label_set_long_mode(hint, LV_LABEL_LONG_WRAP);
    lv_label_set_text(hint, "Trocar rede abre a rede própria da placa para você escolher outra pelo celular. "
                            "A rede salva só é substituída quando a nova funcionar. Sem a tela: segure o botão "
                            "BOOT por 5 s para apagar o Wi-Fi salvo.");

    // Sobre e atualização pela rede
    section(st_body, "SOBRE E ATUALIZAÇÃO");
    c = card_box(st_body, 0, 0, 440, 8 + 5 * 36 + 4);
    static const char *akeys[5] = {"Versão", "Compilada em", "Ligada há", "Atualizar em", "Senha"};
    kv_rows(c, 8, akeys, 5, st_about);
    lv_obj_add_flag(st_about[4], LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_ext_click_area(st_about[4], 14);
    lv_obj_add_event_cb(st_about[4], ota_pass_cb, LV_EVENT_CLICKED, NULL);
    st_ota_note = label(st_body, &font_ui_14, C_OK, 0, 0);
    lv_obj_set_width(st_ota_note, 436);
    lv_obj_set_style_pad_left(st_ota_note, 4, 0);
    lv_label_set_long_mode(st_ota_note, LV_LABEL_LONG_WRAP);
    lv_obj_add_flag(st_ota_note, LV_OBJ_FLAG_HIDDEN);
    hint = label(st_body, &font_ui_14, C_DIM, 0, 0);
    lv_obj_set_width(hint, 436);
    lv_obj_set_style_pad_left(hint, 4, 0);
    lv_label_set_long_mode(hint, LV_LABEL_LONG_WRAP);
    lv_label_set_text(hint, "Para atualizar sem cabo: na Arduino IDE escolha a porta de rede \"claude-monitor\" em "
                            "Ferramentas > Porta, ou abra o endereço acima no navegador e envie o .bin exportado. "
                            "Se a versão nova não iniciar, a placa volta sozinha para esta.");

    lv_slider_set_value(st_bright_sl, bright_awake, LV_ANIM_OFF);
    bright_show();
    lv_obj_add_flag(st_scr, LV_OBJ_FLAG_HIDDEN);
}

/* ---------- configurar o Wi-Fi (ponto de acesso da placa) ---------- */

static lv_obj_t *wp_scr, *wp_qr, *wp_ssid, *wp_pass, *wp_url, *wp_st_icon, *wp_spin, *wp_st_lbl, *wp_cancel, *wp_cancel_lbl, *wp_foot;
static char wp_qr_text[96] = "";

static bool setup_visible(void) { return wp_scr && !lv_obj_has_flag(wp_scr, LV_OBJ_FLAG_HIDDEN); }

static void wp_cancel_cb(lv_event_t *e) {
    (void)e;
    if (action_cb) action_cb(UI_ACT_WIFI_CANCEL);
}

// Texto do QR de Wi-Fi (padrão lido pela câmera do Android e do iPhone).
static void qr_escape(char *out, size_t n, size_t *o, const char *s) {
    for (; *s && *o + 2 < n; s++) {
        if (strchr("\\;,:\"", *s)) out[(*o)++] = '\\';
        out[(*o)++] = *s;
    }
    out[*o] = 0;
}

static void make_setup(lv_obj_t *scr) {
    wp_scr = box(scr, 0, 0, W, W, C_BG);
    lv_obj_add_flag(wp_scr, LV_OBJ_FLAG_CLICKABLE);   // o toque não passa para as telas de baixo
    icon(wp_scr, &font_icon_28, ICON_WIFI, C_ACC, 20, 18);
    lv_label_set_text(label(wp_scr, &font_ui_26b, C_TXT, 62, 15), "Configurar o Wi-Fi");
    lv_obj_t *sub = label(wp_scr, &font_ui_14, C_DIM, 20, 56);
    lv_obj_set_width(sub, 440);
    lv_label_set_long_mode(sub, LV_LABEL_LONG_WRAP);
    lv_label_set_text(sub, "A placa abriu uma rede própria. Entre nela pelo celular e escolha o seu Wi-Fi.");

    lv_obj_t *qbox = box(wp_scr, 20, 98, 200, 200, 0xffffff);
    lv_obj_set_style_radius(qbox, 12, 0);
    wp_qr = lv_qrcode_create(qbox, 176, lv_color_hex(0x141413), lv_color_hex(0xffffff));
    lv_obj_center(wp_qr);

    lv_coord_t x = 240;
    lv_label_set_text(label(wp_scr, &font_ui_14, C_DIM, x, 98), "1. Leia o código ou entre na rede");
    wp_ssid = label(wp_scr, &font_ui_18b, C_TXT, x, 118);
    lv_obj_set_width(wp_ssid, 220);
    lv_label_set_long_mode(wp_ssid, LV_LABEL_LONG_DOT);
    lv_label_set_text(label(wp_scr, &font_ui_14, C_DIM, x, 146), "senha");
    wp_pass = label(wp_scr, &font_ui_18b, C_ACC, x + 46, 142);
    lv_obj_t *l2 = label(wp_scr, &font_ui_14, C_DIM, x, 182);
    lv_obj_set_width(l2, 220);
    lv_label_set_long_mode(l2, LV_LABEL_LONG_WRAP);
    lv_label_set_text(l2, "2. A página abre sozinha. Se não abrir, acesse");
    wp_url = label(wp_scr, &font_ui_18b, C_TXT, x, 220);
    lv_obj_t *l3 = label(wp_scr, &font_ui_14, C_DIM, x, 252);
    lv_obj_set_width(l3, 220);
    lv_label_set_long_mode(l3, LV_LABEL_LONG_WRAP);
    lv_label_set_text(l3, "3. Escolha sua rede e digite a senha.");

    lv_obj_t *st = card_box(wp_scr, 20, 314, 440, 80);
    wp_st_icon = icon(st, &font_icon_28, ICON_PHONE, C_ACC, 16, 24);
    wp_spin = lv_spinner_create(st, 1000, 60);
    lv_obj_set_size(wp_spin, 30, 30);
    lv_obj_set_pos(wp_spin, 15, 24);
    lv_obj_set_style_arc_width(wp_spin, 4, LV_PART_MAIN);
    lv_obj_set_style_arc_width(wp_spin, 4, LV_PART_INDICATOR);
    lv_obj_set_style_arc_color(wp_spin, lv_color_hex(C_TILE), LV_PART_MAIN);
    lv_obj_set_style_arc_color(wp_spin, lv_color_hex(C_ACC), LV_PART_INDICATOR);
    lv_obj_add_flag(wp_spin, LV_OBJ_FLAG_HIDDEN);
    wp_st_lbl = label(st, &font_ui_18, C_TXT, 60, 0);
    lv_obj_set_width(wp_st_lbl, 440 - 60 - 14);
    lv_label_set_long_mode(wp_st_lbl, LV_LABEL_LONG_WRAP);
    lv_obj_align(wp_st_lbl, LV_ALIGN_LEFT_MID, 60, 0);

    wp_cancel = button(wp_scr, 20, 408, 440, 54, C_CARD);
    lv_obj_set_style_border_width(wp_cancel, 1, 0);
    lv_obj_set_style_border_color(wp_cancel, lv_color_hex(C_LINE), 0);
    lv_obj_add_event_cb(wp_cancel, wp_cancel_cb, LV_EVENT_CLICKED, NULL);
    wp_cancel_lbl = label(wp_cancel, &font_ui_18, C_TXT, 0, 0);
    lv_label_set_long_mode(wp_cancel_lbl, LV_LABEL_LONG_DOT);
    lv_obj_set_width(wp_cancel_lbl, 400);
    lv_obj_set_style_text_align(wp_cancel_lbl, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_center(wp_cancel_lbl);
    wp_foot = label(wp_scr, &font_ui_14, C_DIM, 0, 424);
    lv_obj_set_width(wp_foot, W);
    lv_obj_set_style_text_align(wp_foot, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_add_flag(wp_scr, LV_OBJ_FLAG_HIDDEN);
}

static void wp_render(void) {
    const UiNet *n = &NET;
    char t[260];
    set_text(wp_ssid, n->ap_ssid);
    set_text(wp_pass, n->ap_pass);
    snprintf(t, sizeof(t), "http://%s", n->ap_ip[0] ? n->ap_ip : "192.168.4.1");
    set_text(wp_url, t);
    size_t o = 0;
    o += snprintf(t, sizeof(t), "WIFI:T:WPA;S:");
    qr_escape(t, sizeof(t), &o, n->ap_ssid);
    o += snprintf(t + o, sizeof(t) - o, ";P:");
    qr_escape(t, sizeof(t), &o, n->ap_pass);
    snprintf(t + o, sizeof(t) - o, ";;");
    if (strcmp(t, wp_qr_text)) {
        snprintf(wp_qr_text, sizeof(wp_qr_text), "%s", t);
        lv_qrcode_update(wp_qr, wp_qr_text, strlen(wp_qr_text));
    }

    const char *ic = ICON_PHONE;
    uint32_t col = C_ACC, tcol = C_TXT;
    bool spin = false;
    switch (n->setup) {
    case UI_SETUP_PHONE:
        snprintf(t, sizeof(t), "Celular conectado. A página não abriu? Desligue os dados móveis do celular e acesse %s", n->ap_ip[0] ? n->ap_ip : "192.168.4.1");
        col = C_OK;
        break;
    case UI_SETUP_TESTING:
        snprintf(t, sizeof(t), "Testando a rede \"%s\"...", n->try_ssid);
        spin = true;
        break;
    case UI_SETUP_FAILED:
        snprintf(t, sizeof(t), "%s", n->msg[0] ? n->msg : "Não conectou. Confira a senha e tente de novo.");
        ic = ICON_ERROR; col = tcol = C_BAD;
        break;
    case UI_SETUP_DONE:
        snprintf(t, sizeof(t), "Conectado em \"%s\"! IP %s. Pode voltar o celular para a sua rede.", n->try_ssid[0] ? n->try_ssid : n->ssid, n->ip);
        ic = ICON_CHECK; col = tcol = C_OK;
        break;
    default:
        if (n->msg[0]) { snprintf(t, sizeof(t), "%s", n->msg); col = tcol = C_WARN; ic = ICON_WIFI_OFF; }
        else snprintf(t, sizeof(t), "Esperando o celular entrar na rede da placa.");
        break;
    }
    set_text(wp_st_lbl, t);
    set_text_color(wp_st_lbl, tcol);
    set_text(wp_st_icon, ic);
    set_text_color(wp_st_icon, col);
    set_hidden(wp_st_icon, spin);
    set_hidden(wp_spin, !spin);

    bool cancel = n->can_cancel && n->setup != UI_SETUP_DONE;
    set_hidden(wp_cancel, !cancel);
    set_hidden(wp_foot, cancel);
    if (cancel) {
        snprintf(t, sizeof(t), "Cancelar e voltar para \"%s\"", n->ssid);
        set_text(wp_cancel_lbl, t);
    }
    snprintf(t, sizeof(t), "Depois de conectar, a placa atende em %s", n->host[0] ? n->host : "claude-monitor.local");
    set_text(wp_foot, t);
}


/* ---------- atualização pela rede (tela cheia, por cima de tudo) ---------- */

static lv_obj_t *ota_icon, *ota_title, *ota_sub, *ota_bar, *ota_pct, *ota_foot;
static Mascot *mascot_ota;
static int ota_phase = UI_OTA_HIDDEN;

static void ota_tap_cb(lv_event_t *e) {
    (void)e;
    if (ota_phase == UI_OTA_FAILED) ui_ota_progress(UI_OTA_HIDDEN, 0, NULL);
}

static void make_ota(void) {
    ota_scr = box(lv_layer_top(), 0, 0, W, W, C_BG);
    lv_obj_add_flag(ota_scr, LV_OBJ_FLAG_CLICKABLE);   // toques não passam para a tela de baixo
    lv_obj_clear_flag(ota_scr, (lv_obj_flag_t)(LV_OBJ_FLAG_GESTURE_BUBBLE | LV_OBJ_FLAG_EVENT_BUBBLE));
    lv_obj_add_event_cb(ota_scr, ota_tap_cb, LV_EVENT_CLICKED, NULL);
    mascot_ota = mascot_create(ota_scr, 14, (W - 122) / 2, 44);
    mascot_set_state(mascot_ota, MASCOT_WORKING);
    mascot_set_active(mascot_ota, false);   // parado: durante a gravação, quanto menos redesenho melhor
    ota_title = label(ota_scr, &font_ui_26b, C_TXT, 0, 214);
    lv_obj_set_width(ota_title, W);
    lv_obj_set_style_text_align(ota_title, LV_TEXT_ALIGN_CENTER, 0);
    ota_sub = label(ota_scr, &font_ui_18, C_DIM, 40, 254);
    lv_obj_set_width(ota_sub, W - 80);
    lv_obj_set_style_text_align(ota_sub, LV_TEXT_ALIGN_CENTER, 0);
    lv_label_set_long_mode(ota_sub, LV_LABEL_LONG_WRAP);
    ota_bar = make_bar(ota_scr, 50, 318, W - 100, 16);
    lv_obj_set_style_anim_time(ota_bar, 0, LV_PART_MAIN);   // sem animação: só redesenha quando muda 1%
    ota_icon = icon(ota_scr, &font_icon_28, ICON_CHECK, C_OK, 0, 350);
    ota_pct = label(ota_scr, &font_ui_32b, C_TXT, 0, 348);
    lv_obj_set_width(ota_pct, W);
    lv_obj_set_style_text_align(ota_pct, LV_TEXT_ALIGN_CENTER, 0);
    ota_foot = label(ota_scr, &font_ui_14, C_DIM, 30, 420);
    lv_obj_set_width(ota_foot, W - 60);
    lv_obj_set_style_text_align(ota_foot, LV_TEXT_ALIGN_CENTER, 0);
    lv_label_set_long_mode(ota_foot, LV_LABEL_LONG_WRAP);
    lv_obj_add_flag(ota_icon, LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_flag(ota_scr, LV_OBJ_FLAG_HIDDEN);
}

void ui_ota_progress(int phase, int pct, const char *msg) {
    if (!ota_scr) return;
    if (pct < 0) pct = 0;
    if (pct > 100) pct = 100;
    int was = ota_phase;
    ota_phase = phase;
    if (phase == UI_OTA_HIDDEN) {
        set_hidden(ota_scr, true);
        update_mascots();
        return;
    }
    char t[16];
    if (phase == UI_OTA_RUNNING) {
        if (was != UI_OTA_RUNNING) {
            set_text(ota_title, "Atualizando o firmware");
            set_text(ota_foot, "Não desligue a placa. Ela reinicia sozinha no fim.");
            set_text_color(ota_title, C_TXT);
            set_text_color(ota_sub, C_DIM);
            lv_obj_set_style_bg_color(ota_bar, lv_color_hex(C_ACC), LV_PART_INDICATOR);
            mascot_set_worry(mascot_ota, 0);
            set_hidden(ota_icon, true);
            set_hidden(ota_pct, false);
        }
        if (msg) set_text(ota_sub, msg);
        snprintf(t, sizeof(t), "%d%%", pct);
        set_text(ota_pct, t);
        if (lv_bar_get_value(ota_bar) != pct * 10) lv_bar_set_value(ota_bar, pct * 10, LV_ANIM_OFF);
    } else if (phase == UI_OTA_DONE) {
        set_text(ota_title, "Atualizado!");
        set_text(ota_sub, "Reiniciando com a versão nova...");
        set_text(ota_foot, "Se ela não iniciar, a placa volta sozinha para a versão anterior.");
        lv_obj_set_style_bg_color(ota_bar, lv_color_hex(C_OK), LV_PART_INDICATOR);
        lv_bar_set_value(ota_bar, 1000, LV_ANIM_OFF);
        set_hidden(ota_pct, true);
        lv_label_set_text(ota_icon, ICON_CHECK);
        set_text_color(ota_icon, C_OK);
        lv_obj_align(ota_icon, LV_ALIGN_TOP_MID, 0, 350);
        set_hidden(ota_icon, false);
    } else {   // falhou
        set_text(ota_title, "A atualização não deu certo");
        set_text(ota_sub, msg ? msg : "");
        set_text_color(ota_sub, C_CRIT_TXT);
        set_text(ota_foot, "A versão atual continua funcionando. Toque para fechar.");
        lv_obj_set_style_bg_color(ota_bar, lv_color_hex(C_BAD), LV_PART_INDICATOR);
        if (lv_bar_get_value(ota_bar) != pct * 10) lv_bar_set_value(ota_bar, pct * 10, LV_ANIM_OFF);
        set_hidden(ota_pct, true);
        lv_label_set_text(ota_icon, ICON_ERROR);
        set_text_color(ota_icon, C_BAD);
        lv_obj_align(ota_icon, LV_ALIGN_TOP_MID, 0, 350);
        set_hidden(ota_icon, false);
        mascot_set_worry(mascot_ota, 2);
    }
    if (was == UI_OTA_HIDDEN) {
        set_hidden(ota_scr, false);
        saver_wake();          // acende a tela se estava no protetor ou apagada
        set_hidden(sv_shield, true);
        update_mascots();      // robôs das outras telas param
    }
}

void ui_set_ota_info(const UiOtaInfo *o) {
    OTA = *o;
    st_render();
}

/* ---------- API ---------- */

void ui_set_clock(uint32_t (*ms_fn)(void)) { clock_ms = ms_fn; }
void ui_set_refresh_cb(void (*cb)(void)) { refresh_cb = cb; }
void ui_set_alert_cb(void (*cb)(int kind)) { alert_cb = cb; }
void ui_set_backlight_cb(void (*cb)(int permille)) { backlight_cb = cb; bl_pct = -1; bl_apply(bl_level); }
void ui_set_settings_cb(void (*cb)(const UiSettings *s)) { settings_cb = cb; }
void ui_set_action_cb(void (*cb)(int action)) { action_cb = cb; }
void ui_set_version(const char *v) { snprintf(fw_version, sizeof(fw_version), "%s", v ? v : ""); st_render(); }

void ui_set_settings(const UiSettings *v) {
    int b = v->bright_pct;
    bright_awake = b < BRIGHT_MIN ? BRIGHT_MIN : b > 100 ? 100 : b;
    saver_after_s = nearest(SAVER_CHOICES, 5, v->saver_min < 0 ? 0 : v->saver_min) * 60;
    saver_off_s = nearest(OFF_CHOICES, 4, v->off_min < 0 ? 0 : v->off_min) * 60;
    if (st_scr) {
        lv_slider_set_value(st_bright_sl, bright_awake, LV_ANIM_OFF);
        bright_show();
        seg_paint(&seg_saver);
        seg_paint(&seg_off);
    }
    if (sv_stage == SV_AWAKE && !lv_anim_get(&bl_level, bl_anim_cb)) bl_apply(pct_to_level(bright_awake));
}

void ui_set_net(const UiNet *n) {
    bool was = NET.mode == UI_NET_SETUP;
    NET = *n;
    if (!D) return;
    // Mesmo texto que o .ino põe em MonitorData.net_info (selo do canto e aba Detalhes).
    if (n->mode == UI_NET_SETUP) snprintf(D->net_info, sizeof(D->net_info), "configurando Wi-Fi");
    else if (n->mode == UI_NET_ONLINE) snprintf(D->net_info, sizeof(D->net_info), "IP %s", n->ip);
    else if (n->ssid[0]) snprintf(D->net_info, sizeof(D->net_info), "sem Wi-Fi (%s)", n->ssid);
    else snprintf(D->net_info, sizeof(D->net_info), "sem Wi-Fi");
    render();
    st_render();
    if (!wp_scr) return;
    bool now = n->mode == UI_NET_SETUP;
    if (now) wp_render();
    if (now && !was) {
        st_close(false);
        close_detail();
        set_hidden(wp_scr, false);
        saver_wake();
    } else if (!now && was) {
        set_hidden(wp_scr, true);
    }
    update_mascots();
}

int ui_saver_state(void) { return sv_stage == SV_SAVER || sv_stage == SV_ENTERING ? 1 : sv_stage == SV_OFF ? 2 : 0; }

void ui_set_data(const MonitorData *d) {
    if (!D) return;
    *D = *d;
    render();
    detect_changes();
    saver_check();   // sessão começou a trabalhar, aprovação ou aviso: acorda na hora
}

void ui_create(void) {
    D = (MonitorData *)ui_big_calloc(sizeof(MonitorData));
    lv_obj_t *scr = lv_scr_act();
    lv_obj_set_style_bg_color(scr, lv_color_hex(C_BG), 0);
    lv_obj_set_style_bg_opa(scr, LV_OPA_COVER, 0);
    lv_obj_clear_flag(scr, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_event_cb(scr, gesture_cb, LV_EVENT_GESTURE, NULL);

    // Cabeçalho
    mascot_small = mascot_create(scr, 6, 10, 2);
    lv_obj_t *title = label(scr, &font_ui_26b, C_TXT, 68, 14);
    lv_label_set_text(title, "Claude Monitor");
    lv_obj_t *gear = card_box(scr, W - 14 - 50, 10, 50, 50);
    lv_obj_set_style_bg_color(gear, lv_color_hex(C_LINE), LV_STATE_PRESSED);
    lv_obj_add_flag(gear, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_ext_click_area(gear, 10);
    lv_obj_add_event_cb(gear, st_open_cb, LV_EVENT_CLICKED, NULL);
    lv_obj_center(icon(gear, &font_icon_22, ICON_SETTINGS, C_DIM, 0, 0));
    badge = label(scr, &font_ui_14, C_DIM, W - 14 - 50 - 12 - 150, 13);
    // Largura pelo conteúdo, presa à direita: a cada segundo só o texto em si é redesenhado.
    lv_obj_set_style_text_align(badge, LV_TEXT_ALIGN_RIGHT, 0);
    lv_obj_align(badge, LV_ALIGN_TOP_RIGHT, -(14 + 50 + 12), 13);
    lv_obj_add_flag(badge, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_ext_click_area(badge, 12);
    lv_obj_add_event_cb(badge, badge_cb, LV_EVENT_CLICKED, NULL);

    // Visão geral
    lv_obj_t *p = panels[0] = panel(scr);
    lv_label_set_text(label(p, &font_ui_18, C_TXT, 20, 2), "5 horas");
    bar5 = make_bar(p, 112, 8, 266, 12);
    pct5 = label(p, &font_ui_18b, C_TXT, 390, 1);
    lv_obj_set_width(pct5, 70);
    lv_obj_set_style_text_align(pct5, LV_TEXT_ALIGN_RIGHT, 0);
    sub5 = label(p, &font_ui_14, C_DIM, 112, 23);

    lv_label_set_text(label(p, &font_ui_18, C_TXT, 20, 48), "Semana");
    bar7 = make_bar(p, 112, 54, 266, 12);
    pct7 = label(p, &font_ui_18b, C_TXT, 390, 47);
    lv_obj_set_width(pct7, 70);
    lv_obj_set_style_text_align(pct7, LV_TEXT_ALIGN_RIGHT, 0);
    sub7 = label(p, &font_ui_14, C_DIM, 112, 69);

    const char *cnames[3] = {"Execuções", "Máquinas", "Pendente"};
    const char *cicons[3] = {ICON_LAYERS, ICON_LAPTOP, ICON_CLOCK};
    lv_obj_t **cvals[3] = {&cnt_runs, &cnt_machines, &cnt_pend};
    const lv_coord_t RY = 88;   // linha dos contadores / do GPT
    cnt_row = box(p, 0, RY, W, 64, C_BG);
    lv_obj_set_style_bg_opa(cnt_row, LV_OPA_TRANSP, 0);
    lv_obj_clear_flag(cnt_row, LV_OBJ_FLAG_CLICKABLE);
    for (int i = 0; i < 3; i++) {
        lv_coord_t x = 20 + i * 147;
        lv_obj_t *ic = icon(cnt_row, &font_icon_28, cicons[i], C_ACC, x + 14, 104 - RY);
        if (i == 2) cnt_pend_icon = ic;
        *cvals[i] = label(cnt_row, &font_ui_32b, C_TXT, x + 54, 90 - RY);
        lv_label_set_text(label(cnt_row, &font_ui_14, C_DIM, x + 54, 128 - RY), cnames[i]);
        if (i) box(cnt_row, x - 2, 98 - RY, 1, 44, C_LINE);
    }

    // Limites do GPT: etiqueta à esquerda e duas colunas (5 horas, semana) com barra e quando reinicia.
    gpt_row = box(p, 0, RY, W, 64, C_BG);
    lv_obj_set_style_bg_opa(gpt_row, LV_OPA_TRANSP, 0);
    lv_obj_clear_flag(gpt_row, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_t *gtag = box(gpt_row, 20, 18, 62, 28, C_BG);
    lv_obj_set_style_bg_color(gtag, lv_color_mix(lv_color_hex(C_GPT), lv_color_hex(C_CARD), 48), 0);
    lv_obj_set_style_radius(gtag, 8, 0);
    lv_obj_center(label(gtag, &font_ui_18b, C_GPT, 0, 0));
    lv_label_set_text(lv_obj_get_child(gtag, 0), "GPT");
    const char *gnames[2] = {"5 horas", "Semana"};
    for (int i = 0; i < 2; i++) {
        lv_coord_t x = 100 + i * 184, cw = 168;
        lv_label_set_text(label(gpt_row, &font_ui_14, C_DIM, x, 4), gnames[i]);
        gpt_pct[i] = label(gpt_row, &font_ui_18b, C_TXT, x + cw - 70, 0);
        lv_obj_set_width(gpt_pct[i], 70);
        lv_obj_set_style_text_align(gpt_pct[i], LV_TEXT_ALIGN_RIGHT, 0);
        gpt_bar[i] = make_bar(gpt_row, x, 27, cw, 10);
        lv_obj_set_style_bg_color(gpt_bar[i], lv_color_hex(C_GPT), LV_PART_INDICATOR);
        gpt_sub[i] = label(gpt_row, &font_ui_14, C_DIM, x, 42);
        lv_label_set_long_mode(gpt_sub[i], LV_LABEL_LONG_DOT);
        lv_obj_set_size(gpt_sub[i], cw, font_ui_14.line_height);
        if (i) box(gpt_row, x - 9, 8, 1, 48, C_LINE);
    }
    lv_obj_add_flag(gpt_row, LV_OBJ_FLAG_HIDDEN);
    for (int i = 0; i < 3; i++) ov_cards[i] = make_card(p, 156 + i * 64, i);
    mascot_big = mascot_create(p, 14, (W - 122) / 2, 158);
    ov_empty = label(p, &font_ui_14, C_DIM, 0, 300);
    lv_obj_set_width(ov_empty, W);
    lv_obj_set_style_text_align(ov_empty, LV_TEXT_ALIGN_CENTER, 0);
    lv_label_set_text(ov_empty, "Nenhuma sessão do Claude Code ativa");

    banner = card_box(p, 20, 290, 440, 50);
    lv_obj_set_style_bg_color(banner, lv_color_hex(C_BAN_BG), 0);
    lv_obj_set_style_border_color(banner, lv_color_hex(C_BAN_LINE), 0);
    icon(banner, &font_icon_22, ICON_ALERT, C_BAN_TXT, 14, 13);
    banner_lbl = label(banner, &font_ui_18, C_BAN_TXT, 48, 13);
    lv_label_set_long_mode(banner_lbl, LV_LABEL_LONG_DOT);
    lv_obj_set_size(banner_lbl, 440 - 48 - 14, font_ui_18.line_height);  // altura fixa: texto longo vira "..."
    lv_obj_add_flag(banner, LV_OBJ_FLAG_HIDDEN);

    // Faixa de aviso de contexto/limite (mesmo lugar; toque fecha)
    wbanner = card_box(p, 20, 290, 440, 50);
    lv_obj_set_style_bg_color(wbanner, lv_color_hex(C_BAN_BG), 0);
    lv_obj_set_style_border_color(wbanner, lv_color_hex(C_BAN_LINE), 0);
    lv_obj_add_flag(wbanner, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(wbanner, wbanner_cb, LV_EVENT_CLICKED, NULL);
    wbanner_icon = icon(wbanner, &font_icon_22, ICON_ALERT, C_BAN_TXT, 14, 13);
    wbanner_lbl = label(wbanner, &font_ui_18, C_BAN_TXT, 48, 13);
    lv_label_set_long_mode(wbanner_lbl, LV_LABEL_LONG_DOT);
    lv_obj_set_size(wbanner_lbl, 440 - 48 - 14, font_ui_18.line_height);
    lv_obj_add_flag(wbanner, LV_OBJ_FLAG_HIDDEN);

    // Execuções
    p = panels[1] = panel(scr);
    // Com várias máquinas a lista passa da altura da aba: rola na vertical (o deslize lateral troca de aba).
    lv_obj_add_flag(p, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_scroll_dir(p, LV_DIR_VER);
    lv_obj_set_scrollbar_mode(p, LV_SCROLLBAR_MODE_ACTIVE);
    lv_obj_set_style_pad_bottom(p, 8, 0);
    for (int k = 0; k < MON_MAX_MACHINES; k++) {
        mh_box[k] = box(p, 20, 0, 440, MH_H, C_BG);
        lv_obj_set_style_bg_opa(mh_box[k], LV_OPA_TRANSP, 0);
        lv_obj_clear_flag(mh_box[k], LV_OBJ_FLAG_CLICKABLE);
        mh_dot[k] = box(mh_box[k], 4, 9, 10, 10, C_DIM);
        lv_obj_set_style_radius(mh_dot[k], LV_RADIUS_CIRCLE, 0);
        mh_name[k] = label(mh_box[k], &font_ui_18b, C_TXT, 22, 2);
        lv_label_set_long_mode(mh_name[k], LV_LABEL_LONG_DOT);
        lv_obj_set_width(mh_name[k], 250);
        mh_info[k] = label(mh_box[k], &font_ui_14, C_DIM, 440 - 4 - 170, 6);
        lv_obj_set_width(mh_info[k], 170);
        lv_obj_set_style_text_align(mh_info[k], LV_TEXT_ALIGN_RIGHT, 0);
        box(mh_box[k], 0, MH_H - 1, 440, 1, C_LINE);
        lv_obj_add_flag(mh_box[k], LV_OBJ_FLAG_HIDDEN);
    }
    for (int i = 0; i < MON_MAX_RUNS; i++) run_cards[i] = make_card(p, 8 + i * 66, i);
    runs_empty = label(p, &font_ui_14, C_DIM, 0, 150);
    lv_obj_set_width(runs_empty, W);
    lv_obj_set_style_text_align(runs_empty, LV_TEXT_ALIGN_CENTER, 0);
    lv_label_set_text(runs_empty, "Nenhuma sessão do Claude Code ativa");
    lv_obj_add_flag(p, LV_OBJ_FLAG_HIDDEN);

    // Consumo
    p = panels[2] = panel(scr);
    lv_obj_add_flag(p, LV_OBJ_FLAG_HIDDEN);
    make_consumo(p);

    // Menu inferior: barra arredondada com a aba ativa em destaque (o destaque desliza)
    lv_obj_t *tb = card_box(scr, 12, TAB_Y, 3 * TAB_W, TAB_H);
    lv_obj_set_style_radius(tb, 16, 0);
    for (int i = 0; i < 2; i++) tab_divs[i] = box(tb, (i + 1) * TAB_W - 1, 14, 1, TAB_H - 30, C_LINE);
    set_hidden(tab_divs[0], true);
    tab_ind = box(tb, 3, 3, TAB_W - 6, TAB_H - 8, C_TAB_ON);
    lv_obj_set_style_radius(tab_ind, 13, 0);
    lv_obj_clear_flag(tab_ind, LV_OBJ_FLAG_CLICKABLE);
    const char *tnames[3] = {"Visão geral", "Execuções", "Consumo"};
    const char *ticons[3] = {ICON_HOME, ICON_LIST, ICON_CHART};
    for (int i = 0; i < 3; i++) {
        lv_obj_t *b = tabs[i] = box(tb, i * TAB_W, 0, TAB_W, TAB_H - 2, C_BG);
        lv_obj_set_style_bg_opa(b, LV_OPA_TRANSP, 0);
        lv_obj_add_flag(b, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_add_event_cb(b, tab_cb, LV_EVENT_CLICKED, (void *)(intptr_t)i);
        lv_obj_t *row = lv_obj_create(b);
        lv_obj_remove_style_all(row);
        lv_obj_set_size(row, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
        lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
        lv_obj_set_flex_align(row, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
        lv_obj_set_style_pad_column(row, 8, 0);
        lv_obj_clear_flag(row, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_center(row);
        tab_icons[i] = icon(row, &font_icon_18, ticons[i], C_DIM, 0, 0);
        tab_lbls[i] = label(row, &font_ui_18, C_DIM, 0, 0);
        lv_label_set_text(tab_lbls[i], tnames[i]);
        tab_style(i, i == 0);
    }

    make_detail(scr);   // por cima das abas
    make_settings(scr); // engrenagem no cabeçalho
    make_setup(scr);    // configurar o Wi-Fi: por cima de tudo
    saver_create();    // camada de cima, abaixo da moldura de alerta
    make_ota();        // atualização: acima do protetor

    // Moldura de alerta, acima de tudo (camada superior)
    lv_obj_t *top = lv_layer_top();
    const lv_coord_t fw = 5;
    lv_coord_t fr[4][4] = {{0, 0, W, fw}, {0, W - fw, W, fw}, {0, 0, fw, W}, {W - fw, 0, fw, W}};
    for (int i = 0; i < 4; i++) {
        frame[i] = box(top, fr[i][0], fr[i][1], fr[i][2], fr[i][3], C_WARN);
        lv_obj_clear_flag(frame[i], LV_OBJ_FLAG_CLICKABLE);
        lv_obj_add_flag(frame[i], LV_OBJ_FLAG_HIDDEN);
    }

    render();
    lv_timer_create(tick_cb, 1000, NULL);
}
