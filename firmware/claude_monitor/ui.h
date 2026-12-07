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

/* ---------- Configurações e Wi-Fi ---------- */

// Ajustes da tela, guardados na flash pelo .ino. 0 em saver_min/off_min = nunca.
typedef struct {
    int bright_pct;     // brilho normal, 10..100
    int saver_min;      // minutos sem toque e sem nada acontecendo até o protetor de tela
    int off_min;        // minutos no protetor até apagar o backlight
} UiSettings;
// Valores lidos da flash (chamar antes ou depois do ui_create).
void ui_set_settings(const UiSettings *s);
// O usuário mudou algo na tela de configurações (roda na tarefa da LVGL: só copie e grave depois).
void ui_set_settings_cb(void (*cb)(const UiSettings *s));

enum { UI_NET_CONNECTING = 0,   // tentando a rede salva
       UI_NET_ONLINE = 1,       // conectada
       UI_NET_SETUP = 2 };      // ponto de acesso próprio aberto, esperando o celular
enum { UI_SETUP_WAITING = 0,    // ninguém conectado ao ponto de acesso
       UI_SETUP_PHONE = 1,      // celular conectado, falta escolher a rede
       UI_SETUP_TESTING = 2,    // testando a rede digitada
       UI_SETUP_FAILED = 3,     // não conectou (msg diz o motivo)
       UI_SETUP_DONE = 4 };     // conectou e salvou
typedef struct {
    int mode;               // UI_NET_*
    int setup;              // UI_SETUP_* (só no modo UI_NET_SETUP)
    char ssid[33];          // rede salva / conectada
    char try_ssid[33];      // rede sendo testada no modo de configuração
    char ip[16];
    int rssi;               // dBm, 0 = desconhecido
    char host[40];          // nome mDNS, ex.: claude-monitor.local
    char ap_ssid[33];       // ponto de acesso da placa
    char ap_pass[20];
    char ap_ip[16];
    char msg[96];           // detalhe do passo atual
    bool can_cancel;        // há rede salva para voltar
} UiNet;
void ui_set_net(const UiNet *n);
void ui_set_version(const char *v);

// Pedidos da tela ao .ino (rodam na tarefa da LVGL: só marque e trate no loop).
enum { UI_ACT_WIFI_SETUP = 1,    // abrir o ponto de acesso para trocar de rede
       UI_ACT_WIFI_CANCEL = 2 }; // fechar o ponto de acesso e voltar à rede salva
void ui_set_action_cb(void (*cb)(int action));

#ifdef __cplusplus
}
#endif
