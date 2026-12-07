# Diagnóstico da tela

[← Voltar ao README](../../README.pt-BR.md) · [English](../en/display-diagnostics.md)

## Por que a tela pode ter chuvisco

A ESP32-4848S040 usa um painel RGB sem memória própria: o ESP32-S3 manda cada quadro da **PSRAM** para o painel o tempo todo, passando por um pequeno "bounce buffer" na RAM interna. Duas coisas podem faltar fôlego para esse fluxo e aparecer como ruído ou chuvisco:

1. **Banda da PSRAM.** A atualização do painel, o desenho da LVGL e o Wi-Fi disputam o mesmo barramento da PSRAM. Um clock de pixel (PCLK) mais alto dá mais banda ao painel e menos ao resto.
2. **Gravações na flash.** Gravar na flash desliga o acesso à PSRAM por alguns milissegundos. Veja o [FAQ de LCD da Espressif](https://docs.espressif.com/projects/esp-faq/en/latest/software-framework/peripherals/lcd.html).

## O que o firmware faz

- **PCLK em 12 MHz** (`LCD_PCLK_HZ` no `claude_monitor.ino`), com bounce buffer de 20 linhas. Com 16 MHz o chuvisco ainda aparecia; com 12 MHz sumiu no teste com `/tela?pclk=12` (7 de dezembro de 2026). Isso dá cerca de **45 quadros por segundo** no painel.
- A LVGL desenha a cada 22 ms, no ritmo do painel. Desenhar mais rápido só gastaria banda da PSRAM.
- A placa só grava o estado na flash quando os limites mudam (no máximo a cada 10 min, e no máximo 1x por hora sem mudança).
- Durante toda gravação na flash (estado, ajustes, Wi-Fi, OTA), o PCLK cai para **6 MHz** (`LCD_PCLK_SAVE_HZ`) para dar folga ao bounce buffer. Cada gravação aparece no monitor serial como `Estado gravado na flash (N ms)`.
- A troca de aba usa "fotos": a aba que sai é copiada da tela, a que entra é desenhada uma vez numa imagem, e só as duas imagens se movem (`TAB_SNAPSHOT` na `ui.cpp`).

Animação de tela inteira a 60 quadros/s não é realista nesta placa: redesenhar o painel inteiro de 480x480 a partir da PSRAM levou de 80 a 90 ms por quadro nas medições. Animações pequenas (mascote, pontos pulsando) rodam perto do ritmo do painel.

## A página `/tela`

Abra **`http://claude-monitor.local/tela`** (ou `http://<ip-da-placa>/tela`). É texto simples, com:

- versão do firmware, clock da tela atual e padrão, quadros por segundo aproximados do painel;
- linhas do bounce buffer, tamanho do buffer da LVGL e período de desenho da LVGL;
- RAM interna livre (agora, mínimo desde que ligou, maior bloco) e PSRAM livre;
- sinal do Wi-Fi e tempo ligada;
- quadros por segundo e milissegundos por quadro nos últimos 30 s.

Depois de cada animação o monitor serial também mostra `Tela: N quadros/s, M ms por quadro`.

### Testar outro clock sem gravar o firmware

`http://claude-monitor.local/tela?pclk=14` troca o clock da tela na hora (8 a 26 MHz) até a próxima reinicialização.

- Se o chuvisco some com 12 ou 14 MHz, a causa é a banda da PSRAM: fixe esse valor em `LCD_PCLK_HZ` e grave.
- Se continua igual, a causa é outra: gravação na flash (aparece no monitor serial) ou o sinal do painel.
- Abaixo de ~12 MHz o painel atualiza menos de 45 vezes por segundo e pode piscar.

## RAM interna e Wi-Fi

A RAM interna é apertada: o driver do Wi-Fi, o bounce buffer e o buffer de desenho da LVGL precisam dela. O que se aprendeu no desenvolvimento:

- Com dois buffers da LVGL de 40 linhas, o Wi-Fi não iniciava: a placa abria a configuração como `Claude-Monitor-0000` e a rede não aparecia. O firmware agora usa **um buffer de 40 linhas** e inicia o Wi-Fi **antes** da tela.
- Os objetos da LVGL ficam na RAM interna só enquanto sobram pelo menos 80 KB livres; depois vão para a PSRAM (`lv_mem_split.c`, `LVM_KEEP_INTERNAL`).
- O monitor serial mostra a RAM interna livre em cada etapa do boot (`RAM interna livre ...`) e `FALHA ao iniciar o Wi-Fi` se não houver memória.

Se você mudar o tamanho dos buffers em `lvgl_v8_port.h` ou `lv_conf.h`, confira a RAM interna livre na `/tela` e no monitor serial.
