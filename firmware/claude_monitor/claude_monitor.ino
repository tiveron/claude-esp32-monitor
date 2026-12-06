/**
 * Claude Monitor: painel de uso do Claude para a ESP32-4848S040 (480x480, ST7701 + GT911).
 * Modo sem serviço: o Claude Code (collector/relay.mjs) envia a tela pronta via POST /usage.
 * A placa guarda o último estado na flash e usa a hora da internet (NTP) para as contagens.
 *
 * Arduino IDE: ESP32S3 Dev Module, Flash 16MB, QIO 80MHz, PSRAM "OPI PSRAM",
 * Partition "16M Flash (3MB APP/9.9MB FATFS)". Bibliotecas: ESP32_Display_Panel 2.0.0,
 * ESP32_IO_Expander 2.0.0, esp-lib-utils 0.2.3, lvgl 8.4.0, ArduinoJson 7.x.
 */
#include <Arduino.h>
#include <WiFi.h>
#include <WebServer.h>
#include <ESPmDNS.h>
#include <Preferences.h>
#include <ArduinoJson.h>
#include <time.h>
#include <esp_display_panel.hpp>
#include <lvgl.h>
#include "lvgl_v8_port.h"
#include "ui.h"

#if __has_include("secrets.h")
#include "secrets.h"
#else
#error "Copie secrets.example.h para secrets.h e preencha o Wi-Fi"
#endif

using namespace esp_panel::drivers;
using namespace esp_panel::board;

// Contra o chuvisco/tremida: o perfil da placa usa 26 MHz. Clock menor e bounce buffer maior
// reduzem a disputa pela PSRAM entre a tela RGB, a LVGL e o Wi-Fi. 16 MHz dá cerca de 60 Hz.
static const uint32_t LCD_PCLK_HZ = 16 * 1000 * 1000;
static const uint32_t LCD_BOUNCE_LINES = 20;
static const uint32_t SAVE_EVERY_MS = 60000;   // grava na flash no máximo 1x por minuto
static const size_t MAX_BODY = 8192;

static MonitorData data;
static WebServer server(80);
static Preferences prefs;
static String last_body;          // último JSON recebido (também servido em GET /usage)
static int64_t last_received_at = 0;
static bool dirty = false, from_flash = false, fresh = false;
static uint32_t last_save_ms = 0;

static uint32_t clock_ms() { return millis(); }

static int64_t now_epoch() {
    time_t t = time(nullptr);
    return t > 1700000000 ? (int64_t)t : 0;
}

static void copy_str(char *dst, size_t n, JsonVariantConst v) {
    const char *s = v.is<const char *>() ? v.as<const char *>() : "";
    strncpy(dst, s, n - 1);
    dst[n - 1] = 0;
}

static void read_window(MonWindow &w, JsonVariantConst j) {
    w.present = !j.isNull();
    if (!w.present) return;
    w.pct = j["pct"] | 0.0f;
    w.expired = j["expired"] | false;
    w.resets_at = j["resets_at"].isNull() ? 0 : j["resets_at"].as<int64_t>();
}

static bool parse_view(const char *body, size_t len, int64_t received_at) {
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
    data.valid = true;
    data.server_now = received_at;
    data.fetched_ms = millis() - (uint32_t)((now && now > received_at) ? (now - received_at) * 1000 : 0);
    int64_t skew = received_at - pc_now;  // corrige diferença entre o relógio do PC e o da placa
    data.tz_offset_s = doc["tz_offset_s"] | 0;

    JsonVariantConst L = doc["limits"];
    data.has_obs = !L["observed_at"].isNull();
    data.observed_at = data.has_obs ? L["observed_at"].as<int64_t>() + skew : 0;
    data.stale = L["stale"] | true;
    read_window(data.five, L["five_hour"]);
    read_window(data.week, L["seven_day"]);

    data.runs_total = doc["totals"]["runs"] | 0;
    data.agents_total = doc["totals"]["agents"] | 0;
    data.pending_total = doc["totals"]["pending"] | 0;

    data.run_count = 0;
    for (JsonVariantConst r : doc["runs"].as<JsonArrayConst>()) {
        if (data.run_count >= MON_MAX_RUNS) break;
        MonRun &m = data.runs[data.run_count++];
        copy_str(m.name, sizeof(m.name), r["name"]);
        copy_str(m.project, sizeof(m.project), r["project"]);
        copy_str(m.model, sizeof(m.model), r["model"]);
        copy_str(m.status, sizeof(m.status), r["status"]);
        m.agents = r["agents"] | 0;
        m.elapsed_s = r["elapsed_s"].isNull() ? -1 : r["elapsed_s"].as<int32_t>();
        m.idle_s = r["idle_s"].isNull() ? -1 : r["idle_s"].as<int32_t>();
    }

    JsonVariantConst p = doc["pending"][0];
    copy_str(data.pending_name, sizeof(data.pending_name), p["name"]);
    copy_str(data.pending_msg, sizeof(data.pending_msg), p["message"]);

    JsonVariantConst last = doc["last"];
    data.has_last = !last.isNull();
    if (data.has_last) {
        copy_str(data.last_name, sizeof(data.last_name), last["name"]);
        copy_str(data.last_model, sizeof(data.last_model), last["model"]);
        data.last_ctx_pct = last["ctx_pct"].isNull() ? -1.0f : last["ctx_pct"].as<float>();
        data.last_in_tokens = last["in_tokens"] | 0L;
        data.last_out_tokens = last["out_tokens"] | 0L;
        data.last_cost = last["cost_usd"] | 0.0f;
    }
    return true;
}

