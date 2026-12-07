# Firmware do painel

Painel do Claude Monitor para a ESP32-4848S040. Não precisa de serviço no PC: o Claude Code (via `collector/relay.mjs`) envia a tela pronta para a placa em `POST /usage`. A placa guarda o último estado na flash e pega a hora da internet (NTP).

## Antes de compilar

1. Bibliotecas (Ferramentas > Gerenciar Bibliotecas): **lvgl 8.4.0** (não a 9) e **ArduinoJson 7.x** (testado com 7.4.3). As da tela já estão instaladas (ESP32_Display_Panel 2.0.0, ESP32_IO_Expander 2.0.0, esp-lib-utils 0.2.3).
2. Copie `secrets.example.h` para `secrets.h` e preencha a rede Wi-Fi (2,4 GHz).
3. Depois de gravar, a placa mostra o próprio IP no canto superior direito. Use esse IP no instalador do Claude Code: `node collector/install-claude-settings.mjs --board http://IP-DA-PLACA` (rodar onde o Claude Code roda; no seu caso, no WSL). Vale reservar esse IP no roteador.

## Opções da placa (iguais ao teste de hardware)

ESP32S3 Dev Module · Flash 16MB · QIO 80MHz · **PSRAM: OPI PSRAM** · Partition 16M Flash (3MB APP/9.9MB FATFS) · USB CDC On Boot: Disabled.

## Arquivos

| Arquivo | O que é |
| --- | --- |
| `claude_monitor.ino` | Placa, Wi-Fi, servidor HTTP (`POST /usage`), flash e NTP |
| `ui.cpp` / `ui.h` | Tela em LVGL (abas Visão geral, Execuções, Detalhes e a tela de detalhes de cada sessão) |
| `mascot.cpp` / `mascot.h` | Mascote robô animado (ocioso, trabalhando, esperando você), feito só com objetos LVGL |
| `monitor_data.h` | Estrutura com os dados de `/usage` |
| `monitor_parse.h` | Leitura de cada sessão do JSON (ArduinoJson), separada para testar no PC |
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
- Sem notícias do Claude Code por 30 min, as execuções somem (sessões consideradas encerradas).
- `GET http://IP-DA-PLACA/usage` mostra o último JSON recebido, para conferir.
- **Protetor de tela**: depois de 5 min sem toque e sem nada acontecendo (nenhuma sessão trabalhando, em 2º plano ou esperando você, nenhuma aprovação pendente, nenhuma faixa de aviso ou moldura de alerta na tela), a tela escurece e mostra o robô dormindo com um relógio, mudando de lugar a cada minuto, com brilho de 12%. Mais 30 min assim e o backlight apaga. Tocar na tela acorda (esse primeiro toque não aperta nada por baixo); uma sessão começando a trabalhar (ou indo para 2º plano), um pedido de aprovação, uma tarefa longa terminando ou um aviso de limite/contexto acordam sozinhos. A troca de tela acontece com o backlight no escuro, então fica suave. Ajustes no começo da `ui.cpp`: `SAVER_AFTER_S`, `SAVER_OFF_AFTER_S` (0 = nunca apaga), `BRIGHT_SAVER`, `BRIGHT_AWAKE`. Nada disso grava na flash. O monitor serial mostra `Protetor de tela`, `Tela apagada` e `Tela acordada`.

![Protetor de tela e acordar](../../docs/img/protetor-de-tela.png)

## Fluidez das animações

- A LVGL desenha no **núcleo 0**. A interrupção da tela RGB, que copia o quadro da PSRAM para o bounce buffer umas 60 vezes por segundo, fica no núcleo 1; antes as duas dividiam o mesmo núcleo. Para voltar, `LVGL_PORT_TASK_CORE` em `lvgl_v8_port.h`.
- Quadro a cada 16 ms (era 30 ms, que limitava a ~33 quadros/s) e toque lido a cada 16 ms (`lv_conf.h`).
- Buffer de desenho de 40 linhas na RAM interna (era 20): a tela cheia sai em 12 pedaços em vez de 24 (`LVGL_PORT_BUFFER_SIZE_HEIGHT`). Se a placa reclamar de memória ao iniciar, volte para 20.
- `memcpy`/`memset` da ESP-IDF no lugar dos da LVGL.
- Para medir na placa: `LV_USE_PERF_MONITOR 1` no `lv_conf.h` mostra quadros/s e CPU no canto. No PC: `sh firmware/tools/sim/build.sh bench`.
- Opcional, não testado: `LV_ATTRIBUTE_FAST_MEM IRAM_ATTR` no `lv_conf.h` (explicado lá).
- O clock da tela (PCLK 16 MHz) **não mudou**, por causa do chuvisco.

## Chuvisco na tela

A tela RGB lê o quadro direto da PSRAM o tempo todo. Gravar na flash desliga a PSRAM por alguns milissegundos e, nesse intervalo, a tela pode mostrar ruído (problema conhecido do ESP32-S3, ver o [FAQ da Espressif](https://docs.espressif.com/projects/esp-faq/en/latest/software-framework/peripherals/lcd.html)). Por isso:

- o clock da tela fica em 16 MHz com bounce buffer de 20 linhas;
- a placa só grava o estado quando os limites mudam (no máximo a cada 10 min, e 1x por hora no máximo sem mudança);
- durante a gravação o clock da tela cai para 6 MHz, o que dá folga ao bounce buffer.

Cada gravação aparece no monitor serial como `Estado gravado na flash (N ms)`. Se o chuvisco ainda aparecer, veja se coincide com essa linha.
