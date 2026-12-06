#pragma once
#include "monitor_data.h"

#ifdef __cplusplus
extern "C" {
#endif

// Chamar com o mutex da LVGL travado.
void ui_create(void);
void ui_set_data(const MonitorData *d);
// Relógio usado para a contagem regressiva: retorna milissegundos (millis() no ESP32).
void ui_set_clock(uint32_t (*ms_fn)(void));
// Toque no selo de leitura pede uma consulta imediata.
void ui_set_refresh_cb(void (*cb)(void));

#ifdef __cplusplus
}
#endif
