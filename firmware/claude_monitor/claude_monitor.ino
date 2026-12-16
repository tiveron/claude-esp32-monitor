/**
 * Claude Monitor: painel de uso do Claude para a ESP32-4848S040 (480x480, ST7701 + GT911).
 * Modo sem serviço: o Claude Code (collector/relay.mjs) envia a tela pronta via POST /usage.
 * A placa guarda o último estado na flash e usa a hora da internet (NTP) para as contagens.
 * Wi-Fi sem build: sem rede salva (ou se a rede salva não responder), a placa abre uma rede própria
 * e mostra um QR code; pelo celular você escolhe o Wi-Fi, que fica salvo na flash. Na rede, a placa
 * atende como claude-monitor.local (mDNS).
 * Atualização sem cabo (ota.cpp): porta de rede na Arduino IDE ou http://claude-monitor.local/update.
 *
 * Arduino IDE: ESP32S3 Dev Module, Flash 16MB, QIO 80MHz, PSRAM "OPI PSRAM",
 * Partition "16M Flash (3MB APP/9.9MB FATFS)". Bibliotecas: ESP32_Display_Panel 2.0.0,
 * ESP32_IO_Expander 2.0.0, esp-lib-utils 0.2.3, lvgl 8.4.0, ArduinoJson 7.x.
 */
#include <Arduino.h>
#include <WiFi.h>
#include <WebServer.h>
#include <ESPmDNS.h>
#include <DNSServer.h>
#include <Preferences.h>
#include <ArduinoJson.h>
#include <time.h>
#include <functional>
#include <esp_display_panel.hpp>
#include <esp_lcd_panel_rgb.h>
#include <driver/ledc.h>
#include <esp_heap_caps.h>
#include <esp_mac.h>
#include <lvgl.h>
#include "lvgl_v8_port.h"
#include "ui.h"
#include "monitor_parse.h"
#include "monitor_merge.h"
#include "wifi_page.h"
#include "ota.h"
#include "tela_diag.h"

// secrets.h agora é opcional: o Wi-Fi pode ser configurado pelo celular. Se existir, WIFI_SSID/WIFI_PASSWORD
// só valem enquanto não houver rede salva pela tela (e deixam de valer depois de "esquecer" o Wi-Fi).
#if __has_include("secrets.h")
#include "secrets.h"
#endif

#define FW_VERSION "2026.12.16.1"
static const char *HOSTNAME = "claude-monitor";      // vira claude-monitor.local na rede
// Sem conexão por este tempo, a placa abre a rede própria para configurar (continua tentando a rede salva).
static const uint32_t SETUP_AFTER_BOOT_MS = 45000;    // nunca conectou desde que ligou
static const uint32_t SETUP_AFTER_DROP_MS = 5 * 60000; // já estava conectada (ex.: roteador reiniciando)
static const uint32_t TEST_TIMEOUT_MS = 20000;        // teste da rede digitada no celular
static const uint32_t SETUP_DONE_MS = 10000;          // mostra "Conectado!" antes de fechar a rede própria
static const uint32_t SETUP_RETRY_MS = 60000;         // na rede própria, tenta a rede salva a cada minuto (se ninguém estiver conectado)
// Botão BOOT (GPIO 0): segurar 5 s com a placa ligada apaga o Wi-Fi salvo. -1 desliga.
static const int RESET_WIFI_PIN = 0;
static const uint32_t RESET_HOLD_MS = 5000;
static const uint32_t SETTINGS_SAVE_DELAY_MS = 3000;  // espera o usuário parar de mexer antes de gravar

using namespace esp_panel::drivers;
using namespace esp_panel::board;

// Contra o chuvisco/tremida: o perfil da placa usa 26 MHz. Clock menor e bounce buffer maior
// reduzem a disputa pela PSRAM entre a tela RGB, a LVGL e o Wi-Fi. Com 16 MHz (~60 Hz) ainda chovia;
// com 12 MHz (~45 Hz) o chuvisco sumiu no teste de 07/12 (/tela?pclk=12). A LVGL acompanha: 22 ms por quadro.
static const uint32_t LCD_PCLK_HZ = 12 * 1000 * 1000;
static const uint32_t LCD_BOUNCE_LINES = 20;
// Clock em uso. Dá para testar outro sem gravar o firmware: http://claude-monitor.local/tela?pclk=12
// (vale até reiniciar). Se o chuvisco some com clock menor, a causa é a PSRAM sem fôlego.
static uint32_t lcd_pclk_hz = LCD_PCLK_HZ;
// Gravar na flash desliga o acesso à PSRAM por alguns ms; a tela RGB lê o quadro da PSRAM e, sem ela,
// mostra chuvisco. Por isso a placa só grava quando os limites mudam (no máximo a cada 10 min) e,
// durante a gravação, baixa o clock da tela para o bounce buffer aguentar a pausa.
static const uint32_t SAVE_EVERY_MS = 10 * 60000;
static const uint32_t SAVE_ANYWAY_MS = 60 * 60000;  // sem mudança nos limites, grava 1x por hora
static const uint32_t LCD_PCLK_SAVE_HZ = 6 * 1000 * 1000;
static const size_t MAX_BODY = 8192;
// Backlight desta placa: PWM no GPIO 38. A biblioteca ESP32_Display_Panel 2.0.0 usa o canal 0 do LEDC
// (modo low speed, 10 bits) e só aceita brilho em % inteiro; escrevendo o PWM direto, o protetor de
// tela escurece em 1024 degraus, sem saltos visíveis no escuro. 0 = usa só setBrightness(%).
#define BACKLIGHT_FINE_PWM 1
static const ledc_channel_t BL_LEDC_CHANNEL = LEDC_CHANNEL_0;
static const uint32_t BL_DUTY_MAX = (1u << 10) - 1;

