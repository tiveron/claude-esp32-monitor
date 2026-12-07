# Solução de problemas

[← Voltar ao README](../../README.pt-BR.md) · [English](../en/troubleshooting.md)

Para a maioria dos problemas, abra o monitor serial em **115200** baud: o firmware registra Wi-Fi, gravações na flash, OTA e RAM.

## Compilar e gravar

| Sintoma | O que verificar |
| --- | --- |
| Tela apagada | **PSRAM** precisa estar em **OPI PSRAM** |
| Erro de compilação na LVGL | Use a lvgl **8.4.0**, não a 9.x |
| "Sketch too big" | Partition Scheme **16M Flash (3MB APP/9.9MB FATFS)** |
| Nenhuma porta COM aparece | Use um cabo de dados; no Windows, instale o driver do CH340; desconecte e reconecte para ver qual porta aparece |
| Arquivos voltaram ao que eram depois de editar ou atualizar | Feche a Arduino IDE antes de trocar os arquivos do sketch: a IDE salva as abas abertas e pode sobrescrever |

## Wi-Fi

| Sintoma | O que verificar |
| --- | --- |
| Placa mostra "Configurar o Wi-Fi" | Não há rede salva, ou a rede salva não respondeu. Veja [Wi-Fi](wifi.md) |
| Rede de configuração `Claude-Monitor-0000` invisível, ou o Wi-Fi nunca inicia | Falta RAM interna para o driver do Wi-Fi. Procure `FALHA ao iniciar o Wi-Fi` e `RAM interna livre` no monitor serial. Não aumente os buffers da LVGL. Veja [Diagnóstico da tela](display-diagnostics.md#ram-interna-e-wi-fi) |
| Celular não abre a página, nem em `192.168.4.1` | Desligue os dados móveis, aceite "usar esta rede assim mesmo", abra `http://192.168.4.1` no Chrome com `http://`. Brave e modos "só HTTPS" não funcionam (o Brave também precisa da permissão de rede local). Deixe o DNS privado em Automático. Veja [Wi-Fi](wifi.md#se-a-página-não-abrir-no-android) |
| Minha rede não aparece na lista | A placa só enxerga redes de 2,4 GHz |

## Tela

| Sintoma | O que verificar |
| --- | --- |
| Chuvisco / ruído na tela | Teste `http://claude-monitor.local/tela?pclk=12`. Se algum valor resolver, fixe em `LCD_PCLK_HZ`. Se o ruído coincide com `Estado gravado na flash` no serial, é gravação na flash. Veja [Diagnóstico da tela](display-diagnostics.md) |
| Animações lentas | Veja os quadros por segundo na `/tela`. Redesenhar a tela inteira é limitado pela banda da PSRAM nesta placa |
| Tela escura | Pode estar no protetor ou apagada: toque nela. Confira o brilho nas Configurações |

## Dados na placa

| Sintoma | O que verificar |
| --- | --- |
| Placa nunca atualiza | Abra `http://claude-monitor.local/usage` (ou o IP) **na máquina onde o Claude Code roda**. Confira o endereço usado no instalador, `~/.claude-monitor/board.json` e o firewall |
| Instalador diz que não achou `claude-monitor.local` | A placa está na mesma rede? Se o nome nunca funcionar, use `--board http://<ip-da-placa>` (o IP está nas Configurações) |
| Novidades do coletor não aparecem (WSL) | Rode `git pull` **no clone dentro do WSL** para onde as configurações apontam, não numa cópia do Windows. Veja [Coletor](collector.md#claude-code-no-wsl-configuração-do-autor-verificada) |
| Percentuais não aparecem | Precisa de assinatura Pro/Max e de pelo menos uma resposta na sessão. O endpoint não oficial de uso pode ter mudado |
| Aba Consumo mostra "Coletando dados" | O histórico se forma com o tempo, enquanto as sessões rodam. Espere, ou confira `~/.claude-monitor/history.json` |
| Dois PCs aparecem como um só | Estão com o mesmo nome. Use `--name` com nomes diferentes |
| Placa responde 401 | O `MONITOR_TOKEN` é diferente entre o `secrets.h` e o ambiente onde o Claude Code roda |
| Selo do canto amarelo | Sem leitura há 15 min. Normal se o Claude Code estiver fechado |

## OTA

| Sintoma | O que verificar |
| --- | --- |
| Porta de rede não aparece na IDE | Mesma rede? Espere 1 min depois de ligar e reabra o menu Porta. Dá para usar o navegador em `http://<ip-da-placa>/update` |
| "No response from device" ou "Authentication Failed" | Firewall do Windows bloqueando o `espota.exe` (permita em redes privadas) ou senha errada (veja nas Configurações) |
| Navegador recusa o arquivo | Use o `claude_monitor.ino.bin`, não o `.bootloader`, `.partitions` nem `.merged` |
| Configurações mostram "A última atualização não iniciou" | A versão nova falhou e a placa voltou para a anterior. Veja o monitor serial, corrija e grave de novo |
