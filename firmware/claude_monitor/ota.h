#pragma once
// Atualização do firmware pela rede (OTA), sem cabo:
//  - Arduino IDE: a placa aparece como porta de rede (ArduinoOTA, porta 3232, com senha);
//  - navegador: http://claude-monitor.local/update recebe o .bin exportado pela IDE.
// Gravando, a tela mostra o progresso. A versão nova só é aceita depois de iniciar e conectar
// ao Wi-Fi; se travar, reiniciar ou não conectar, a placa volta sozinha para a versão anterior.
#include <Arduino.h>
#include <WebServer.h>

// Cabeçalhos HTTP que a página /update envia (inclua no server.collectHeaders do .ino).
#define OTA_HDR_PASS "X-OTA-Password"
#define OTA_HDR_SIZE "X-OTA-Size"

// Pedido ao .ino: true = vai gravar muito na flash (baixe o clock da tela); false = terminou.
typedef void (*OtaLcdSlowFn)(bool slow);

// Chamar no setup(), depois da ui_create(): lê/gera a senha, registra /update e mostra os dados
// nas configurações. version = FW_VERSION; built = data da compilação.
void ota_init(WebServer &server, const char *hostname, const char *version, const char *built, OtaLcdSlowFn lcd_slow);
// Chamar quando o Wi-Fi conecta, depois do MDNS.begin(): liga o ArduinoOTA e anuncia a porta de rede.
void ota_network_up(void);
// Chamar no loop(). Atende a IDE, reinicia depois de uma atualização pelo navegador e confirma
// (ou desfaz) a versão nova.
void ota_loop(bool wifi_connected);
// true enquanto grava (o .ino não deve gravar outras coisas na flash).
bool ota_busy(void);