// Na PSRAM (setup): a tela junta até MON_MAX_MACHINES máquinas e a RAM interna fica para o Wi-Fi.
static MonitorData *data;          // o que a tela mostra (todas as máquinas juntas)
static MonitorData *incoming;      // JSON recém-chegado, antes de ir para a vaga da máquina
static MonSlot *slots;             // uma vaga por máquina (monitor_merge.h)
static uint32_t merged_mask = 0;   // máquinas online/visíveis na última junção
static WebServer server(80);
static DNSServer dns;
static Preferences prefs;
static String last_body;          // último JSON recebido (servido em GET /usage)
// Último JSON de cada provedor (Claude, GPT), gravado na flash: depois de religar, os limites dos dois voltam.
static String prov_body[2];
static int64_t prov_rcv[2] = {0, 0};
static const char *PROV_KEY[2] = {"body", "body_gpt"}, *PROV_RCV[2] = {"rcv", "rcv_gpt"};
static bool dirty = false, from_flash = false, fresh = false;
static uint32_t last_save_ms = 0;
static uint32_t saved_limits_key = 0;
static LCD *lcd_dev = nullptr;
static Backlight *backlight = nullptr;
static bool bl_fine = false;
static volatile int alert_kind = 0;   // bipe pedido pela tela (tocado no loop)

static uint32_t clock_ms() { return millis(); }

static int64_t now_epoch() {
    time_t t = time(nullptr);
    return t > 1700000000 ? (int64_t)t : 0;
}

static void read_window(MonWindow &w, JsonVariantConst j) {
    w.present = !j.isNull();
    if (!w.present) return;
    w.pct = j["pct"] | 0.0f;
    w.expired = j["expired"] | false;
    w.resets_at = j["resets_at"].isNull() ? 0 : j["resets_at"].as<int64_t>();
}

static bool parse_view(MonitorData &m, const char *body, size_t len, int64_t received_at) {
    JsonDocument doc;
    DeserializationError err = deserializeJson(doc, body, len);
    if (err) {
        Serial.printf("JSON inválido: %s\n", err.c_str());
        return false;
    }
    int64_t pc_now = doc["now"].as<int64_t>();
    if (!pc_now) return false;
    if (!received_at) received_at = pc_now;
    int64_t now = now_epoch();
    memset(&m, 0, sizeof(m));
    mon_copy_str(m.machine, sizeof(m.machine), doc["machine"]);
    if (!m.machine[0]) snprintf(m.machine, sizeof(m.machine), "%s", MON_DEFAULT_MACHINE);
    m.provider = !strcmp(doc["provider"] | "", "gpt") ? MON_PROV_GPT : MON_PROV_CLAUDE;
    m.valid = true;
    m.server_now = received_at;
    m.fetched_ms = millis() - (uint32_t)((now && now > received_at) ? (now - received_at) * 1000 : 0);
    int64_t skew = received_at - pc_now;  // corrige diferença entre o relógio do PC e o da placa
    m.tz_offset_s = doc["tz_offset_s"] | 0;

    JsonVariantConst L = doc["limits"];
    m.has_obs = !L["observed_at"].isNull();
    m.observed_at = m.has_obs ? L["observed_at"].as<int64_t>() + skew : 0;
    m.stale = L["stale"] | true;
    read_window(m.five, L["five_hour"]);
    read_window(m.week, L["seven_day"]);

    m.runs_total = doc["totals"]["runs"] | 0;
    m.agents_total = doc["totals"]["agents"] | 0;
    m.pending_total = doc["totals"]["pending"] | 0;

    m.run_count = 0;
    for (JsonVariantConst r : doc["runs"].as<JsonArrayConst>()) {
        if (m.run_count >= MON_MAX_RUNS) break;
        mon_parse_run(m.runs[m.run_count++], r);
    }

    JsonVariantConst p = doc["pending"][0];
    mon_copy_str(m.pending_name, sizeof(m.pending_name), p["name"]);
    mon_copy_str(m.pending_msg, sizeof(m.pending_msg), p["message"]);

    JsonVariantConst last = doc["last"];
    m.has_last = !last.isNull();
    if (m.has_last) {
        mon_copy_str(m.last_name, sizeof(m.last_name), last["name"]);
        mon_copy_str(m.last_model, sizeof(m.last_model), last["model"]);
        m.last_ctx_pct = last["ctx_pct"].isNull() ? -1.0f : last["ctx_pct"].as<float>();
        m.last_in_tokens = last["in_tokens"] | 0L;
        m.last_out_tokens = last["out_tokens"] | 0L;
        m.last_cost = last["cost_usd"] | 0.0f;
    }
    mon_parse_hist(m.hist, doc["hist"]);
    return true;
}

// Guarda o JSON de uma máquina na vaga dela e junta todas para a tela.
static bool accept_view(const char *body, size_t len, int64_t received_at) {
    if (!parse_view(*incoming, body, len, received_at)) return false;
    int i = mon_slot_for(slots, incoming->machine, incoming->provider, millis());
    memcpy(&slots[i].d, incoming, sizeof(MonitorData));
    slots[i].used = true;
    mon_merge(data, slots, millis());
    merged_mask = mon_online_mask(slots, millis());
    return true;
}

// Máquina que parou de mandar dados vira "offline" (e depois some) mesmo sem POST novo.
static bool remerge_if_changed() {
    uint32_t m = mon_online_mask(slots, millis());
    if (m == merged_mask) return false;
    merged_mask = m;
    mon_merge(data, slots, millis());
    return true;
}

static void push_to_ui() {
    lvgl_port_lock(-1);
    ui_set_data(data);
    lvgl_port_unlock();
}

/* ---------- Wi-Fi: rede salva, rede própria da placa (configuração) e estado mostrado na tela ---------- */

enum { NM_STA, NM_SETUP };
static int net_mode = NM_STA;
static String cred_ssid, cred_pass;      // rede salva (flash) ou do secrets.h
static bool online = false, ever_online = false, mdns_on = false;
static uint32_t offline_since = 0, last_wifi_try = 0;
// Configuração
static int setup_state = UI_SETUP_WAITING;
static bool setup_auto = false;          // aberta sozinha (rede salva sumiu) ou pelo botão da tela
static String try_ssid, try_pass, setup_msg, ap_ssid, ap_pass, scan_json = "[]";
static uint32_t try_started = 0, done_at = 0, last_retry = 0, retry_until = 0;
static bool scanning = false;
static volatile int ui_action = 0;       // pedido da tela (tratado no loop)

static bool have_creds() { return cred_ssid.length() > 0; }

static void set_net_info() {
    if (net_mode == NM_SETUP)
        snprintf(data->net_info, sizeof(data->net_info), "configurando Wi-Fi");
    else if (WiFi.status() == WL_CONNECTED)
        snprintf(data->net_info, sizeof(data->net_info), "IP %s", WiFi.localIP().toString().c_str());
    else if (have_creds())
        snprintf(data->net_info, sizeof(data->net_info), "sem Wi-Fi (%s)", cred_ssid.c_str());
    else
        snprintf(data->net_info, sizeof(data->net_info), "sem Wi-Fi");
}

