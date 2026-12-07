// Atualização do firmware pela rede. Ver ota.h.
#include "ota.h"
#include <WiFi.h>
#include <ArduinoOTA.h>
#include <ESPmDNS.h>
#include <Update.h>
#include <Preferences.h>
#include <esp_ota_ops.h>
#include <esp_app_desc.h>
#include <esp_image_format.h>
#include "lvgl_v8_port.h"
#include "ui.h"
#include "ota_page.h"

#if __has_include("secrets.h")
#include "secrets.h"
#endif

static const uint16_t OTA_PORT = 3232;
// A versão nova precisa conectar ao Wi-Fi e ficar de pé este tempo para ser aceita.
static const uint32_t CONFIRM_AFTER_MS = 30000;
// Sem Wi-Fi até aqui, a versão nova é desfeita (ela chegou pela rede: a rede funcionava).
static const uint32_t ROLLBACK_AFTER_MS = 3 * 60000;
static const uint32_t FAIL_SHOW_MS = 12000;   // tempo da mensagem de erro na tela
static const uint32_t WRONG_PASS_DELAY_MS = 1500;

/* A biblioteca chama estas funções (fracas) no início: com true, a decisão de manter a versão nova
   fica com a gente (ota_loop). Fica num .cpp porque a IDE gera protótipos para as funções do .ino. */
extern "C" bool verifyRollbackLater() { return true; }

static WebServer *srv = nullptr;
static OtaLcdSlowFn lcd_slow_fn = nullptr;
static Preferences prefs;
static String password;
static bool pass_from_secrets = false;
static bool started = false, busy = false, pending_verify = false;
static uint32_t reboot_at = 0, hide_at = 0;
static int last_pct = -1;
static UiOtaInfo info;
// Envio pelo navegador
static String web_err;
static size_t web_size = 0, web_done = 0;
static bool web_auth = false;

bool ota_busy(void) { return busy; }

static void ui_progress(int phase, int pct, const char *msg) {
    lvgl_port_lock(-1);
    ui_ota_progress(phase, pct, msg);
    lvgl_port_unlock();
}

static void lcd_slow(bool slow) {
    if (lcd_slow_fn) lcd_slow_fn(slow);
}

// Antes de gravar: tela de progresso já desenhada, depois clock da tela baixo (ver flash_write no .ino).
static void begin_screen(const char *source) {
    busy = true;
    last_pct = -1;
    hide_at = 0;
    ui_progress(UI_OTA_RUNNING, 0, source);
    delay(150);   // a tarefa da LVGL desenha a tela cheia antes da primeira gravação
    lcd_slow(true);
    Serial.printf("Atualização começou (%s)\n", source);
}

static void progress(size_t done, size_t total) {
    if (!total) return;
    int pct = (int)((uint64_t)done * 100 / total);
    if (pct == last_pct) return;
    last_pct = pct;
    ui_progress(UI_OTA_RUNNING, pct, nullptr);
    if (pct % 10 == 0) Serial.printf("Atualização: %d%%\n", pct);
}

static void finish_ok(void) {
    lcd_slow(false);
    ui_progress(UI_OTA_DONE, 100, nullptr);
    Serial.println("Atualização gravada. Reiniciando...");
    delay(600);   // dá tempo de mostrar "Atualizado!"
}

static void finish_fail(const char *msg) {
    lcd_slow(false);
    busy = false;
    ui_progress(UI_OTA_FAILED, last_pct < 0 ? 0 : last_pct, msg);
    hide_at = millis() + FAIL_SHOW_MS;
    if (!hide_at) hide_at = 1;
    Serial.printf("Atualização falhou: %s\n", msg);
}

/* ---------- senha ---------- */

static String random_pass(void) {
    static const char *abc = "abcdefghjkmnpqrstuvwxyz23456789";   // sem 0/o, 1/l/i
    String p;
    for (int i = 0; i < 8; i++) {
        if (i == 4) p += '-';
        p += abc[esp_random() % 31];
    }
    return p;
}

static void load_password(void) {
#ifdef OTA_PASSWORD
    password = OTA_PASSWORD;
    pass_from_secrets = password.length() > 0;
    if (pass_from_secrets) return;
#endif
    prefs.begin("ota", false);
    password = prefs.getString("pass", "");
    if (password.length() >= 8) return;
    password = random_pass();   // primeira vez: gera e guarda (aparece em Configurações)
    lcd_slow(true);
    delay(40);
    prefs.putString("pass", password);
    lcd_slow(false);
    Serial.println("Senha de atualização criada (veja em Configurações)");
}

// Comparação sem atalho (não revela quantos caracteres batem pelo tempo de resposta).
static bool pass_ok(const String &got) {
    if (got.length() != password.length() || !password.length()) return false;
    uint8_t diff = 0;
    for (size_t i = 0; i < got.length(); i++) diff |= (uint8_t)(got[i] ^ password[i]);
    return diff == 0;
}

/* ---------- conferência do arquivo enviado ---------- */

