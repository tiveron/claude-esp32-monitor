# Firmware do painel

> Guia completo para montar e gravar: [Português](../../docs/pt-BR/firmware.md) · [English](../../docs/en/firmware.md).

Painel do Claude Monitor para a ESP32-4848S040. Não precisa de serviço no PC: o Claude Code (via `collector/relay.mjs`) envia a tela pronta para a placa em `POST /usage`. A placa guarda o último estado na flash e pega a hora da internet (NTP).

## Antes de compilar

1. Bibliotecas (Ferramentas > Gerenciar Bibliotecas): **lvgl 8.4.0** (não a 9) e **ArduinoJson 7.x** (testado com 7.4.3). As da tela já estão instaladas (ESP32_Display_Panel 2.0.0, ESP32_IO_Expander 2.0.0, esp-lib-utils 0.2.3).
2. Wi-Fi: não precisa de `secrets.h`. Sem rede salva, a placa abre a rede `Claude-Monitor-XXXX` e mostra um QR code; escolha o Wi-Fi pelo celular (detalhes em [Wi-Fi e configurações](../../docs/pt-BR/wifi.md)). O `secrets.h` continua opcional para `MONITOR_TOKEN`, `BUZZER_PIN` e um Wi-Fi de reserva (`WIFI_SSID`/`WIFI_PASSWORD`, usado só enquanto nenhuma rede tiver sido salva pela tela).
3. Instalador do Claude Code (onde o Claude Code roda; no seu caso, no WSL): `node collector/install-claude-settings.mjs`. Ele usa `http://claude-monitor.local`; `--board http://IP` continua valendo.

## Opções da placa (iguais ao teste de hardware)

ESP32S3 Dev Module · Flash 16MB · QIO 80MHz · **PSRAM: OPI PSRAM** · Partition 16M Flash (3MB APP/9.9MB FATFS) · USB CDC On Boot: Disabled.

## Arquivos