static void push_to_ui() {
    lvgl_port_lock(-1);
    ui_set_data(&data);
    lvgl_port_unlock();
}

static void set_net_info() {
    if (WiFi.status() == WL_CONNECTED)
        snprintf(data.net_info, sizeof(data.net_info), "IP %s", WiFi.localIP().toString().c_str());
    else
        snprintf(data.net_info, sizeof(data.net_info), "sem Wi-Fi (%s)", WIFI_SSID);
}

static void save_state() {
    prefs.putBytes("body", last_body.c_str(), last_body.length());
    prefs.putLong64("rcv", last_received_at);
    dirty = false;
    last_save_ms = millis();
}

static void handle_post() {
#ifdef MONITOR_TOKEN
    if (server.header("X-Monitor-Token") != MONITOR_TOKEN) { server.send(401, "text/plain", "token"); return; }
#endif
    const String &body = server.arg("plain");
    if (body.length() == 0 || body.length() > MAX_BODY) { server.send(400, "text/plain", "corpo invalido"); return; }
    int64_t rcv = now_epoch();
    if (!parse_view(body.c_str(), body.length(), rcv)) { server.send(400, "text/plain", "json invalido"); return; }
    last_body = body;
    last_received_at = data.server_now;
    fresh = true;
    set_net_info();
    push_to_ui();
    if (!last_save_ms) save_state(); else dirty = true;
    server.send(204);
}

static void load_state() {
    size_t n = prefs.getBytesLength("body");
    if (!n || n > MAX_BODY) return;
    char *buf = (char *)malloc(n + 1);
    if (!buf) return;
    prefs.getBytes("body", buf, n);
    buf[n] = 0;
    last_body = buf;
    free(buf);
    last_received_at = prefs.getLong64("rcv", 0);
    if (parse_view(last_body.c_str(), last_body.length(), last_received_at)) {
        from_flash = true;
        Serial.println("Último estado carregado da flash");
    }
}

void setup() {
    Serial.begin(115200);
    Serial.println("Claude Monitor");

    Board *board = new Board();
    if (!board->init()) {
        Serial.println("Falha ao iniciar a placa");
        return;
    }
    auto lcd = board->getLCD();
    auto bus = lcd->getBus();
    if (bus->getBasicAttributes().type == ESP_PANEL_BUS_TYPE_RGB) {
        auto rgb = static_cast<BusRGB *>(bus);
        rgb->configRGB_FreqHz(LCD_PCLK_HZ);
        rgb->configRGB_BounceBufferSize(lcd->getFrameWidth() * LCD_BOUNCE_LINES);
    }
#if LVGL_PORT_AVOID_TEARING_MODE
    lcd->configFrameBufferNumber(LVGL_PORT_DISP_BUFFER_NUM);
#endif
    if (!board->begin()) {
        Serial.println("Falha ao iniciar tela/toque (confira PSRAM = OPI PSRAM)");
        return;
    }
    if (!lvgl_port_init(lcd, board->getTouch())) {
        Serial.println("Falha ao iniciar a LVGL");
        return;
    }

    lvgl_port_lock(-1);
    ui_set_clock(clock_ms);
    ui_create();
    lvgl_port_unlock();

    prefs.begin("monitor", false);
    load_state();
    set_net_info();
    push_to_ui();

    WiFi.mode(WIFI_STA);
    WiFi.setSleep(false);
    WiFi.setHostname("claude-monitor");
    WiFi.begin(WIFI_SSID, WIFI_PASSWORD);

    const char *headers[] = {"X-Monitor-Token"};
    server.collectHeaders(headers, 1);
    server.on("/usage", HTTP_POST, handle_post);
    server.on("/usage", HTTP_GET, []() { server.send(200, "application/json", last_body.length() ? last_body : String("{}")); });
    server.on("/", HTTP_GET, []() {
        server.send(200, "text/plain", "Claude Monitor. POST /usage com o JSON do relay.mjs; GET /usage mostra o ultimo recebido.\n");
    });
}

void loop() {
    static bool online = false, ntp_fixed = false;
    static uint32_t last_wifi_try = 0;

    if (WiFi.status() != WL_CONNECTED) {
        if (online) { online = false; set_net_info(); push_to_ui(); }
        if (millis() - last_wifi_try > 15000) {
            last_wifi_try = millis();
            Serial.println("Conectando ao Wi-Fi...");
            WiFi.disconnect();
            WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
        }
        delay(200);
        return;
    }
    if (!online) {
        online = true;
        Serial.printf("Wi-Fi ok: %s\n", WiFi.localIP().toString().c_str());
        configTime(0, 0, "pool.ntp.org", "time.google.com");
        server.begin();
        MDNS.begin("claude-monitor");
        MDNS.addService("http", "tcp", 80);
        set_net_info();
        push_to_ui();
    }
    // Estado vindo da flash: quando a hora da internet chega, recalcula as idades.
    if (!ntp_fixed && now_epoch()) {
        ntp_fixed = true;
        if (from_flash && !fresh && parse_view(last_body.c_str(), last_body.length(), last_received_at)) push_to_ui();
    }
    server.handleClient();
    if (dirty && millis() - last_save_ms >= SAVE_EVERY_MS) save_state();
    delay(2);
}