static void push_net() {
    UiNet n;
    memset(&n, 0, sizeof(n));
    bool conn = WiFi.status() == WL_CONNECTED;
    n.mode = net_mode == NM_SETUP ? UI_NET_SETUP : conn ? UI_NET_ONLINE : UI_NET_CONNECTING;
    n.setup = setup_state;
    snprintf(n.ssid, sizeof(n.ssid), "%s", conn ? WiFi.SSID().c_str() : cred_ssid.c_str());
    if (conn) snprintf(n.ip, sizeof(n.ip), "%s", WiFi.localIP().toString().c_str());
    n.rssi = conn ? WiFi.RSSI() : 0;
    snprintf(n.host, sizeof(n.host), "%s.local", HOSTNAME);
    snprintf(n.ap_ssid, sizeof(n.ap_ssid), "%s", ap_ssid.c_str());
    snprintf(n.ap_pass, sizeof(n.ap_pass), "%s", ap_pass.c_str());
    snprintf(n.ap_ip, sizeof(n.ap_ip), "%s", WiFi.softAPIP().toString().c_str());
    snprintf(n.try_ssid, sizeof(n.try_ssid), "%s", try_ssid.c_str());
    snprintf(n.msg, sizeof(n.msg), "%s", setup_msg.c_str());
    n.can_cancel = have_creds();
    set_net_info();
    lvgl_port_lock(-1);
    ui_set_net(&n);   // também atualiza o selo do canto (IP / sem Wi-Fi)
    lvgl_port_unlock();
}

// Data da compilação no formato 07/12/2026 15:40 (muda a cada gravação: confirma que a versão nova entrou).
static const char *build_stamp() {
    static char out[24];
    static const char *mon = "JanFebMarAprMayJunJulAugSepOctNovDec";
    const char *d = __DATE__, *t = __TIME__;   // "Dec  7 2026", "15:40:12"
    int m = 0;
    for (int i = 0; i < 12; i++) if (!strncmp(d, mon + i * 3, 3)) m = i + 1;
    snprintf(out, sizeof(out), "%02d/%02d/%.4s %.5s", atoi(d + 4), m, d + 7, t);
    return out;
}

// Atualização pela rede: grava ~1,6 MB na flash. Durante esse tempo a tela fica no clock baixo,
// como na gravação de estado (ver flash_write), para o chuvisco aparecer o mínimo possível.
static void ota_lcd_slow(bool slow) {
    esp_lcd_panel_handle_t panel = lcd_dev ? lcd_dev->getRefreshPanelHandle() : nullptr;
    if (!panel) return;
    esp_lcd_rgb_panel_set_pclk(panel, slow ? LCD_PCLK_SAVE_HZ : lcd_pclk_hz);
    delay(slow ? 40 : 10);
}

// Copia um pedaço da imagem que está na tela (quadro na PSRAM) para dst: o deslize das abas usa
// isso para não redesenhar a aba que sai (ui.cpp, snap_take).
static bool grab_screen(int x, int y, int w, int h, void *dst) {
    if (!lcd_dev) return false;
    const uint16_t *fb = (const uint16_t *)lcd_dev->getFrameBufferByIndex(0);
    int fw = lcd_dev->getFrameWidth(), fh = lcd_dev->getFrameHeight();
    if (!fb || x < 0 || y < 0 || x + w > fw || y + h > fh) return false;
    uint16_t *out = (uint16_t *)dst;
    for (int r = 0; r < h; r++) memcpy(out + (size_t)r * w, fb + (size_t)(y + r) * fw + x, (size_t)w * 2);
    return true;
}

// Resumo dos limites: só eles importam depois de religar (as sessões expiram em 30 min).
static uint32_t limits_key() {
    uint32_t k = 2166136261u;
    auto mix = [&](int64_t v) { for (int i = 0; i < 8; i++) { k ^= (uint8_t)(v >> (i * 8)); k *= 16777619u; } };
    mix(data->five.present); mix((int64_t)(data->five.pct * 10)); mix(data->five.resets_at);
    mix(data->week.present); mix((int64_t)(data->week.pct * 10)); mix(data->week.resets_at);
    mix(data->gpt_five.present); mix((int64_t)(data->gpt_five.pct * 10)); mix(data->gpt_five.resets_at);
    mix(data->gpt_week.present); mix((int64_t)(data->gpt_week.pct * 10)); mix(data->gpt_week.resets_at);
    return k;
}

// Toda gravação na flash passa por aqui: baixa o clock da tela durante a escrita (ver o topo do arquivo).
// (std::function e não template: a Arduino IDE gera protótipos das funções do .ino e o nome F é uma macro dela.)
static void flash_write(const char *what, const std::function<void()> &fn) {
    esp_lcd_panel_handle_t panel = lcd_dev ? lcd_dev->getRefreshPanelHandle() : nullptr;
    if (panel) {
        esp_lcd_rgb_panel_set_pclk(panel, LCD_PCLK_SAVE_HZ);  // vale a partir do próximo quadro
        delay(40);
    }
    uint32_t t0 = millis();
    fn();
    uint32_t took = millis() - t0;
    if (panel) {
        delay(10);
        esp_lcd_rgb_panel_set_pclk(panel, lcd_pclk_hz);
    }
    Serial.printf("%s gravado na flash (%u ms)\n", what, (unsigned)took);  // se o chuvisco coincidir com esta linha, é a flash
}

static void save_state() {
    flash_write("Estado", []() {
        for (int p = 0; p < 2; p++) {
            if (!prov_body[p].length()) continue;
            prefs.putBytes(PROV_KEY[p], prov_body[p].c_str(), prov_body[p].length());
            prefs.putLong64(PROV_RCV[p], prov_rcv[p]);
        }
    });
    dirty = false;
    saved_limits_key = limits_key();
    last_save_ms = millis();
}

// Brilho pedido pela tela (protetor de tela), 0..1000. Roda na tarefa da LVGL: só mexe no PWM.
// Não grava nada na flash.
static void on_backlight(int permille) {
    if (!backlight) return;
    if (bl_fine) {
        uint32_t duty = (uint32_t)permille * BL_DUTY_MAX / 1000;
        ledc_set_duty(LEDC_LOW_SPEED_MODE, BL_LEDC_CHANNEL, duty);
        ledc_update_duty(LEDC_LOW_SPEED_MODE, BL_LEDC_CHANNEL);
    } else {
        int pct = (permille + 5) / 10;
        if (permille > 0 && pct == 0) pct = 1;
        backlight->setBrightness(pct);
    }
}