// O começo do .bin precisa ser um firmware de aplicativo para ESP32-S3 (não o bootloader, a tabela de
// partições ou o .merged, que também começam com 0xE9 mas não têm a descrição do app no lugar).
static const char *check_image(const uint8_t *b, size_t n) {
    if (n < sizeof(esp_image_header_t) + sizeof(esp_image_segment_header_t) + sizeof(esp_app_desc_t))
        return "Começo do arquivo curto demais.";
    const esp_image_header_t *h = (const esp_image_header_t *)b;
    if (h->magic != ESP_IMAGE_HEADER_MAGIC) return "Isto não é um firmware de ESP32 (.bin errado?).";
    if (h->chip_id != ESP_CHIP_ID_ESP32S3) return "Este firmware é para outro chip, não para o ESP32-S3.";
    const esp_app_desc_t *d = (const esp_app_desc_t *)(b + sizeof(esp_image_header_t) + sizeof(esp_image_segment_header_t));
    if (d->magic_word != ESP_APP_DESC_MAGIC_WORD)
        return "Arquivo errado: use o claude_monitor.ino.bin (não o .bootloader, .partitions ou .merged).";
    return nullptr;
}

/* ---------- navegador: /update ---------- */

static void web_upload(void) {
    HTTPUpload &up = srv->upload();
    if (up.status == UPLOAD_FILE_START) {
        web_err = "";
        web_done = 0;
        web_auth = pass_ok(srv->header(OTA_HDR_PASS));
        if (!web_auth) {
            web_err = "Senha errada. Ela aparece na tela da placa, em Configurações > Atualização.";
            Serial.println("Atualização pelo navegador: senha errada");
            delay(WRONG_PASS_DELAY_MS);
            return;
        }
        if (busy) { web_err = "Já tem uma atualização em andamento."; web_auth = false; return; }
        web_size = (size_t)srv->header(OTA_HDR_SIZE).toInt();
        const esp_partition_t *next = esp_ota_get_next_update_partition(nullptr);
        if (!next) { web_err = "Sem partição para atualizar (esquema de partição sem OTA?)."; web_auth = false; return; }
        if (web_size > next->size) {
            web_err = "Arquivo maior que o espaço do firmware (" + String(next->size / 1024) + " KB).";
            web_auth = false;
            return;
        }
        begin_screen("pelo navegador");
        if (!Update.begin(web_size ? web_size : UPDATE_SIZE_UNKNOWN, U_FLASH)) {
            web_err = String("Não deu para começar: ") + Update.errorString();
            finish_fail(web_err.c_str());
            web_auth = false;
        }
        return;
    }
    if (!web_auth || web_err.length()) {
        if (up.status == UPLOAD_FILE_ABORTED && busy) finish_fail("A conexão caiu no meio do envio. A versão atual continua.");
        return;
    }
    if (up.status == UPLOAD_FILE_WRITE) {
        if (web_done == 0) {
            const char *bad = check_image(up.buf, up.currentSize);
            if (bad) {
                web_err = bad;
                Update.abort();
                finish_fail(bad);
                return;
            }
        }
        if (Update.write(up.buf, up.currentSize) != up.currentSize) {
            web_err = String("Erro ao gravar: ") + Update.errorString();
            Update.abort();
            finish_fail(web_err.c_str());
            return;
        }
        web_done += up.currentSize;
        progress(web_done, web_size ? web_size : web_done);
    } else if (up.status == UPLOAD_FILE_END) {
        if (!Update.end(true)) {   // confere o tamanho e o hash do firmware antes de trocar
            web_err = String("Firmware recusado: ") + Update.errorString();
            finish_fail(web_err.c_str());
            return;
        }
        finish_ok();
    } else if (up.status == UPLOAD_FILE_ABORTED) {
        Update.abort();
        web_err = "A conexão caiu no meio do envio. A versão atual continua.";
        finish_fail(web_err.c_str());
    }
}

static void web_done_handler(void) {
    if (!web_auth && !web_err.length()) web_err = "Nenhum arquivo recebido.";
    if (web_err.length()) {
        bool auth = web_err.startsWith("Senha");
        srv->send(auth ? 401 : 400, "text/plain; charset=utf-8", web_err);
        return;
    }
    srv->sendHeader("Connection", "close");
    srv->send(200, "text/plain; charset=utf-8", "ok");
    reboot_at = millis() + 1200;   // reinicia no loop, depois de a resposta sair
    if (!reboot_at) reboot_at = 1;
}

static void web_info(void) {
    const esp_partition_t *next = esp_ota_get_next_update_partition(nullptr);
    String j = String("{\"version\":\"") + info.version + "\",\"built\":\"" + info.built + "\",\"slot\":" +
               String(next ? next->size : 0) + ",\"status\":" + String(info.status) + "}";
    srv->sendHeader("Cache-Control", "no-store");
    srv->send(200, "application/json", j);
}

/* ---------- Arduino IDE (ArduinoOTA) ---------- */

