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

// Alertas: a tela acende uma moldura colorida e avisa por este callback (para o bipe).
enum { UI_ALERT_PENDING = 1,   // Claude pediu permissão / está esperando você
       UI_ALERT_DONE = 2,      // tarefa longa terminou
       UI_ALERT_ERROR = 3,     // sessão terminou com erro
       UI_ALERT_WARN = 4 };    // contexto quase cheio ou limite de uso perto do fim (só ao cruzar)
void ui_set_alert_cb(void (*cb)(int kind));

// Protetor de tela: a tela pede o brilho do backlight (0 = apagado, 1000 = máximo) em rampas suaves.
// O callback roda na tarefa da LVGL; deve ser rápido (só mudar o PWM).
void ui_set_backlight_cb(void (*cb)(int permille));
// 0 = acordada, 1 = protetor (brilho baixo), 2 = backlight apagado. Útil para log/testes.
int ui_saver_state(void);

#ifdef __cplusplus
}
#endif