// Bipe opcional: defina BUZZER_PIN no secrets.h se ligar um buzzer passivo num GPIO livre.
static void on_alert(int kind) { alert_kind = kind; }

static void play_alert() {
    int kind = alert_kind;
    if (!kind) return;
    alert_kind = 0;
    Serial.printf("Alerta %d\n", kind);
#ifdef BUZZER_PIN
    static bool attached = false;
    // Canal 7 (timer 3): o canal 0 / timer 0 é do backlight.
    if (!attached) attached = ledcAttachChannel(BUZZER_PIN, 2000, 8, 7);
    if (!attached) return;
    struct Note { uint16_t hz, ms; };
    static const Note pend[] = {{1760, 110}, {0, 70}, {1760, 110}};
    static const Note done[] = {{1175, 120}, {1568, 180}};
    static const Note fail[] = {{660, 300}};
    static const Note warn[] = {{988, 90}};   // aviso de contexto/limite: um toque curto
    const Note *seq = kind == UI_ALERT_PENDING ? pend : kind == UI_ALERT_DONE ? done : kind == UI_ALERT_WARN ? warn : fail;
    size_t n = kind == UI_ALERT_PENDING ? 3 : kind == UI_ALERT_DONE ? 2 : 1;
    for (size_t i = 0; i < n; i++) {
        ledcWriteTone(BUZZER_PIN, seq[i].hz);
        delay(seq[i].ms);
    }
    ledcWriteTone(BUZZER_PIN, 0);
#endif
}

// Comparação sem atalho (não revela pelo tempo de resposta quantos caracteres do token batem).
static bool same_secret(const String &got, const char *want) {
    size_t n = strlen(want);
    if (got.length() != n || !n) return false;
    uint8_t diff = 0;
    for (size_t i = 0; i < n; i++) diff |= (uint8_t)(got[i] ^ want[i]);
    return diff == 0;
}

static void handle_post() {
    // Só aceita JSON de verdade. Um site aberto no navegador de alguém da rede não consegue mandar
    // Content-Type: application/json para outro endereço sem uma consulta CORS que a placa não responde,
    // então não dá para trocar o que a tela mostra a partir de uma página da internet.
    String ctype = server.header("Content-Type");
    ctype.toLowerCase();
    if (!ctype.startsWith("application/json")) { server.send(415, "text/plain", "use application/json"); return; }
#ifdef MONITOR_TOKEN
    if (!same_secret(server.header("X-Monitor-Token"), MONITOR_TOKEN)) { server.send(401, "text/plain", "token"); return; }
#endif
    const String &body = server.arg("plain");
    if (body.length() == 0 || body.length() > MAX_BODY) { server.send(400, "text/plain", "corpo invalido"); return; }
    int64_t rcv = now_epoch();
    if (!accept_view(body.c_str(), body.length(), rcv)) { server.send(400, "text/plain", "json invalido"); return; }
    last_body = body;
    prov_body[incoming->provider & 1] = body;
    prov_rcv[incoming->provider & 1] = incoming->server_now;
    fresh = true;
    set_net_info();
    server.send(204);
    push_to_ui();
    if (!last_save_ms) save_state(); else dirty = true;
}

// Reaplica o último JSON de cada provedor (ao religar e quando a hora da internet chega).
static bool accept_saved() {
    bool ok = false;
    for (int p = 0; p < 2; p++)
        if (prov_body[p].length() && accept_view(prov_body[p].c_str(), prov_body[p].length(), prov_rcv[p])) ok = true;
    return ok;
}

static void load_state() {
    for (int p = 0; p < 2; p++) {
        size_t n = prefs.getBytesLength(PROV_KEY[p]);
        if (!n || n > MAX_BODY) continue;
        char *buf = (char *)malloc(n + 1);
        if (!buf) continue;
        prefs.getBytes(PROV_KEY[p], buf, n);
        buf[n] = 0;
        prov_body[p] = buf;
        free(buf);
        prov_rcv[p] = prefs.getLong64(PROV_RCV[p], 0);
        last_body = prov_body[p];
    }
    if (accept_saved()) {
        from_flash = true;
        Serial.println("Último estado carregado da flash");
    }
}

/* ---------- ajustes da tela (brilho, protetor) ---------- */

static Preferences cfg;
static UiSettings settings = {100, 5, 30};
static UiSettings pending_settings;
static volatile bool settings_dirty = false;
static volatile uint32_t settings_changed_at = 0;

// Roda na tarefa da LVGL: só copia; o loop grava depois de SETTINGS_SAVE_DELAY_MS sem mudanças.
static void on_settings(const UiSettings *s) {
    pending_settings = *s;
    settings_changed_at = millis();
    settings_dirty = true;
}

static void load_settings() {
    cfg.begin("cfg", false);
    settings.bright_pct = cfg.getUChar("bri", settings.bright_pct);
    settings.saver_min = cfg.getUShort("sav", settings.saver_min);
    settings.off_min = cfg.getUShort("off", settings.off_min);
}

static void save_settings_if_needed() {
    if (!settings_dirty || millis() - settings_changed_at < SETTINGS_SAVE_DELAY_MS) return;
    settings_dirty = false;
    UiSettings s = pending_settings;
    if (s.bright_pct == settings.bright_pct && s.saver_min == settings.saver_min && s.off_min == settings.off_min) return;
    settings = s;
    flash_write("Ajustes", [&]() {
        cfg.putUChar("bri", (uint8_t)s.bright_pct);
        cfg.putUShort("sav", (uint16_t)s.saver_min);
        cfg.putUShort("off", (uint16_t)s.off_min);
    });
}

/* ---------- rede salva ---------- */

static Preferences wifi_prefs;

static void load_creds() {
    wifi_prefs.begin("wifi", false);
    if (wifi_prefs.isKey("ssid")) {          // salva pela tela (vazia = "esquecida": não usa o secrets.h)
        cred_ssid = wifi_prefs.getString("ssid", "");
        cred_pass = wifi_prefs.getString("pass", "");
        Serial.printf("Wi-Fi salvo: %s\n", cred_ssid.length() ? cred_ssid.c_str() : "(nenhum)");
        return;
    }
#ifdef WIFI_SSID
    cred_ssid = WIFI_SSID;
    cred_pass = WIFI_PASSWORD;
    Serial.printf("Wi-Fi do secrets.h: %s\n", cred_ssid.c_str());
#endif
}

