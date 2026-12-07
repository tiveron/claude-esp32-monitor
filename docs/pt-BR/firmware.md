# Firmware: compilar, gravar e OTA

[← Voltar ao README](../../README.pt-BR.md) · [English](../en/firmware.md)

Você grava por cabo uma vez. Depois, as atualizações vão pelo Wi-Fi (OTA).

## 1. Instalar a Arduino IDE e o core ESP32

1. Instale a [Arduino IDE](https://www.arduino.cc/en/software) (os passos abaixo seguem os menus da IDE 2.x).
2. Instale o core **esp32 by Espressif Systems** em *Ferramentas > Placa > Gerenciador de Placas*. Testado com a **3.3.13**.

## 2. Instalar as bibliotecas

Em *Ferramentas > Gerenciar Bibliotecas*, instale exatamente estas versões:

| Biblioteca | Versão |
| --- | --- |
| ESP32_Display_Panel | 2.0.0 |
| ESP32_IO_Expander | 2.0.0 (dependência) |
| esp-lib-utils | 0.2.3 (dependência; a 0.3.x não foi testada) |
| lvgl | **8.4.0** (não use a 9.x) |
| ArduinoJson | 7.4.3 |

A pasta do sketch já traz o `lv_conf.h` e os `esp_panel_*_conf.h` necessários, então não é preciso mexer em nada dentro das bibliotecas.

## 3. Abrir o sketch

Abra `firmware/claude_monitor/claude_monitor.ino`.

### `secrets.h` (opcional)

O Wi-Fi é configurado pelo celular, então você **não** precisa do `secrets.h` para começar. Crie só se quiser uma destas opções: copie `secrets.example.h` para `secrets.h` na mesma pasta e descomente o que precisar.

| Define | O que faz |
| --- | --- |
| `WIFI_SSID` / `WIFI_PASSWORD` | Rede de reserva, usada só enquanto nenhuma rede tiver sido salva pela tela |
| `MONITOR_TOKEN` | A placa só aceita `POST /usage` com o cabeçalho `X-Monitor-Token` igual a este valor (defina a variável de ambiente `MONITOR_TOKEN` igual onde o Claude Code roda) |
| `BUZZER_PIN` | GPIO de um buzzer passivo opcional |
| `OTA_PASSWORD` | Sua própria senha de OTA. Sem ela, a placa cria uma aleatória no primeiro boot |

O `secrets.h` está no `.gitignore`.

## 4. Opções da placa

Em *Ferramentas*:

| Opção | Valor |
| --- | --- |
| Placa | ESP32S3 Dev Module |
| Flash Size | 16MB (128Mb) |
| Flash Mode | QIO 80MHz |
| PSRAM | **OPI PSRAM** (sem isso não há frame buffer e a tela fica apagada) |
| Partition Scheme | **16M Flash (3MB APP/9.9MB FATFS)** (o firmware tem cerca de 1,6 MB; esse esquema tem dois espaços de app, necessários para a OTA) |
| USB CDC On Boot | Disabled |

Não escolha um esquema "Huge APP": ele não tem o segundo espaço de app, e a OTA deixa de funcionar.

## 5. Primeira gravação por cabo

1. Escolha a porta COM da placa em *Ferramentas > Porta*. Para achar, desconecte e reconecte a placa e veja qual porta aparece.
2. Clique em **Carregar**. A primeira compilação demora.
3. Abra o monitor serial em **115200** baud para acompanhar o boot. A primeira linha é `Claude Monitor <versão> (compilado em <data>)`.
4. Sem rede salva, a tela mostra **Configurar o Wi-Fi** com um QR code. Continue em [Wi-Fi e configurações](wifi.md).

Depois de conectar, a placa mostra o IP e responde como **`claude-monitor.local`** (mDNS). Abra `http://claude-monitor.local/` para ver a versão do firmware, ou `/usage` para o último JSON recebido.

## Atualizar pela rede (OTA)

Depois da primeira gravação por cabo, as versões novas podem ir pelo Wi-Fi. O esquema de partição tem dois espaços de app de 3 MB: a versão nova é gravada no espaço livre enquanto a atual continua rodando, e só passa a valer depois de reiniciar.

### Senha

No primeiro boot a placa cria uma senha de atualização e a guarda. Veja em engrenagem > **Sobre e atualização** > Senha ("toque para ver"). Para usar uma sua, defina `OTA_PASSWORD` no `secrets.h`. Sem a senha certa a placa recusa a atualização.

![Atualização na tela da placa](../img/ota-tela.png)

### Pela Arduino IDE (mais simples)

1. Com a placa no Wi-Fi, abra *Ferramentas > Porta*. Em "Portas de rede" aparece **`claude-monitor at 192.168.x.x`**. Se não aparecer, espere um minuto ou reabra a IDE.
2. Escolha essa porta e clique em **Carregar** como sempre. A IDE pede a senha uma vez.
3. A placa mostra "Atualizando o firmware" com a porcentagem, depois "Atualizado!" e reinicia. Leva menos de um minuto.
4. Na primeira vez, o Windows pode perguntar se o `espota.exe` pode usar a rede: permita em **redes privadas** (a placa se conecta de volta no PC para buscar o arquivo).

### Pelo navegador

1. Na IDE: *Sketch > Exportar binário compilado*. Os arquivos ficam em `build/esp32.esp32.esp32s3/` dentro da pasta do sketch. Use o **`claude_monitor.ino.bin`**, não o `.bootloader.bin`, o `.partitions.bin` nem o `.merged.bin` (a placa recusa esses).
2. Abra `http://claude-monitor.local/update` (ou `http://<ip-da-placa>/update`), escolha o arquivo, digite a senha e clique em **Atualizar**.
3. A página e a tela mostram o progresso. Depois de reiniciar, a página mostra a versão e a data de compilação que voltaram, para conferir que a nova entrou.

![Página de atualização](../img/ota-pagina.png)

### Se algo der errado

- Se a transferência cair no meio, nada muda: a versão atual continua.
- Se a versão nova travar, reiniciar sozinha ou não conectar ao Wi-Fi em **3 minutos**, a placa volta para a anterior e as Configurações avisam "A última atualização não iniciou".
- A versão nova só é confirmada depois de conectar ao Wi-Fi e ficar **30 s** de pé.
- A gravação por cabo continua funcionando, para o caso de tudo falhar.

### Conferir a versão

Configurações mostra a versão (`FW_VERSION` no topo do `.ino`) e a data e hora da compilação, que mudam a cada gravação.

## Próximo passo

[Conectar a placa ao Wi-Fi →](wifi.md)