static const char *ide_error(ota_error_t e) {
    switch (e) {
        case OTA_AUTH_ERROR: return "Senha errada na Arduino IDE.";
        case OTA_BEGIN_ERROR: return "Não deu para começar (firmware grande demais?).";
        case OTA_CONNECT_ERROR: return "A placa não conseguiu falar com o computador (firewall?).";
        case OTA_RECEIVE_ERROR: return "A transferência parou no meio. A versão atual continua.";
        default: return "Firmware recusado no fim da gravação. A versão atual continua.";
    }
}

void ota_network_up(void) {
    if (started) return;
    started = true;
    ArduinoOTA.setPort(OTA_PORT);
    ArduinoOTA.setMdnsEnabled(false);   // o .ino já cuida do mDNS (claude-monitor.local)
    ArduinoOTA.setPassword(password.c_str());
    ArduinoOTA.setRebootOnSuccess(true);
    ArduinoOTA.onPrepare([]() { begin_screen("pela Arduino IDE"); });
    ArduinoOTA.onProgress([](unsigned int done, unsigned int total) { progress(done, total); });
    ArduinoOTA.onEnd([]() { finish_ok(); });
    ArduinoOTA.onError([](ota_error_t e) {
        if (e == OTA_AUTH_ERROR && !busy) {   // nem começou: só avisa
            ui_progress(UI_OTA_FAILED, 0, ide_error(e));
            hide_at = millis() + FAIL_SHOW_MS;
            Serial.println("Arduino IDE: senha errada");
            return;
        }
        finish_fail(ide_error(e));
    });
    ArduinoOTA.begin();
    MDNS.enableArduino(OTA_PORT, true);   // aparece na IDE em Ferramentas > Porta (porta de rede)
    Serial.printf("OTA pronto: porta de rede %u e http://%s/update\n", OTA_PORT, WiFi.localIP().toString().c_str());
}

/* ---------- início e loop ---------- */

void ota_init(WebServer &server, const char *hostname, const char *version, const char *built, OtaLcdSlowFn lcd_slow_cb) {
    srv = &server;
    lcd_slow_fn = lcd_slow_cb;
    ArduinoOTA.setHostname(hostname);
    load_password();

    memset(&info, 0, sizeof(info));
    snprintf(info.version, sizeof(info.version), "%s", version);
    snprintf(info.built, sizeof(info.built), "%s", built);
    snprintf(info.url, sizeof(info.url), "%s.local/update", hostname);
    snprintf(info.pass, sizeof(info.pass), "%s", pass_from_secrets ? "a do secrets.h" : password.c_str());
    info.pass_hidden = pass_from_secrets;

    const esp_partition_t *running = esp_ota_get_running_partition();
    esp_ota_img_states_t st;
    pending_verify = esp_ota_get_state_partition(running, &st) == ESP_OK && st == ESP_OTA_IMG_PENDING_VERIFY;
    const esp_partition_t *bad = esp_ota_get_last_invalid_partition();
    info.status = pending_verify ? UI_OTA_ST_TESTING : bad ? UI_OTA_ST_ROLLED_BACK : UI_OTA_ST_OK;
    Serial.printf("Firmware na partição %s%s\n", running ? running->label : "?",
                  pending_verify ? " (versão nova, em teste)" : bad ? " (a última atualização foi desfeita)" : "");
    if (!esp_ota_get_next_update_partition(nullptr)) Serial.println("Aviso: o esquema de partição não tem espaço para OTA");

    lvgl_port_lock(-1);
    ui_set_ota_info(&info);
    lvgl_port_unlock();

    server.on("/update", HTTP_GET, []() { srv->send(200, "text/html; charset=utf-8", OTA_PAGE); });
    server.on("/update/info", HTTP_GET, web_info);
    server.on("/update", HTTP_POST, web_done_handler, web_upload);
}

void ota_loop(bool wifi_connected) {
    if (started) ArduinoOTA.handle();   // durante a gravação pela IDE, fica aqui dentro até terminar

    if (reboot_at && (int32_t)(millis() - reboot_at) >= 0) {
        Serial.println("Reiniciando com a versão nova");
        delay(50);
        ESP.restart();
    }
    if (hide_at && (int32_t)(millis() - hide_at) >= 0) {
        hide_at = 0;
        ui_progress(UI_OTA_HIDDEN, 0, nullptr);
    }

    if (!pending_verify) return;
    if (wifi_connected && millis() > CONFIRM_AFTER_MS) {
        pending_verify = false;
        esp_ota_mark_app_valid_cancel_rollback();
        info.status = UI_OTA_ST_OK;
        lvgl_port_lock(-1);
        ui_set_ota_info(&info);
        lvgl_port_unlock();
        Serial.println("Versão nova confirmada (não volta mais para a anterior)");
    } else if (!wifi_connected && millis() > ROLLBACK_AFTER_MS) {
        Serial.println("Versão nova não conectou ao Wi-Fi: voltando para a anterior");
        ui_progress(UI_OTA_FAILED, 0, "A versão nova não conectou ao Wi-Fi. Voltando para a anterior...");
        delay(3000);
        esp_ota_mark_app_invalid_rollback_and_reboot();
    }
}