static void save_creds(const String &ssid, const String &pass) {
    if (ssid == cred_ssid && pass == cred_pass && wifi_prefs.isKey("ssid")) return;
    cred_ssid = ssid;
    cred_pass = pass;
    flash_write("Wi-Fi", [&]() {
        wifi_prefs.putString("ssid", ssid);
        wifi_prefs.putString("pass", pass);
    });
}

/* ---------- rede própria da placa (configuração pelo celular) ---------- */

static String random_pass() {
    static const char *abc = "abcdefghjkmnpqrstuvwxyz23456789";   // sem 0/o, 1/l/i
    String p;
    for (int i = 0; i < 8; i++) {
        if (i == 4) p += '-';
        p += abc[esp_random() % 31];
    }
    return p;
}

static String json_escape(const String &in) {
    String o;
    for (size_t i = 0; i < in.length(); i++) {
        char c = in[i];
        if (c == '"' || c == '\\') { o += '\\'; o += c; }
        else if ((uint8_t)c < 0x20) o += ' ';
        else o += c;
    }
    return o;
}

static void scan_start() {
    if (scanning) return;
    scanning = WiFi.scanNetworks(true) == WIFI_SCAN_RUNNING;
}

static void scan_poll() {
    if (!scanning) return;
    int n = WiFi.scanComplete();
    if (n == WIFI_SCAN_RUNNING) return;
    scanning = false;
    if (n < 0) return;
    // Uma linha por nome, o sinal mais forte primeiro.
    String out = "[";
    int used = 0;
    bool taken[64] = {false};
    for (int k = 0; k < n && k < 64 && used < 25; k++) {
        int best = -1;
        for (int i = 0; i < n && i < 64; i++)
            if (!taken[i] && (best < 0 || WiFi.RSSI(i) > WiFi.RSSI(best))) best = i;
        if (best < 0) break;
        taken[best] = true;
        String name = WiFi.SSID(best);
        if (!name.length() || out.indexOf("\"s\":\"" + json_escape(name) + "\"") >= 0) continue;
        if (used++) out += ',';
        out += "{\"s\":\"" + json_escape(name) + "\",\"r\":" + String(WiFi.RSSI(best)) +
               ",\"l\":" + (WiFi.encryptionType(best) == WIFI_AUTH_OPEN ? "0" : "1") + "}";
    }
    out += "]";
    scan_json = out;
    WiFi.scanDelete();
}

static void setup_start(bool automatic) {
    if (net_mode == NM_SETUP) return;
    net_mode = NM_SETUP;
    setup_auto = automatic;
    setup_state = UI_SETUP_WAITING;
    setup_msg = automatic && have_creds() ? "Não consegui conectar em \"" + cred_ssid + "\". Escolha a rede de novo." : "";
    try_ssid = "";
    uint8_t mac[6];
    esp_read_mac(mac, ESP_MAC_WIFI_STA);   // direto do chip: vale mesmo com o Wi-Fi desligado
    char name[33];
    snprintf(name, sizeof(name), "Claude-Monitor-%02X%02X", mac[4], mac[5]);
    ap_ssid = name;
    ap_pass = random_pass();   // nova a cada vez; só quem vê a tela sabe
    bool sta_ok = WiFi.status() == WL_CONNECTED;
    if (!sta_ok) WiFi.disconnect(false);   // para de procurar a rede salva: deixa a rede própria estável
    bool ok = WiFi.mode(WIFI_AP_STA) && WiFi.softAP(ap_ssid.c_str(), ap_pass.c_str());
    if (!ok) {   // tenta de novo do zero
        Serial.println("Falha ao abrir a rede própria; reiniciando o Wi-Fi");
        WiFi.mode(WIFI_OFF);
        delay(200);
        ok = WiFi.mode(WIFI_AP_STA) && WiFi.softAP(ap_ssid.c_str(), ap_pass.c_str());
    }
    if (ok) {
        // DHCP entrega a própria placa como DNS (o celular pergunta tudo a ela) e, nos aparelhos que
        // entendem a opção 114 (Android 11+, iOS 14+), já avisa o endereço da página de configuração.
        IPAddress ip(192, 168, 4, 1);
        if (!WiFi.softAPConfig(ip, ip, IPAddress(255, 255, 255, 0), IPAddress(192, 168, 4, 2), ip))
            Serial.println("Aviso: não consegui configurar o DHCP/DNS da rede própria");
#if ESP_IDF_VERSION >= ESP_IDF_VERSION_VAL(5, 4, 2)
        if (!WiFi.AP.enableDhcpCaptivePortal()) Serial.println("Aviso: DHCP sem endereço do portal (opção 114)");
#endif
    }
    if (!ok) {
        Serial.println("FALHA ao abrir a rede própria");
        log_ram("na falha");
        setup_msg = "Não consegui abrir a rede da placa (falta de memória?). Reinicie a placa.";
    }
    delay(100);
    dns.setErrorReplyCode(DNSReplyCode::NoError);
    dns.start(53, "*", WiFi.softAPIP());   // qualquer nome leva à placa: o celular abre a página sozinho
    last_retry = millis();
    scan_json = "[]";
    scan_start();
    Serial.printf("Rede de configuração: %s / %s em %s (canal %d)\n", ap_ssid.c_str(), ap_pass.c_str(), WiFi.softAPIP().toString().c_str(), WiFi.channel());
    push_net();
}

static void setup_stop() {
    if (net_mode != NM_SETUP) return;
    dns.stop();
    WiFi.softAPdisconnect(true);
    WiFi.mode(WIFI_STA);
    net_mode = NM_STA;
    setup_msg = "";
    try_ssid = try_pass = "";
    offline_since = millis();
    last_wifi_try = 0;
    if (WiFi.status() != WL_CONNECTED && have_creds()) WiFi.begin(cred_ssid.c_str(), cred_pass.c_str());
    Serial.println("Rede de configuração fechada");
    push_net();
}

