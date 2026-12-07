// Diagnóstico da tela: quadros por segundo e tempo de desenho, medidos pela própria LVGL.
// A LVGL chama tela_diag_monitor_cb depois de cada quadro com o tempo gasto (desenho + cópia para o
// quadro da PSRAM) e a área redesenhada. Guardamos um resumo por segundo dos últimos 30 s.
// Página: GET /tela (texto). Fica num .h para a Arduino IDE não gerar protótipos com estes tipos.
#pragma once
#include <Arduino.h>
#include <lvgl.h>

struct TelaSegundo {
    uint32_t at_s;      // segundo (millis/1000) a que se refere
    uint16_t frames;    // quadros desenhados nesse segundo
    uint16_t max_ms;    // quadro mais demorado
    uint32_t sum_ms;    // soma dos tempos (média = sum_ms / frames)
    uint32_t px;        // pixels redesenhados no segundo
};

static const int TELA_HIST = 30;
static TelaSegundo tela_hist[TELA_HIST];   // anel; escrito só pela tarefa da LVGL
static volatile int tela_pos = -1;
static TelaSegundo tela_pior = {};          // segundo com mais quadros desde que ligou (animação mais pesada)
static volatile bool tela_log_pending = false;

static void tela_diag_monitor_cb(lv_disp_drv_t *drv, uint32_t ms, uint32_t px) {
    (void)drv;
    uint32_t s = millis() / 1000;
    int p = tela_pos;
    if (p < 0 || tela_hist[p].at_s != s) {
        if (p >= 0 && tela_hist[p].frames >= 10) {
            // Segundo com animação de verdade (deslizar, barras): vale registrar.
            if (tela_hist[p].frames > tela_pior.frames ||
                (tela_hist[p].frames == tela_pior.frames && tela_hist[p].max_ms > tela_pior.max_ms))
                tela_pior = tela_hist[p];
            tela_log_pending = true;
        }
        p = (p + 1) % TELA_HIST;
        tela_hist[p] = {s, 0, 0, 0, 0};
        tela_pos = p;
    }
    TelaSegundo &t = tela_hist[p];
    t.frames++;
    t.sum_ms += ms;
    if (ms > t.max_ms) t.max_ms = (uint16_t)(ms > 65535 ? 65535 : ms);
    t.px += px;
}

// Liga a medição (chamar com a LVGL já iniciada, segurando o lock).
static void tela_diag_begin() {
    lv_disp_t *d = lv_disp_get_default();
    if (d && d->driver) d->driver->monitor_cb = tela_diag_monitor_cb;
}

// Uma linha no serial depois de cada animação (segundo com 10+ quadros). Chamar no loop().
static void tela_diag_loop() {
    static uint32_t last_log = 0;
    if (!tela_log_pending || millis() - last_log < 2000) return;
    tela_log_pending = false;
    last_log = millis();
    int p = tela_pos;
    if (p < 0) return;
    // O segundo anterior ao atual é o que terminou com a animação.
    const TelaSegundo &t = tela_hist[(p + TELA_HIST - 1) % TELA_HIST];
    if (!t.frames) return;
    Serial.printf("Tela: %u quadros/s, %u ms por quadro (pior %u ms), %u%% da tela por quadro\n",
                  t.frames, (unsigned)(t.sum_ms / t.frames), t.max_ms,
                  (unsigned)((uint64_t)t.px * 100 / t.frames / (480 * 480)));
}

static String tela_diag_text() {
    String o;
    char line[120];
    int p = tela_pos;
    uint32_t now_s = millis() / 1000;
    o += "Ultimos 30 s (mais recente primeiro). So aparecem os segundos em que a tela mudou.\n";
    o += "ha_s  quadros/s  ms_medio  ms_pior  %tela/quadro\n";
    for (int i = 0; p >= 0 && i < TELA_HIST; i++) {
        const TelaSegundo &t = tela_hist[(p - i + TELA_HIST) % TELA_HIST];
        if (!t.frames || now_s - t.at_s > 30) continue;
        snprintf(line, sizeof(line), "%4u  %9u  %8u  %7u  %12u\n", (unsigned)(now_s - t.at_s), t.frames,
                 (unsigned)(t.sum_ms / t.frames), t.max_ms, (unsigned)((uint64_t)t.px * 100 / t.frames / (480 * 480)));
        o += line;
    }
    if (tela_pior.frames) {
        snprintf(line, sizeof(line), "\nAnimacao mais pesada desde que ligou (ha %u s): %u quadros/s, %u ms medio, %u ms pior\n",
                 (unsigned)(now_s - tela_pior.at_s), tela_pior.frames, (unsigned)(tela_pior.sum_ms / tela_pior.frames),
                 tela_pior.max_ms);
        o += line;
    }
    return o;
}
