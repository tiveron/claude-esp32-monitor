// Mascote do Claude Monitor: robozinho coral feito de retângulos arredondados, círculos e arcos.
// Uma única lv_anim por mascote (ciclo de 4,8 s) move tudo; cada propriedade só é alterada
// quando muda de verdade, assim a LVGL redesenha só o pedacinho que mexeu.
#include "mascot.h"
#include <stdlib.h>

LV_FONT_DECLARE(font_ui_14);
LV_FONT_DECLARE(font_ui_18b);

#define M_HEAD    0xd97757
#define M_DARK    0xb35b3e
#define M_VISOR   0x221915
#define M_CHEEK   0xf3a98d
#define M_SLEEP   0xf1cdbb
#define M_BALL    0xf0906c
#define M_OK      0x5fd17a
#define M_WARN    0xe8a33d
#define M_ALERT1  0xf08a2c   // preocupado: laranja
#define M_ALERT2  0xe0604f   // preocupado: vermelho
#define M_DROP    0x8cc8f0
#define M_SHADOW  0x0c0c0b

#define CYCLE_MS 4800

struct Mascot {
    int s, state, worry;
    bool active;
    lv_obj_t *root, *body, *ball, *visor, *eye[2], *glint[2], *arc[2], *dot[3], *z, *brow[2], *drop;
    lv_point_t brow_pts[2][2];
    lv_coord_t z_y0, top;   // top: folga em cima para a respiração não cortar a antena
};

static const int EYE_CX[2] = {54, 86};
static const int EYE_CY = 70;

static lv_coord_t sc(const Mascot *m, int v) { return (lv_coord_t)((v * m->s + 8) / 16); }
static lv_coord_t sc1(const Mascot *m, int v) { lv_coord_t r = sc(m, v); return r < 1 ? 1 : r; }

static lv_obj_t *shape(lv_obj_t *parent, const Mascot *m, int x, int y, int w, int h, int radius, uint32_t col) {
    lv_obj_t *o = lv_obj_create(parent);
    lv_obj_remove_style_all(o);
    lv_obj_set_pos(o, sc(m, x), sc(m, y));
    lv_obj_set_size(o, sc1(m, w), sc1(m, h));
    lv_obj_set_style_radius(o, radius < 0 ? LV_RADIUS_CIRCLE : sc(m, radius), 0);
    lv_obj_set_style_bg_color(o, lv_color_hex(col), 0);
    lv_obj_set_style_bg_opa(o, LV_OPA_COVER, 0);
    lv_obj_clear_flag(o, (lv_obj_flag_t)(LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE));
    return o;
}

/* Alterações só quando o valor muda (cada mudança invalida a área do objeto). */
static void set_opa(lv_obj_t *o, lv_opa_t v) {
    if (lv_obj_get_style_bg_opa(o, 0) != v) lv_obj_set_style_bg_opa(o, v, 0);
}
static void set_txt_opa(lv_obj_t *o, lv_opa_t v) {
    if (lv_obj_get_style_text_opa(o, 0) != v) lv_obj_set_style_text_opa(o, v, 0);
}
static void show(lv_obj_t *o, bool on) {
    if (lv_obj_has_flag(o, LV_OBJ_FLAG_HIDDEN) != on) return;
    if (on) lv_obj_clear_flag(o, LV_OBJ_FLAG_HIDDEN);
    else lv_obj_add_flag(o, LV_OBJ_FLAG_HIDDEN);
}
static void set_col(lv_obj_t *o, uint32_t hex) {
    if (lv_obj_get_style_bg_color(o, 0).full != lv_color_hex(hex).full) lv_obj_set_style_bg_color(o, lv_color_hex(hex), 0);
}

// Onda de -1000 a 1000 com o período dado.
static int wave(uint32_t t, uint32_t period) {
    int32_t ang = (int32_t)((t % period) * 360 / period);
    return (int)(lv_trigo_sin((int16_t)ang) * 1000 / LV_TRIGO_SIN_MAX);
}