static void setup_loop() {
    dns.processNextRequest();
    scan_poll();
    int stations = WiFi.softAPgetStationNum();
    wl_status_t st = WiFi.status();

    if (setup_state == UI_SETUP_TESTING) {
        uint32_t el = millis() - try_started;
        if (st == WL_CONNECTED && el > 500 && WiFi.SSID() == try_ssid) {   // não confunde com a rede anterior
            save_creds(try_ssid, try_pass);
            setup_state = UI_SETUP_DONE;
            setup_msg = "";
            done_at = millis();
            Serial.printf("Wi-Fi ok: %s (%s)\n", try_ssid.c_str(), WiFi.localIP().toString().c_str());
            push_net();
        } else if (el > TEST_TIMEOUT_MS || (el > 4000 && (st == WL_CONNECT_FAILED || st == WL_NO_SSID_AVAIL))) {
            setup_state = UI_SETUP_FAILED;
            setup_msg = st == WL_NO_SSID_AVAIL ? "Não achei a rede \"" + try_ssid + "\". Ela é de 2,4 GHz e está perto?"
                                               : "Não conectou em \"" + try_ssid + "\". Senha errada? Confira e tente de novo.";
            WiFi.disconnect(false);
            Serial.println(setup_msg);
            push_net();
        }
        return;
    }
    if (setup_state == UI_SETUP_DONE) {
        if (millis() - done_at > SETUP_DONE_MS) setup_stop();
        return;
    }
    // Ninguém conectado na rede própria: de vez em quando tenta a rede salva (o roteador pode ter voltado).
    if (stations == 0 && have_creds() && setup_auto) {
        if (st == WL_CONNECTED) { Serial.println("Rede salva voltou"); setup_stop(); return; }
        if (!retry_until && millis() - last_retry > SETUP_RETRY_MS) {
            WiFi.begin(cred_ssid.c_str(), cred_pass.c_str());
            retry_until = millis() + 12000;
        } else if (retry_until && (int32_t)(millis() - retry_until) > 0) {
            WiFi.disconnect(false);
            retry_until = 0;
            last_retry = millis();
        }
    }
    static int last_stations = -1;   // diagnóstico no serial: aparelhos conectados na rede própria
    if (stations != last_stations) {
        last_stations = stations;
        Serial.printf("Rede própria: %d aparelho(s) conectado(s)\n", stations);
    }
    int want = stations > 0 ? UI_SETUP_PHONE : UI_SETUP_WAITING;
    if (setup_state != UI_SETUP_FAILED && setup_state != want) { setup_state = want; push_net(); }
}

static void send_portal_redirect() {
    String url = "http://" + WiFi.softAPIP().toString() + "/";
    server.sendHeader("Location", url, true);
    server.sendHeader("Cache-Control", "no-cache, no-store, must-revalidate");
    server.send(302, "text/html", "<a href=\"" + url + "\">Configurar o Wi-Fi</a>");
}

// O celular entra na rede da placa e pergunta por sites conhecidos (testes de internet do Android,
// iPhone, Windows); qualquer endereço que não seja o da placa volta para a página de configuração.
static bool captive_redirect() {
    if (net_mode != NM_SETUP) return false;
    String host = server.hostHeader();
    String ap = WiFi.softAPIP().toString();
    if (host == ap || host == String(HOSTNAME) + ".local") return false;
    Serial.printf("Portal: %s%s -> página de configuração\n", host.c_str(), server.uri().c_str());
    send_portal_redirect();
    return true;
}

// Testes de internet conhecidos: na rede própria, respondem sempre com o desvio para a página (mesmo
// quando o aparelho pergunta pelo IP), e nunca com o "tudo certo" que faria o celular desistir.
static void handle_probe() {
    if (net_mode != NM_SETUP) { server.send(404, "text/plain", "nao encontrado"); return; }
    Serial.printf("Portal: teste de internet %s%s\n", server.hostHeader().c_str(), server.uri().c_str());
    send_portal_redirect();
}

static void handle_root() {
    if (captive_redirect()) return;
    if (net_mode == NM_SETUP) {
        Serial.printf("Portal: página de configuração aberta por %s\n", server.client().remoteIP().toString().c_str());
        server.send(200, "text/html; charset=utf-8", WIFI_PAGE);
        return;
    }
    server.send(200, "text/plain; charset=utf-8",
                "Claude Monitor " FW_VERSION ". POST /usage com o JSON do relay.mjs; GET /usage mostra o ultimo recebido.\n");
}

static void handle_scan() {
    if (net_mode != NM_SETUP) { server.send(404, "text/plain", ""); return; }
    if (server.hasArg("r")) scan_start();
    server.send(200, "application/json", String("{\"busy\":") + (scanning ? "true" : "false") + ",\"n\":" + scan_json + "}");
}

static void handle_save() {
    if (net_mode != NM_SETUP) { server.send(404, "text/plain", ""); return; }
    String ssid = server.arg("ssid"), pass = server.arg("pass");
    if (!ssid.length() || ssid.length() > 32 || pass.length() > 64 || (pass.length() && pass.length() < 8)) {
        server.send(400, "text/plain", "rede ou senha invalida");
        return;
    }
    server.send(200, "text/plain", "ok");
    delay(50);
    try_ssid = ssid;
    try_pass = pass;
    setup_state = UI_SETUP_TESTING;
    setup_msg = "";
    retry_until = 0;
    try_started = millis();
    WiFi.disconnect(false);
    WiFi.begin(try_ssid.c_str(), try_pass.c_str());
    Serial.printf("Testando %s\n", try_ssid.c_str());
    push_net();
}

