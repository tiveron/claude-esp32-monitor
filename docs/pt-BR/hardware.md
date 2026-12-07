# Hardware e montagem

[← Voltar ao README](../../README.pt-BR.md) · [English](../en/hardware.md)

## O que você precisa

| Item | Observação |
| --- | --- |
| Placa **ESP32-4848S040** | Vendida como "ESP32-4848S040", "tela inteligente ESP32-S3 4 polegadas 480x480" e nomes parecidos. Escolha a versão com **ESP32-S3 N16R8** (16 MB de flash, 8 MB de PSRAM) e toque capacitivo. |
| Cabo USB | Cabo de **dados**, não só de carga. Confira o conector da sua unidade (não verificado em todas as revisões). |
| Um computador | Windows, macOS ou Linux com a Arduino IDE para a primeira gravação. |
| Wi-Fi 2,4 GHz | O ESP32-S3 não funciona em 5 GHz. |
| Opcional: buzzer passivo | A placa não tem buzzer. Veja [Buzzer opcional](#buzzer-opcional). |
| Opcional: suporte ou caixa | Qualquer coisa que segure um painel quadrado de 4". Não faz parte deste projeto. |

## Especificações da placa

| Item | Detalhe |
| --- | --- |
| Módulo | ESP32-S3-N16R8: 16 MB de flash, 8 MB de PSRAM (OPI) |
| Tela | 4" 480x480 IPS, controlador ST7701, interface RGB de 16 bits |
| Toque | GT911 capacitivo, I2C (SDA 19 / SCL 45) |
| Backlight | GPIO 38 (PWM, canal LEDC 0) |
| USB | Conversor USB-serial CH340 (aparece como porta COM) |
| Botão usado | **BOOT** (GPIO 0): segure 5 s com a placa ligada para apagar o Wi-Fi salvo |
| Perfil da biblioteca | `BOARD_JINGCAI_ESP32_4848S040C_I_Y_3` da ESP32_Display_Panel |

O perfil é da mesma família de placas na biblioteca da Espressif. A unidade usada no desenvolvimento não tinha etiqueta atrás, então a revisão exata não é conhecida. Se a sua for de outra revisão, rode antes o teste de hardware (abaixo).

## Montagem

Não há nada para soldar ou ligar: tela, toque e ESP32-S3 estão na mesma placa.

1. Tire a placa da embalagem e, se quiser, a película protetora da tela.
2. Ligue a placa no computador com o cabo USB. A alimentação é pelo USB.
3. No Windows, se nenhuma porta COM nova aparecer, instale o driver do CH340 do fabricante do chip (WCH). Desconecte e reconecte a placa e veja qual porta aparece.
4. Coloque a placa num suporte ou caixa. Deixe o cabo USB ligado: a placa precisa de energia o tempo todo. Depois da primeira gravação, qualquer carregador USB de 5 V serve, porque as atualizações seguintes vão pelo Wi-Fi. (O consumo não foi medido.)

## Conferir a placa (teste de hardware)

`firmware/hardware_test/` é um sketch pequeno dos exemplos da ESP32_Display_Panel, sem LVGL. É o jeito mais rápido de confirmar que o perfil combina com a sua placa.

1. Prepare a Arduino IDE como em [Firmware](firmware.md#1-instalar-a-arduino-ide-e-o-core-esp32) (mesmo core, bibliotecas e opções da placa).
2. Abra `firmware/hardware_test/hardware_test.ino` e grave.
3. A tela deve mostrar barras de cor, e o monitor serial (115200 baud) mostra as coordenadas quando você toca na tela.

Se a tela ficar apagada, confira se **PSRAM** está em **OPI PSRAM**. Se as cores ou o toque estiverem errados, sua placa pode precisar de outro perfil em `esp_panel_board_supported_conf.h` (não testado pelo autor).

## Buzzer opcional

A placa não vem com buzzer. Se você ligar um buzzer **passivo** num GPIO livre, a placa bipa quando o Claude pede permissão ou uma tarefa longa termina:

1. Ligue o buzzer entre o GPIO e o GND.
2. No `firmware/claude_monitor/secrets.h` (cópia do `secrets.example.h`), defina `#define BUZZER_PIN <gpio>`.

O valor de exemplo `40` no `secrets.example.h` **não foi verificado** como livre em todas as revisões; confira a pinagem da sua placa antes. Essa opção não foi testada na placa pelo autor.

## Próximo passo

[Gravar o firmware →](firmware.md)