// Opacidade em degraus de 4. Com degraus de 16 a antena e o "z" mudavam só umas 7 vezes por
// segundo e o pulso parecia travado; são objetos pequenos, redesenhar mais vezes custa pouco.
static lv_opa_t q(int v) {
    if (v < 0) v = 0;
    if (v > 255) v = 255;
    return (lv_opa_t)(v >= 252 ? 255 : v & ~3);
}

static void place_eye(Mascot *m, int i, int w, int h) {
    lv_coord_t pw = sc1(m, w), ph = sc1(m, h);
    lv_obj_set_size(m->eye[i], pw, ph);
    lv_obj_set_pos(m->eye[i], sc(m, EYE_CX[i]) - pw / 2, sc(m, EYE_CY) - ph / 2);
}

// Preocupação vale em todos os estados, menos esperando você (mais urgente).
static int worry_of(const Mascot *m) { return m->state == MASCOT_WAITING ? 0 : m->worry; }
// Dormindo e preocupado: acorda (olhos abertos, sem "z"), mas continua respirando.
static bool sleeping(const Mascot *m) { return m->state == MASCOT_IDLE && !worry_of(m); }

static void tick_cb(void *var, int32_t v) {
    Mascot *m = (Mascot *)var;
    uint32_t t = (uint32_t)v;
    if (worry_of(m)) {
        // Gota de suor escorrendo devagar ao lado do visor (só um objeto pequeno se move).
        uint32_t p = t % 2400;
        lv_obj_set_y(m->drop, (lv_coord_t)(sc(m, 40) + (lv_coord_t)(p * sc1(m, 14) / 2400)));
        set_opa(m->drop, q(p < 1600 ? 230 : (int)((2400 - p) * 230 / 800)));
    }
    switch (m->state) {
    case MASCOT_IDLE: {
        // Respira: sobe e desce devagar; a antena pulsa suave; um "z" sobe e some.
        int w = wave(t, 2400);
        lv_coord_t amp = sc1(m, 4);
        lv_obj_set_pos(m->body, 0, (lv_coord_t)(m->top - ((w + 1000) * amp + 1000) / 2000));
        set_opa(m->ball, q(140 + (w + 1000) * 115 / 2000));
        if (!sleeping(m)) break;
        uint32_t p = t % 2400;
        lv_obj_set_y(m->z, (lv_coord_t)(m->z_y0 - (lv_coord_t)(p * sc1(m, 18) / 2400)));
        int o = p < 500 ? (int)(p * 255 / 500) : p > 1500 ? (int)((2400 - p) * 255 / 900) : 255;
        set_txt_opa(m->z, q(o));
        break;
    }
    case MASCOT_WORKING: {
        // Piscada rápida no fim do ciclo; três pontinhos acendendo em sequência; antena pulsando rápido.
        int close = 0;
        if (t >= 4400 && t < 4600) close = (int)(t < 4500 ? t - 4400 : 4600 - t) * 10;  // 0..1000
        int ew = worry_of(m) ? 16 : 14, eh = worry_of(m) ? 20 : 22;
        place_eye(m, 0, ew, eh - (eh - 3) * close / 1000);
        place_eye(m, 1, ew, eh - (eh - 3) * close / 1000);
        int step = (int)(t % 1200) / 300;
        for (int i = 0; i < 3; i++) show(m->dot[i], i < step);
        set_opa(m->ball, q(150 + (wave(t, 800) + 1000) * 105 / 2000));
        break;
    }
    case MASCOT_WAITING: {
        // Antena piscando e um balanço leve de lado a lado.
        set_opa(m->ball, (t % 600) < 320 ? LV_OPA_COVER : LV_OPA_20);
        lv_coord_t amp = sc(m, 4) < 2 ? 2 : sc(m, 4);
        int w = wave(t, 1600);
        lv_obj_set_pos(m->body, (lv_coord_t)((w * amp + (w < 0 ? -500 : 500)) / 1000), m->top);
        break;
    }
    }
}