// Diagnóstico da tela: quadros por segundo, RAM e clock. ?pclk=N (8 a 26) troca o clock até reiniciar.
static void handle_tela() {
    String o;
    char line[160];
    if (server.hasArg("pclk")) {
        long mhz = server.arg("pclk").toInt();
        esp_lcd_panel_handle_t panel = lcd_dev ? lcd_dev->getRefreshPanelHandle() : nullptr;
        if (mhz >= 8 && mhz <= 26 && panel) {
            lcd_pclk_hz = (uint32_t)mhz * 1000 * 1000;
            esp_lcd_rgb_panel_set_pclk(panel, lcd_pclk_hz);
            Serial.printf("Clock da tela trocado para %ld MHz pela página /tela\n", mhz);
            o += "Clock trocado. Volta ao padrao ao reiniciar.\n\n";
        } else o += "pclk invalido (use 8 a 26)\n\n";
    }
    uint32_t hz = lcd_pclk_hz / ((480 + 10 + 10 + 20) * (480 + 10 + 10 + 10));
    snprintf(line, sizeof(line), "Claude Monitor %s - diagnostico da tela\nClock da tela: %u MHz (padrao %u MHz), cerca de %u quadros/s no painel\n",
             FW_VERSION, (unsigned)(lcd_pclk_hz / 1000000), (unsigned)(LCD_PCLK_HZ / 1000000), (unsigned)hz);
    o += line;
    snprintf(line, sizeof(line), "Bounce buffer: %u linhas. Buffer da LVGL: %u linhas x %u. Periodo da LVGL: %u ms\n",
             (unsigned)LCD_BOUNCE_LINES, (unsigned)LVGL_PORT_BUFFER_SIZE_HEIGHT, (unsigned)LVGL_PORT_BUFFER_NUM,
             (unsigned)LV_DISP_DEF_REFR_PERIOD);
    o += line;
    snprintf(line, sizeof(line), "RAM interna livre: %u KB (minimo desde que ligou %u KB, maior bloco %u KB). PSRAM livre: %u KB\n",
             (unsigned)(heap_caps_get_free_size(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT) / 1024),
             (unsigned)(heap_caps_get_minimum_free_size(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT) / 1024),
             (unsigned)(heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT) / 1024),
             (unsigned)(heap_caps_get_free_size(MALLOC_CAP_SPIRAM) / 1024));
    o += line;
    snprintf(line, sizeof(line), "Wi-Fi: sinal %d dBm. Ligada ha %u min.\n\n", (int)WiFi.RSSI(), (unsigned)(millis() / 60000));
    o += line;
    o += tela_diag_text();
    o += "\nTeste de clock: /tela?pclk=12 (8 a 26 MHz; vale ate reiniciar)\n";
    server.send(200, "text/plain; charset=utf-8", o);
}

static void handle_status() {
    const char *st = setup_state == UI_SETUP_TESTING ? "testing" : setup_state == UI_SETUP_DONE ? "done"
                   : setup_state == UI_SETUP_FAILED ? "failed" : net_mode == NM_SETUP ? "waiting" : "done";
    String ip = WiFi.status() == WL_CONNECTED ? WiFi.localIP().toString() : "";
    server.send(200, "application/json", String("{\"st\":\"") + st + "\",\"ssid\":\"" + json_escape(try_ssid) +
                "\",\"msg\":\"" + json_escape(setup_msg) + "\",\"ip\":\"" + ip + "\",\"host\":\"" + HOSTNAME + ".local\"}");
}

static void on_action(int a) { ui_action = a; }

static void forget_wifi() {
    Serial.println("Apagando o Wi-Fi salvo");
    cred_ssid = cred_pass = "";
    flash_write("Wi-Fi (apagado)", []() {
        wifi_prefs.putString("ssid", "");
        wifi_prefs.remove("pass");
    });
    if (net_mode == NM_SETUP) { setup_stop(); }
    WiFi.disconnect(false);
    setup_start(false);
}

// Botão BOOT segurado por RESET_HOLD_MS. Só arma depois de ler o botão solto (evita apagar com o pino preso).
static void reset_button_loop() {
    if (RESET_WIFI_PIN < 0) return;
    static bool armed = false;
    static uint32_t down_at = 0;
    bool down = digitalRead(RESET_WIFI_PIN) == LOW;
    if (!down) { armed = true; down_at = 0; return; }
    if (!armed) return;
    if (!down_at) down_at = millis();
    else if (millis() - down_at > RESET_HOLD_MS) { armed = false; forget_wifi(); }
}

static void wifi_loop() {
    int act = ui_action;
    if (act) {
        ui_action = 0;
        if (act == UI_ACT_WIFI_SETUP) setup_start(false);
        else if (act == UI_ACT_WIFI_CANCEL) setup_stop();
    }
    reset_button_loop();

    bool conn = WiFi.status() == WL_CONNECTED;
    if (conn && !online) {
        online = ever_online = true;
        Serial.printf("Wi-Fi ok: %s\n", WiFi.localIP().toString().c_str());
        configTime(0, 0, "pool.ntp.org", "time.google.com");
        if (!mdns_on && MDNS.begin(HOSTNAME)) {
            mdns_on = true;
            MDNS.addService("http", "tcp", 80);
        }
        ota_network_up();   // porta de rede da Arduino IDE (só na primeira conexão)
        push_net();
    } else if (!conn && online) {
        online = false;
        offline_since = millis();
        push_net();
    }

    if (net_mode == NM_SETUP) { setup_loop(); return; }
    if (conn) {
        static uint32_t last_rssi = 0;   // sinal na tela de configurações
        if (millis() - last_rssi > 5000) { last_rssi = millis(); push_net(); }
        return;
    }
    if (!have_creds()) { setup_start(false); return; }
    uint32_t limit = ever_online ? SETUP_AFTER_DROP_MS : SETUP_AFTER_BOOT_MS;
    if (millis() - offline_since > limit) { setup_start(true); return; }
    if (millis() - last_wifi_try > 15000) {
        last_wifi_try = millis();
        Serial.println("Conectando ao Wi-Fi...");
        WiFi.disconnect();
        WiFi.begin(cred_ssid.c_str(), cred_pass.c_str());
    }
}

// RAM interna livre (o Wi-Fi, a tela RGB e a LVGL disputam essa memória; a PSRAM não serve para tudo).
static void log_ram(const char *when) {
    Serial.printf("RAM interna livre %s: %u KB (maior bloco %u KB), PSRAM livre: %u KB\n", when,
                  (unsigned)(heap_caps_get_free_size(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT) / 1024),
                  (unsigned)(heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT) / 1024),
                  (unsigned)(heap_caps_get_free_size(MALLOC_CAP_SPIRAM) / 1024));
}

static bool wifi_ok = false;   // driver do Wi-Fi iniciou