| Arquivo | O que é |
| --- | --- |
| `claude_monitor.ino` | Placa, Wi-Fi (rede salva, rede própria para configurar, botão BOOT), servidor HTTP (`POST /usage`), mDNS, flash e NTP |
| `ota.cpp` / `ota.h` | Atualização pela rede: ArduinoOTA (porta de rede da IDE), `GET/POST /update` (navegador), senha, tela de progresso e volta automática para a versão anterior |
| `tela_diag.h` | Medição de quadros por segundo e tempo de desenho (página `/tela` e linha `Tela:` no serial) |
| `ota_page.h` | Página de atualização servida em `http://claude-monitor.local/update` |
| `lv_mem_split.c` / `.h` | Memória da LVGL: RAM interna enquanto sobra para o Wi-Fi, depois PSRAM |
| `wifi_page.h` | Página de configuração do Wi-Fi servida em `http://192.168.4.1` pela rede própria da placa |
| `ui.cpp` / `ui.h` | Tela em LVGL (abas Visão geral, Execuções, Consumo, a tela de detalhes de cada sessão, Configurações e Configurar o Wi-Fi) |
| `mascot.cpp` / `mascot.h` | Mascote robô animado (ocioso, trabalhando, esperando você), feito só com objetos LVGL |
| `monitor_data.h` | Estrutura com os dados de `/usage` |
| `monitor_parse.h` | Leitura de cada sessão do JSON (ArduinoJson), separada para testar no PC |
| `monitor_merge.h` | Várias máquinas: uma vaga por computador, junção das sessões, limites e consumo, máquina offline (testes em `../tools/sim/merge_test.cpp`) |
| `font_ui_*.c` | Fonte Inter com acentos (gerada por `../tools/gen_font.py`, licença SIL OFL) |
| `font_icon_*.c`, `icons.h` | Ícones [Lucide](https://lucide.dev) (licença ISC), gerados por `../tools/gen_icon_font.py` a partir do `lucide.ttf` do pacote npm `lucide-static` |
| `lvgl_v8_port.*`, `lv_conf.h` | Porta LVGL do exemplo oficial `lvgl_v8/simple_port` da ESP32_Display_Panel 2.0.0 |
| `esp_panel_*_conf.h` | Mesmas configurações do `hardware_test` (perfil `BOARD_JINGCAI_ESP32_4848S040C_I_Y_3`) |

## Uso

- A contagem regressiva roda na placa com a hora da internet.
- O selo do canto mostra a hora da última leitura e há quanto tempo foi; fica amarelo depois de 15 min. O valor continua na tela, inclusive depois de desligar e religar a placa.
- Troque de aba tocando no menu inferior ou arrastando o dedo para os lados; as telas deslizam. Na tela de detalhes, arrastar para a direita volta.
- As barras de limite e de contexto enchem devagar quando o valor muda. Sessão trabalhando tem um ponto pulsando; quando ela para, o cartão dá um brilho verde (vermelho se terminou com erro).
- **Alertas**: quando o Claude pede permissão (hooks `PermissionRequest`/`Notification`), a borda da tela pisca em amarelo e fica acesa até a aprovação sair; quando uma tarefa de mais de 2 min termina, a borda pisca em verde. Com `BUZZER_PIN` no `secrets.h`, toca também um bipe (a placa não tem buzzer de fábrica).
- **Avisos de contexto e de limite**: quando o contexto de uma sessão passa de 85% ou o limite de 5 horas/semana passa de 85%, a barra fica laranja, a borda pisca duas vezes e aparece uma faixa na visão geral por 60 s (toque fecha). Acima de 95% tudo fica vermelho. Depois disso fica só o indicador discreto: barra e porcentagem coloridas, selo "contexto NN%" no cartão da sessão e o mascote preocupado (sobrancelhas, gota de suor, olhos e antena na cor do aviso). Só avisa de novo se o nível subir. Os limiares são `WARN_CTX_PCT`, `CRIT_CTX_PCT`, `WARN_LIMIT_PCT`, `CRIT_LIMIT_PCT` e `WARN_BANNER_S` no começo da `ui.cpp`.
- Toque num cartão de sessão para ver os detalhes dela (contexto, tokens, custo, subagentes, ferramenta, repositório...). Arraste para rolar e toque em **‹** para voltar. Se a sessão sair da lista com a tela aberta, ela continua mostrando os últimos dados com o aviso "Saiu da lista".
- **Consumo** (3ª aba): custo estimado de hoje e de 7 dias e um gráfico de barras que cresce ao abrir. A pílula **Hoje | Semana** alterna entre o limite de 5 horas hora a hora e o pico de cada dia. A linha tracejada é o `WARN_LIMIT_PCT`; barras acima dela ficam vermelhas, e hoje (ou a hora atual) fica em coral forte. Sem histórico, mostra "Coletando dados". Os dados vêm do coletor (`hist` no JSON).
- Sem notícias do Claude Code por 30 min, as execuções somem (sessões consideradas encerradas).
- **Várias máquinas**: cada `POST /usage` traz `machine` (nome do computador; sem o campo, vale `PC`). A placa guarda os dados de até `MON_MAX_MACHINES` (4) máquinas, cada uma numa vaga com cor própria, e junta tudo (`monitor_merge.h`): sessões ordenadas como no coletor (aguardando, rodando, 2º plano...) até `MON_MAX_RUNS` (10); totais somados; limites da leitura mais nova; Consumo com o maior pico de 5 horas e a soma dos custos por dia. Máquina calada por `MON_OFFLINE_S` (5 min) fica **offline**: as sessões dela saem da tela e o cabeçalho na aba Execuções diz "offline · há X". Depois de `MON_HIDE_S` (30 min) ela some da lista, mas o custo dela continua no Consumo até a vaga ser usada por outra máquina. Uma 5ª máquina ocupa a vaga da que está há mais tempo calada. Os dados das máquinas ficam na PSRAM. Na flash fica só o último JSON recebido (os limites voltam depois de religar; as outras máquinas reaparecem no próximo envio delas).
- `GET http://IP-DA-PLACA/usage` mostra o último JSON recebido (de qualquer máquina), para conferir.

![Aba Execuções com uma máquina offline](../../docs/img/maquinas-offline.png)

- **Protetor de tela**: depois de 5 min (ajustável) sem toque e sem nada acontecendo (nenhuma sessão trabalhando, em 2º plano ou esperando você, nenhuma aprovação pendente, nenhuma faixa de aviso ou moldura de alerta na tela), a tela escurece e mostra o robô dormindo com um relógio, mudando de lugar a cada minuto, com brilho de 12%. Mais 30 min assim e o backlight apaga. Tocar na tela acorda (esse primeiro toque não aperta nada por baixo); uma sessão começando a trabalhar (ou indo para 2º plano), um pedido de aprovação, uma tarefa longa terminando ou um aviso de limite/contexto acordam sozinhos. A troca de tela acontece com o backlight no escuro, então fica suave. Tempo do protetor, tempo para apagar e brilho normal se ajustam na engrenagem (Configurações); `SAVER_AFTER_S`, `SAVER_OFF_AFTER_S`, `BRIGHT_AWAKE` no começo da `ui.cpp` são só o padrão de fábrica, e `BRIGHT_SAVER` é o brilho do protetor. Entrar e sair do protetor não grava na flash. O monitor serial mostra `Protetor de tela`, `Tela apagada` e `Tela acordada`.

![Protetor de tela e acordar](../../docs/img/protetor-de-tela.png)

## Wi-Fi e configurações

- **Rede própria para configurar**: abre sem rede salva, quando a rede salva não conecta (`SETUP_AFTER_BOOT_MS` 45 s depois de ligar, `SETUP_AFTER_DROP_MS` 5 min depois de cair) ou pelo botão **Trocar rede Wi-Fi**. Nome `Claude-Monitor-` + fim do MAC; senha aleatória nova a cada vez, só na tela. Um servidor DNS responde qualquer nome com o IP da placa, e o DHCP entrega a placa como DNS e o endereço do portal (opção 114, Android 11+ e iOS 14+). Os testes de internet conhecidos (`/generate_204`, `/gen_204`, `/hotspot-detect.html`, `/connecttest.txt`, `/ncsi.txt`, `/redirect`, `/canonical.html`, `/success.txt`) e qualquer outro endereço recebem um desvio 302 para `http://192.168.4.1/`, então o celular abre a página sozinho (portal cativo). Sem isso, o Android marca a rede como "sem internet" e manda o tráfego pelos dados móveis.
- A página lista as redes por sinal, a placa testa a escolhida por até 20 s e **só grava se conectar**. Senha errada ou rede fora de alcance aparecem na tela e na página.
- Aberta sozinha e sem ninguém conectado nela, a placa tenta a rede salva a cada minuto e fecha a rede própria quando ela volta.
- **Botão BOOT** segurado 5 s: apaga o Wi-Fi salvo e abre a configuração (`RESET_WIFI_PIN`, -1 desliga).
- **Configurações** (engrenagem): brilho (10 a 100%), protetor de tela, apagar a tela, apagar agora, Wi-Fi atual (rede, sinal, IP, `claude-monitor.local`), trocar rede, versão e tempo ligada. Gravação 3 s depois do último ajuste (`SETTINGS_SAVE_DELAY_MS`), só se algo mudou. O brilho muda na hora enquanto o dedo arrasta, sem gravar.
- Todas as gravações na flash (estado, ajustes, Wi-Fi) passam por `flash_write`, que baixa o clock da tela durante a escrita, como no PR 4. `WiFi.persistent(false)` impede a biblioteca de gravar o Wi-Fi por conta própria.
- `FW_VERSION` no topo do `.ino` aparece em Configurações > Sobre e atualização, em `GET /` e em `/update`, junto com a data da compilação.

## Atualização pela rede (OTA)

Passo a passo para quem usa no [guia de firmware](../../docs/pt-BR/firmware.md#atualizar-pela-rede-ota). Detalhes:

- **Partição**: `16M Flash (3MB APP/9.9MB FATFS)` já tem `app0` e `app1` de 3 MB e `otadata`. O firmware tem ~1,6 MB. Não troque para um esquema sem OTA ("Huge APP"): a atualização pela rede deixa de funcionar.
- **Senha**: `OTA_PASSWORD` no `secrets.h`, ou uma aleatória criada no primeiro boot (NVS `ota`/`pass`) e mostrada em Configurações ao tocar. A IDE autentica pelo desafio da ArduinoOTA (a senha não passa pela rede); o navegador manda a senha no cabeçalho `X-OTA-Password` (rede local, HTTP). Senha errada espera 1,5 s antes de responder.
- **Conferência do arquivo** (navegador): começo do arquivo com `0xE9`, chip ESP32-S3 e a descrição de app (`0xABCD5432`) no lugar, o que recusa `.bootloader`, `.partitions` e `.merged`. Tamanho maior que o espaço livre é recusado antes de gravar. No fim, `Update.end()` confere o hash da imagem antes de trocar a partição de boot.
- **Volta automática** (rollback): o bootloader do core 3.3.13 vem com `CONFIG_BOOTLOADER_APP_ROLLBACK_ENABLE`. `verifyRollbackLater()` (em `ota.cpp`) devolve `true`, então a versão nova começa "em teste": `ota_loop` chama `esp_ota_mark_app_valid_cancel_rollback()` depois de conectar ao Wi-Fi e completar 30 s (`CONFIRM_AFTER_MS`). Se reiniciar antes disso (travou, reset), o bootloader volta para a anterior; se não conectar em 3 min (`ROLLBACK_AFTER_MS`), `esp_ota_mark_app_invalid_rollback_and_reboot()` volta. Gravar por cabo zera tudo (a IDE grava o `boot_app0.bin`).
- **Chuvisco**: antes da primeira escrita a tela de progresso é desenhada; depois o clock da tela cai para 6 MHz (`LCD_PCLK_SAVE_HZ`) até o fim, como nas outras gravações. O robô dessa tela fica parado e a barra só redesenha quando muda 1%. Pode haver um pouco de chuvisco durante a transferência; some ao reiniciar. Nenhuma outra gravação na flash acontece durante a atualização.
- **Interface**: a IDE e o navegador bloqueiam o `loop()` enquanto gravam; a LVGL continua na tarefa dela (núcleo 0) mostrando o progresso. A tela de atualização fica acima de tudo, acende a tela se estava no protetor ou apagada, e em caso de erro some sozinha em 12 s ou com um toque.
- **mDNS**: o `.ino` inicia o mDNS; `ota_network_up()` liga a ArduinoOTA (porta 3232) e anuncia `_arduino._tcp`, que é o que faz a placa aparecer em Ferramentas > Porta.
- Monitor serial: `Atualização começou`, `Atualização: N%`, `Versão nova confirmada`, `Versão nova não conectou ao Wi-Fi: voltando para a anterior`.

## Fluidez das animações

- A LVGL desenha no **núcleo 0**. A interrupção da tela RGB, que copia o quadro da PSRAM para o bounce buffer umas 60 vezes por segundo, fica no núcleo 1; antes as duas dividiam o mesmo núcleo. Para voltar, `LVGL_PORT_TASK_CORE` em `lvgl_v8_port.h`.
- Quadro a cada 22 ms, no ritmo do painel a 12 MHz (~45 quadros/s). Desenhar mais rápido que o painel só gastaria PSRAM (`LV_DISP_DEF_REFR_PERIOD` no `lv_conf.h`). Toque lido a cada 16 ms.
- **Troca de aba com "fotos"** (`TAB_SNAPSHOT` em `ui.cpp`): redesenhar a aba inteira custava até ~90 ms por quadro, e o deslize saía com 3 ou 4 quadros. Agora a aba que sai é copiada da própria tela, a que entra é desenhada uma vez numa imagem na PSRAM (`lv_snapshot`), e o deslize move só as duas imagens. No fim, as abas de verdade voltam no lugar. As barras do Consumo crescem depois do deslize. `TAB_SNAPSHOT 0` volta ao jeito antigo.
- O tempo de cada cartão ("1m 41s") tem rótulo próprio, e o selo "leitura" do canto tem a largura do texto. Antes, a linha inteira dos três cartões era redesenhada a cada segundo (tranco de 30–40 ms no robô).
- Buffer de desenho: **um** de 40 linhas na RAM interna (`LVGL_PORT_BUFFER_SIZE_HEIGHT`, `LVGL_PORT_BUFFER_NUM`), a mesma RAM dos dois de 20 linhas de antes. Na tela RGB a cópia para o quadro é síncrona, então o segundo buffer nunca trabalhava em paralelo; com um só de 40 linhas cada quadro sai em metade dos pedaços. Com dois de 40 linhas faltou RAM interna para o Wi-Fi iniciar: a placa abria a configuração como `Claude-Monitor-0000` e a rede não aparecia. Os objetos da LVGL também ficam na RAM interna só enquanto sobram 80 KB livres; depois vão para a PSRAM (`lv_mem_split.c`, `LVM_KEEP_INTERNAL`). O Wi-Fi agora inicia antes da tela, e o monitor serial mostra a RAM interna livre em cada etapa (`RAM interna livre ...`) e `FALHA ao iniciar o Wi-Fi` se não houver memória.
- `memcpy`/`memset` da ESP-IDF no lugar dos da LVGL.
- Para medir na placa: abra `http://claude-monitor.local/tela` (quadros por segundo, ms por quadro e RAM dos últimos 30 s). Depois de cada animação o monitor serial mostra `Tela: N quadros/s, M ms por quadro`. No PC: `sh firmware/tools/sim/build.sh bench`.
- Pulsos do mascote (antena, "z", gota) mudam de opacidade em degraus de 4 em vez de 16: antes mudavam só umas 7 vezes por segundo.
- Opcional, não testado: `LV_ATTRIBUTE_FAST_MEM IRAM_ATTR` no `lv_conf.h` (explicado lá).

## Chuvisco na tela

A tela RGB lê o quadro direto da PSRAM o tempo todo. Gravar na flash desliga a PSRAM por alguns milissegundos e, nesse intervalo, a tela pode mostrar ruído (problema conhecido do ESP32-S3, ver o [FAQ da Espressif](https://docs.espressif.com/projects/esp-faq/en/latest/software-framework/peripherals/lcd.html)). Por isso:

- o clock da tela fica em **12 MHz** (~45 quadros/s no painel) com bounce buffer de 20 linhas. Com 16 MHz ainda chovia; com 12 MHz o chuvisco sumiu no teste pela página `/tela?pclk=12` (07/12/2026);
- a placa só grava o estado quando os limites mudam (no máximo a cada 10 min, e 1x por hora no máximo sem mudança);
- durante a gravação o clock da tela cai para 6 MHz, o que dá folga ao bounce buffer.

Cada gravação aparece no monitor serial como `Estado gravado na flash (N ms)`. Se o chuvisco ainda aparecer, veja se coincide com essa linha.

### Testar o clock sem gravar o firmware

`http://claude-monitor.local/tela?pclk=12` troca o clock da tela na hora (8 a 26 MHz) e volta ao padrão ao reiniciar. Se o chuvisco some com 12 ou 14 MHz, a causa é a PSRAM sem fôlego (tela, LVGL e Wi-Fi disputando) e vale fixar esse valor em `LCD_PCLK_HZ`. Se continua igual, a causa é outra (gravação na flash, que aparece no serial, ou o sinal do painel). Abaixo de ~12 MHz a tela atualiza menos de 45 vezes por segundo e pode piscar.