static void start_anim(Mascot *m) {
    lv_anim_del(m, tick_cb);
    lv_anim_t a;
    lv_anim_init(&a);
    lv_anim_set_var(&a, m);
    lv_anim_set_exec_cb(&a, tick_cb);
    lv_anim_set_values(&a, 0, CYCLE_MS - 1);
    lv_anim_set_time(&a, CYCLE_MS);
    lv_anim_set_path_cb(&a, lv_anim_path_linear);
    lv_anim_set_repeat_count(&a, LV_ANIM_REPEAT_INFINITE);
    lv_anim_start(&a);
}

Mascot *mascot_create(lv_obj_t *parent, int scale, lv_coord_t x, lv_coord_t y) {
    Mascot *m = (Mascot *)calloc(1, sizeof(Mascot));
    m->s = scale;
    m->state = -1;
    m->worry = 0;
    m->active = true;
    m->top = sc1(m, 5);

    m->root = lv_obj_create(parent);
    lv_obj_remove_style_all(m->root);
    lv_obj_set_pos(m->root, x, y);
    lv_obj_set_size(m->root, sc(m, 140), sc(m, 146) + m->top);
    lv_obj_clear_flag(m->root, (lv_obj_flag_t)(LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE));

    if (scale >= 12) lv_obj_set_y(shape(m->root, m, 38, 132, 64, 9, -1, M_SHADOW), sc(m, 132) + m->top);  // sombra no chão (só no grande)

    // Tudo o que respira/balança fica dentro de "body".
    m->body = lv_obj_create(m->root);
    lv_obj_remove_style_all(m->body);
    lv_obj_set_size(m->body, sc(m, 140), sc(m, 130));
    lv_obj_clear_flag(m->body, (lv_obj_flag_t)(LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE));

    shape(m->body, m, 68, 14, 4, 20, 2, M_DARK);         // haste da antena
    m->ball = shape(m->body, m, 62, 2, 16, 16, -1, M_BALL);
    shape(m->body, m, 11, 60, 13, 30, 6, M_DARK);        // orelhinhas
    shape(m->body, m, 116, 60, 13, 30, 6, M_DARK);
    shape(m->body, m, 20, 30, 100, 90, 30, M_HEAD);      // cabeça
    m->visor = shape(m->body, m, 32, 44, 76, 56, 22, M_VISOR);
    for (int i = 0; i < 2; i++) {                         // bochechas claras, meio transparentes
        lv_obj_t *c = shape(m->body, m, i ? 96 : 28, 104, 16, 8, -1, M_CHEEK);
        lv_obj_set_style_bg_opa(c, 150, 0);
    }

    for (int i = 0; i < 2; i++) {
        // Olho dormindo: arco em "U".
        lv_obj_t *a = m->arc[i] = lv_arc_create(m->body);
        lv_obj_remove_style_all(a);
        lv_coord_t d = sc1(m, 20);
        lv_obj_set_size(a, d, d);
        lv_obj_set_pos(a, sc(m, EYE_CX[i]) - d / 2, sc(m, EYE_CY - 6) - d / 2);
        lv_arc_set_bg_angles(a, 0, 0);
        lv_arc_set_angles(a, 25, 155);
        lv_obj_set_style_arc_width(a, sc(m, 4) < 2 ? 2 : sc(m, 4), LV_PART_INDICATOR);
        lv_obj_set_style_arc_color(a, lv_color_hex(M_SLEEP), LV_PART_INDICATOR);
        lv_obj_set_style_arc_rounded(a, true, LV_PART_INDICATOR);
        lv_obj_clear_flag(a, LV_OBJ_FLAG_CLICKABLE);

        m->eye[i] = shape(m->body, m, EYE_CX[i] - 7, EYE_CY - 11, 14, 22, -1, M_OK);
        m->glint[i] = shape(m->eye[i], m, 12, 3, 6, 6, -1, 0xfff4dc);
    }
    for (int i = 0; i < 3; i++) m->dot[i] = shape(m->body, m, 57 + i * 10, 86, 6, 6, -1, M_OK);

    // Sobrancelhas preocupadas: a ponta de dentro levantada (linhas: baratas de desenhar).
    static const int BROW[2][4] = {{42, 56, 62, 50}, {78, 50, 98, 56}};
    for (int i = 0; i < 2; i++) {
        for (int k = 0; k < 2; k++) {
            m->brow_pts[i][k].x = sc(m, BROW[i][k * 2]);
            m->brow_pts[i][k].y = sc(m, BROW[i][k * 2 + 1]);
        }
        lv_obj_t *l = m->brow[i] = lv_line_create(m->body);
        lv_obj_remove_style_all(l);
        lv_line_set_points(l, m->brow_pts[i], 2);
        lv_obj_set_style_line_width(l, sc(m, 4) < 2 ? 2 : sc(m, 4), 0);
        lv_obj_set_style_line_rounded(l, true, 0);
        lv_obj_set_style_line_color(l, lv_color_hex(M_ALERT1), 0);
        lv_obj_clear_flag(l, LV_OBJ_FLAG_CLICKABLE);
    }
    m->drop = shape(m->body, m, 112, 40, 8, 11, -1, M_DROP);  // gota de suor perto da orelha
    lv_obj_set_style_radius(m->drop, sc1(m, 4), 0);

    m->z = lv_label_create(m->root);
    lv_obj_set_style_text_font(m->z, scale >= 12 ? &font_ui_18b : &font_ui_14, 0);
    lv_obj_set_style_text_color(m->z, lv_color_hex(M_SLEEP), 0);
    lv_label_set_text(m->z, "z");
    m->z_y0 = sc(m, 24) + m->top;
    lv_obj_set_pos(m->z, sc(m, 120), m->z_y0);

    mascot_set_state(m, MASCOT_IDLE);
    return m;
}