// Memória grande e pouco acessada vai para a PSRAM (sem PSRAM, cai na interna).
static void *big_calloc(size_t n) {
    void *p = heap_caps_calloc(1, n, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    return p ? p : calloc(1, n);
}

void setup() {
    Serial.begin(115200);
    Serial.println("Claude Monitor " FW_VERSION " (compilado em " __DATE__ " " __TIME__ ")");
    data = (MonitorData *)big_calloc(sizeof(MonitorData));
    incoming = (MonitorData *)big_calloc(sizeof(MonitorData));
    slots = (MonSlot *)big_calloc(sizeof(MonSlot) * MON_MAX_MACHINES);
    if (RESET_WIFI_PIN >= 0) pinMode(RESET_WIFI_PIN, INPUT_PULLUP);
    log_ram("ao ligar");

    // Wi-Fi primeiro: ele precisa de RAM interna ao iniciar, e a tela e a LVGL usam bastante dela.
    // Começando antes, o Wi-Fi garante a parte dele (só a conexão fica para depois de ler a flash).
    WiFi.onEvent([](arduino_event_id_t, arduino_event_info_t info) {
        Serial.printf("Rede própria: aparelho recebeu o IP %s\n", IPAddress(info.wifi_ap_staipassigned.ip.addr).toString().c_str());
    }, ARDUINO_EVENT_WIFI_AP_STAIPASSIGNED);
    WiFi.persistent(false);   // a biblioteca não grava o Wi-Fi na flash por conta própria (gravamos só quando muda)
    WiFi.setHostname(HOSTNAME);
    wifi_ok = WiFi.mode(WIFI_STA);
    WiFi.setSleep(false);
    Serial.println(wifi_ok ? "Wi-Fi iniciado" : "FALHA ao iniciar o Wi-Fi (falta de RAM interna?)");
    log_ram("depois do Wi-Fi");

    Board *board = new Board();
    if (!board->init()) {
        Serial.println("Falha ao iniciar a placa");
        return;
    }
    auto lcd = lcd_dev = board->getLCD();
    auto bus = lcd->getBus();
    if (bus->getBasicAttributes().type == ESP_PANEL_BUS_TYPE_RGB) {
        auto rgb = static_cast<BusRGB *>(bus);
        rgb->configRGB_FreqHz(lcd_pclk_hz);
        rgb->configRGB_BounceBufferSize(lcd->getFrameWidth() * LCD_BOUNCE_LINES);
    }
#if LVGL_PORT_AVOID_TEARING_MODE
    lcd->configFrameBufferNumber(LVGL_PORT_DISP_BUFFER_NUM);
#endif
    if (!board->begin()) {
        Serial.println("Falha ao iniciar tela/toque (confira PSRAM = OPI PSRAM)");
        return;
    }
    log_ram("depois da tela");
    if (!lvgl_port_init(lcd, board->getTouch())) {
        Serial.println("Falha ao iniciar a LVGL (falta RAM interna? veja LVGL_PORT_BUFFER_SIZE_HEIGHT)");
        return;
    }
    backlight = board->getBacklight();
    bl_fine = BACKLIGHT_FINE_PWM && backlight && backlight->getBasicAttributes().type == ESP_PANEL_BACKLIGHT_TYPE_PWM_LEDC;
    Serial.printf("Backlight: %s\n", !backlight ? "sem controle" : bl_fine ? "PWM fino" : "PWM em %");

    load_settings();
    lvgl_port_lock(-1);
    ui_set_clock(clock_ms);
    ui_set_alert_cb(on_alert);
    ui_set_backlight_cb(on_backlight);
    ui_set_settings_cb(on_settings);
    ui_set_action_cb(on_action);
    ui_set_grab_cb(grab_screen);
    ui_create();
    ui_set_settings(&settings);
    ui_set_version(FW_VERSION);
    tela_diag_begin();   // quadros por segundo em /tela e no serial
    lvgl_port_unlock();

    prefs.begin("monitor", false);
    load_state();
    load_creds();

    log_ram("com a tela pronta");
    if (!wifi_ok) {   // última tentativa, agora com a tela já iniciada
        wifi_ok = WiFi.mode(WIFI_STA);
        Serial.println(wifi_ok ? "Wi-Fi iniciado na 2a tentativa" : "FALHA ao iniciar o Wi-Fi de novo");
    }
    offline_since = millis();
    if (have_creds()) {
        WiFi.begin(cred_ssid.c_str(), cred_pass.c_str());
        last_wifi_try = millis();
    }

    const char *headers[] = {"X-Monitor-Token", "Content-Type", OTA_HDR_PASS, OTA_HDR_SIZE};
    server.collectHeaders(headers, 4);
    server.on("/usage", HTTP_POST, handle_post);
    server.on("/usage", HTTP_GET, []() { server.send(200, "application/json", last_body.length() ? last_body : String("{}")); });
    server.on("/", HTTP_GET, handle_root);
    server.on("/scan", HTTP_GET, handle_scan);
    server.on("/save", HTTP_POST, handle_save);
    server.on("/status", HTTP_GET, handle_status);
    server.on("/tela", HTTP_GET, handle_tela);
    static const char *probes[] = {"/generate_204", "/gen_204", "/hotspot-detect.html", "/library/test/success.html",
                                   "/connecttest.txt", "/ncsi.txt", "/redirect", "/canonical.html", "/success.txt"};
    for (const char *p : probes) server.on(p, HTTP_ANY, handle_probe);
    ota_init(server, HOSTNAME, FW_VERSION, build_stamp(), ota_lcd_slow);   // /update e senha
    server.onNotFound([]() { if (!captive_redirect()) server.send(404, "text/plain", "nao encontrado"); });
    server.begin();
    push_net();   // sem rede salva, o loop já abre a configuração
}

void loop() {
    static bool ntp_fixed = false;

    wifi_loop();
    ota_loop(WiFi.status() == WL_CONNECTED);
    // Estado vindo da flash: quando a hora da internet chega, recalcula as idades.
    if (!ntp_fixed && now_epoch()) {
        ntp_fixed = true;
        if (from_flash && !fresh && accept_saved()) push_to_ui();
    }
    server.handleClient();
    static uint32_t last_mask_check = 0;
    if (millis() - last_mask_check >= 1000) {
        last_mask_check = millis();
        if (remerge_if_changed()) push_to_ui();   // máquina ficou offline ou sumiu
    }
    if (ota_busy()) { delay(2); return; }   // gravando o firmware: nada mais na flash
    if (dirty) {
        uint32_t since = millis() - last_save_ms;
        if ((since >= SAVE_EVERY_MS && limits_key() != saved_limits_key) || since >= SAVE_ANYWAY_MS) save_state();
    }
    save_settings_if_needed();
    play_alert();
    tela_diag_loop();
    static int saver_was = 0;
    int saver = ui_saver_state();
    if (saver != saver_was) {
        saver_was = saver;
        Serial.println(saver == 0 ? "Tela acordada" : saver == 1 ? "Protetor de tela" : "Tela apagada");
    }
    delay(2);
}
