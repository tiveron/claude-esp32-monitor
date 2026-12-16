# Claude Monitor para ESP32

[English](README.md) · **Português (Brasil)**

Um painel de mesa que mostra, em tempo real, o uso do **Claude Code**: quanto já foi gasto do limite de 5 horas e da semana, quando cada limite reinicia, quais sessões estão rodando, quantos subagentes existem e se alguma sessão está esperando uma aprovação sua.

Roda numa placa **ESP32-4848S040** (ESP32-S3 com tela de 4" 480x480 com toque) e não precisa de nenhum serviço rodando no PC: o próprio Claude Code envia os dados para a placa pela rede local.

> Projeto pessoal e não oficial, sem vínculo com a Anthropic.

<p align="center">
  <img src="docs/img/painel-visao-geral.png" alt="Aba Visão geral" width="300">
  <img src="docs/img/detalhes-execucao.png" alt="Detalhes de uma sessão" width="300">
</p>
<p align="center">
  <img src="docs/img/consumo-semana.png" alt="Aba Consumo, semana" width="300">
  <img src="docs/img/maquinas-execucoes.png" alt="Aba Execuções agrupada por máquina" width="300">
</p>

## Recursos

- **Visão geral**: barras dos limites de 5 horas e da semana com contagem até o reset, totais (execuções, máquinas, pendências) e cartões das sessões ativas.
- **Execuções**: todas as sessões agrupadas por máquina, com projeto, modelo, subagentes e tempo. Toque num cartão para ver os detalhes (janela de contexto, tokens, cache, custo estimado, última ferramenta, repositório/PR e mais).
- **Consumo**: custo estimado de hoje e dos últimos 7 dias e gráficos do pico do limite de 5 horas por dia e por hora.
- **Alertas**: moldura piscando quando o Claude pede permissão ou uma tarefa longa termina; avisos de contexto e de limite em 85% (laranja) e 95% (vermelho).
- **Mascote robô animado** que acompanha o que o Claude está fazendo (ocioso, trabalhando, esperando você, preocupado).
- **Protetor de tela** com o robô dormindo e um relógio, depois o backlight apaga.
- **Várias máquinas** (até 6 vagas) mandando para a mesma placa.
- **GPT (Codex CLI da OpenAI)**: sessões e limites da assinatura do ChatGPT junto do Claude.
- **Tela de configurações**: brilho, tempos do protetor, Wi-Fi, versão do firmware e senha de atualização.
- **Wi-Fi configurado pelo celular** (a placa abre uma rede própria com QR code), sem senha no firmware.
- **Atualização sem cabo (OTA)** pela Arduino IDE ou pelo navegador, com volta automática se a versão nova falhar.

Veja [Recursos](docs/pt-BR/features.md) com capturas e detalhes.

## Como funciona

```
Claude Code ── statusLine ─────────────────┐
            ── hooks (eventos da sessão) ──┼──> collector/relay.mjs ──POST /usage──> ESP32 (porta 80)
                                           │         │
                                           │         └─ estado em ~/.claude-monitor/state.json (+ history.json)
                                           └─ uso da conta: api.anthropic.com/api/oauth/usage (a cada 5 min)
```

O Claude Code roda o `collector/relay.mjs` pela **statusLine** e pelos **hooks**. O relay guarda um pequeno arquivo de estado, monta os dados da tela em JSON e envia para a placa. A placa guarda o último JSON na flash, pega a hora por NTP e faz a contagem regressiva sozinha. Mais em [Arquitetura e protocolo](docs/pt-BR/architecture.md).

## Começo rápido

1. **Compre o hardware**: uma placa ESP32-4848S040 e um cabo USB de dados. Não há nada para soldar. → [Hardware e montagem](docs/pt-BR/hardware.md)
2. **Grave o firmware** pela Arduino IDE (core esp32 3.3.13, lvgl **8.4.0**, PSRAM **OPI**, flash de 16 MB, partição *16M Flash (3MB APP)*). → [Firmware: compilar, gravar e OTA](docs/pt-BR/firmware.md)
3. **Conecte a placa ao Wi-Fi** lendo com o celular o QR code que ela mostra. → [Wi-Fi e configurações](docs/pt-BR/wifi.md)
4. **Ligue o Claude Code** em cada computador onde ele roda (Node.js 18+, sem `npm install`):
   ```bash
   node <pasta-do-repo>/collector/install-claude-settings.mjs
   ```
   → [Ligar o Claude Code (coletor)](docs/pt-BR/collector.md)
5. Abra uma sessão do Claude Code e mande uma mensagem. A placa atualiza em segundos.

## Documentação

| Página | O que cobre |
| --- | --- |
| [Recursos](docs/pt-BR/features.md) | Cada tela e o que ela mostra |
| [Hardware e montagem](docs/pt-BR/hardware.md) | Placa, especificações, o que comprar, primeiro uso, buzzer opcional |
| [Firmware: compilar, gravar e OTA](docs/pt-BR/firmware.md) | Arduino IDE, primeira gravação por cabo, atualização pela rede |
| [Wi-Fi e configurações](docs/pt-BR/wifi.md) | Portal de configuração, trocar de rede, tela de configurações |
| [Ligar o Claude Code (coletor)](docs/pt-BR/collector.md) | Instalador, WSL e Windows, várias máquinas, uso da conta |
| [GPT (Codex CLI da OpenAI)](docs/pt-BR/codex.md) | Sessões do Codex e limites da assinatura do ChatGPT na mesma placa |
| [Diagnóstico da tela](docs/pt-BR/display-diagnostics.md) | Página `/tela`, clock da tela e chuvisco |
| [Solução de problemas](docs/pt-BR/troubleshooting.md) | Problemas comuns e como resolver |
| [Arquitetura e protocolo](docs/pt-BR/architecture.md) | Componentes, fluxo de dados, o JSON de `/usage`, endpoints HTTP |
| [Como contribuir](docs/pt-BR/contributing.md) | Estrutura do repositório, testes, simulador, convenções |
| [Limitações](docs/pt-BR/limitations.md) | O que o monitor não sabe ou não faz |

Modelo de segurança e o que fica exposto na sua rede: [SECURITY.md](SECURITY.md#português).

READMEs dos componentes (mais técnicos): [firmware](firmware/claude_monitor/README.md) · [coletor](collector/README.md).

## Estrutura do repositório

| Pasta | Conteúdo |
| --- | --- |
| `firmware/claude_monitor/` | Sketch do painel (Arduino + LVGL 8.4) |
| `firmware/hardware_test/` | Teste de tela e toque sem LVGL |
| `firmware/tools/` | Geradores de fonte e simulador da interface no PC |
| `collector/` | Scripts Node.js que ligam o Claude Code à placa |
| `docs/` | Esta documentação e imagens |

## Licença

A definir (MIT está em avaliação). Ainda não há arquivo `LICENSE`. As partes de terceiros mantêm as próprias licenças, veja [Créditos](#créditos).

## Créditos

- `lvgl_v8_port.*`, `lv_conf.h`, `esp_panel_*_conf.h` e o teste de hardware vêm dos exemplos da [ESP32_Display_Panel](https://github.com/esp-arduino-libs/ESP32_Display_Panel) (Espressif, Apache 2.0; veja `firmware/hardware_test/LICENSE-Espressif.txt`).
- Fonte [Inter](https://rsms.me/inter/), licença SIL Open Font License.
- Ícones [Lucide](https://lucide.dev), licença ISC.