// Aplica cores, olhos e enfeites conforme estado + preocupação.
static void apply_look(Mascot *m) {
    lv_obj_set_pos(m->body, 0, m->top);
    int w = worry_of(m);
    bool sleep = sleeping(m), work = m->state == MASCOT_WORKING, wait = m->state == MASCOT_WAITING;
    uint32_t wcol = w >= 2 ? M_ALERT2 : M_ALERT1;
    for (int i = 0; i < 2; i++) {
        show(m->arc[i], sleep);
        show(m->eye[i], !sleep);
        show(m->glint[i], wait || w);
        set_col(m->eye[i], w ? wcol : wait ? M_WARN : M_OK);
        if (wait) place_eye(m, i, 24, 24);
        else if (w) place_eye(m, i, 16, 20);
        else place_eye(m, i, 14, 22);
        show(m->brow[i], w > 0);
        if (w && lv_obj_get_style_line_color(m->brow[i], 0).full != lv_color_hex(wcol).full)
            lv_obj_set_style_line_color(m->brow[i], lv_color_hex(wcol), 0);
    }
    show(m->drop, w > 0);
    for (int i = 0; i < 3; i++) show(m->dot[i], false);
    show(m->z, sleep);
    set_col(m->ball, w ? wcol : work ? M_OK : wait ? M_WARN : M_BALL);
    set_opa(m->ball, LV_OPA_COVER);
    if (m->active) start_anim(m);
}

void mascot_set_state(Mascot *m, int state) {
    if (state == m->state) return;
    m->state = state;
    apply_look(m);
}

void mascot_set_worry(Mascot *m, int level) {
    if (level < 0) level = 0;
    if (level > 2) level = 2;
    if (level == m->worry) return;
    m->worry = level;
    apply_look(m);
}

void mascot_set_active(Mascot *m, bool active) {
    if (active == m->active) return;
    m->active = active;
    if (active) start_anim(m);
    else lv_anim_del(m, tick_cb);
}

lv_obj_t *mascot_obj(Mascot *m) { return m->root; }
