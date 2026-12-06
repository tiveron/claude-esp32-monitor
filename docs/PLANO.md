# Plano do Claude Monitor

Placa: ESP32-4848S040 (ESP32-S3 N16R8, 480x480 ST7701 RGB, touch GT911). Revisão exata ainda não confirmada; o teste em `firmware/hardware_test` valida o perfil `BOARD_JINGCAI_ESP32_4848S040C_I_Y_3`.

## Arquitetura

```
Claude Code (PC) --statusLine--> statusline.mjs --POST--> server.mjs :8787 <--GET /usage a cada 30 s-- ESP32
                 --hooks http------------------------POST-->
```

## O que do mockup é viável

| Item do mockup | Fonte | Viável? |
| --- | --- | --- |
| Barras 5 horas e Semana com % | statusLine `rate_limits.five_hour/seven_day.used_percentage` | Sim |
| Contagem até o reset | `resets_at` (epoch s) | Sim, calculada na placa |
| Execuções (cards com nome, projeto, tempo) | Sessões do Claude Code: `session_name`, pasta/repo, hooks `UserPromptSubmit`/`Stop` | Sim, só sessões do Claude Code deste PC (ou de PCs configurados) |
| Agentes | Hooks `SubagentStart`/`SubagentStop` | Sim, subagentes do Claude Code |
| Pendente / banner de aprovação | Hooks `PermissionRequest` e `Notification` (`permission_prompt`) | Sim |
| Modelo, contexto, tokens, custo (Detalhes) | statusLine | Sim |
| Uso no claude.ai, app ou outras ferramentas | Nenhuma fonte local | Não. Só entra no percentual na próxima leitura do Claude Code |
| Histórico do dia | Serviço guardando leituras | Fase 2 |

Aviso que fica na tela: o horário da última leitura e o selo "desatualizada" após 15 min.

## Fases

1. **Coletor no PC (pronto para testar)**: `collector/`. Teste sem hardware com a prévia no navegador.
2. **Validar a placa**: rodar `firmware/hardware_test` (barras B, G, R e toque no monitor serial).
3. **Firmware do painel**: Arduino + LVGL 8.4 sobre ESP32_Display_Panel. Wi-Fi em `secrets.h`, `GET /usage` a cada 30 s com ArduinoJson, contagem local, abas Visão geral, Execuções e Detalhes, brilho reduzido quando ocioso.
4. **Fase 2**: histórico (gráfico do dia), serviço no Proxmox, token no POST, toque no banner para ver a aprovação.
