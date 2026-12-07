# Claude Monitor para ESP32

Um painel de mesa que mostra, em tempo real, o uso do **Claude Code**: quanto já foi gasto do limite de 5 horas e da semana, quando cada limite reinicia, quais sessões estão rodando, quantos subagentes existem e se alguma sessão está esperando uma aprovação sua.

Roda numa placa **ESP32-4848S040** (ESP32-S3, tela 480x480 com toque) e não precisa de nenhum serviço rodando no PC: o próprio Claude Code envia os dados para a placa pela rede local.

> Projeto pessoal e não oficial, sem vínculo com a Anthropic.

<p align="center">
  <img src="docs/img/painel-visao-geral.png" alt="Tela Visão geral do painel" width="360">
  &nbsp;
  <img src="docs/img/preview-navegador.png" alt="Prévia da tela no navegador" width="360">
</p>

*À esquerda, a aba Visão geral renderizada com a interface do firmware. À direita, a prévia no navegador (`collector/public/preview.html`).*

<p align="center">
  <img src="docs/img/detalhes-execucao.png" alt="Tela de detalhes de uma sessão" width="360">
</p>

*Detalhes de uma sessão, abertos ao tocar no cartão dela.*

<p align="center">
  <img src="docs/img/consumo-semana.png" alt="Aba Consumo, semana" width="300">
  <img src="docs/img/consumo-hoje.png" alt="Aba Consumo, hoje" width="300">
</p>

*Aba Consumo: pico diário do limite de 5 horas na semana e, em Hoje, hora a hora.*

<p align="center">
  <img src="docs/img/maquinas-visao-geral.png" alt="Visão geral com sessões de duas máquinas" width="300">
  <img src="docs/img/maquinas-execucoes.png" alt="Aba Execuções agrupada por máquina" width="300">
</p>

*Várias máquinas: cada cartão ganha a etiqueta do computador de onde vem, e a aba Execuções agrupa as sessões por máquina.*

## O que aparece na tela

- **Visão geral**: barras de 5 horas e da semana com o percentual e a contagem até o reset; totais de execuções, máquinas ativas e pendências; cartões das sessões ativas; aviso em destaque quando uma sessão pede permissão.
- **Várias máquinas**: cada computador com o Claude Code manda o próprio estado com um nome (o nome do computador ou um apelido, ver [Usando em outra máquina](#usando-em-outra-máquina-da-mesma-rede)). Com duas ou mais, cada cartão da visão geral ganha uma etiqueta colorida com o nome da máquina. Execuções e Pendente somam todas; os limites e a aba Consumo são da conta (o custo soma as máquinas).
- **Execuções**: sessões agrupadas por máquina, cada grupo com um cabeçalho colorido (nome e número de sessões) e os cartões com projeto, modelo, número de agentes e tempo. A lista rola com o dedo. Uma máquina que para de mandar dados por 5 min aparece como **offline** (as sessões dela saem da tela) e some depois de 30 min. Uma sessão que já respondeu mas ainda tem shells ou subagentes rodando aparece como **Em 2º plano**, não como ociosa.
- **Toque numa sessão** (em Visão geral ou Execuções) para abrir a tela de detalhes dela: janela de contexto (percentual, tokens em uso e tamanho da janela), aprovação pendente, modelo com esforço e raciocínio, subagentes ativos por tipo, última ferramenta usada, tokens da última resposta, cache, custo estimado, tempo de sessão e de API, linhas alteradas, número de pedidos e ferramentas, modo de permissão, repositório e PR, worktree e versão do Claude Code. A tela rola com o dedo e o botão **‹** volta. Os itens sem dado não aparecem.
- **Consumo**: custo estimado de hoje e dos últimos 7 dias e um gráfico de barras. Em **Semana**, o pico diário do limite de 5 horas nos últimos 7 dias, com a linha tracejada do aviso (85%), barras acima dela em vermelho e hoje em destaque. Em **Hoje**, o limite de 5 horas hora a hora. Embaixo, o limite semanal atual. O histórico fica no PC (`~/.claude-monitor/history.json`, 8 dias); enquanto não houver dados, a aba mostra "Coletando dados". O custo vem do Claude Code pelo preço da API: com assinatura é só uma estimativa.
- **Configurações** (engrenagem no canto): brilho, tempo para o protetor de tela, tempo para apagar, apagar a tela na hora, rede Wi-Fi atual com sinal e IP, trocar de rede, versão do firmware e a senha para atualizar sem cabo. Os ajustes ficam salvos na placa.
- **Atualização sem cabo (OTA)**: grave versões novas pela Arduino IDE (porta de rede) ou pelo navegador em `http://claude-monitor.local/update`. A tela mostra o progresso, e se a versão nova não iniciar a placa volta sozinha para a anterior.
- O selo no canto mostra a hora da última leitura e fica amarelo depois de 15 min sem novidades. O último estado fica salvo na flash e volta depois de religar a placa.

## Como funciona

```
Claude Code ── statusLine ─────────────────┐
            ── hooks (eventos da sessão) ──┼──> collector/relay.mjs ──POST /usage──> ESP32 (porta 80)
                                           │         │
                                           │         └─ estado em ~/.claude-monitor/state.json (+ history.json)
                                           └─ uso da conta: api.anthropic.com/api/oauth/usage (a cada 5 min)
```

1. O Claude Code chama `collector/relay.mjs` pela **statusLine** e pelos **hooks** (`SessionStart`, `UserPromptSubmit`, `PermissionRequest`, `SubagentStart`, `Stop` etc.).
2. O `relay.mjs` junta tudo em `~/.claude-monitor/state.json`, monta a tela pronta em JSON e envia para a placa com `POST http://<ip-da-placa>/usage`.
3. A placa guarda o último JSON na flash (NVS), pega a hora por NTP e faz a contagem regressiva sozinha.

Os hooks são assíncronos e a statusLine tem timeout curto: se a placa estiver desligada, o Claude Code continua normalmente.

### Sobre o uso da conta

Além dos `rate_limits` que a statusLine recebe, o coletor consulta `https://api.anthropic.com/api/oauth/usage`, o mesmo endpoint que o comando `/usage` do Claude Code usa. Assim o percentual inclui o uso no app e no claude.ai. **Esse endpoint não é documentado e pode mudar ou deixar de funcionar a qualquer momento.** O token é lido do login local do Claude Code (`~/.claude/.credentials.json`) a cada consulta, usado só nessa chamada e nunca gravado nem enviado para a placa.

## Hardware

| Item | Detalhe |
| --- | --- |
| Placa | ESP32-4848S040 (ESP32-S3-N16R8: 16 MB flash, 8 MB PSRAM OPI) |
| Tela | 4" 480x480, controlador ST7701, interface RGB |
| Toque | GT911 (I2C SDA 19 / SCL 45) |
| Backlight | GPIO 38 |
| Perfil usado | `BOARD_JINGCAI_ESP32_4848S040C_I_Y_3` da ESP32_Display_Panel |
| USB | Conversor USB-serial CH340 |

O perfil é o da mesma família de placas na biblioteca da Espressif. Se a sua unidade for de outra revisão, rode primeiro o teste em `firmware/hardware_test`.

## Estrutura do repositório

| Pasta | Conteúdo |
| --- | --- |
| `firmware/claude_monitor/` | Sketch do painel (Arduino + LVGL 8.4). [README](firmware/claude_monitor/README.md) |
| `firmware/hardware_test/` | Teste de tela e toque sem LVGL (barras de cor e coordenadas no serial) |
| `firmware/tools/gen_font.py` | Gera as fontes Inter com acentos usadas na interface |
| `collector/` | Scripts Node.js que ligam o Claude Code à placa. [README](collector/README.md) |
| `docs/` | Plano do projeto e imagens |

## 1. Gravar o firmware

### Arduino IDE

1. Instale o core **esp32 by Espressif Systems** (testado com 3.3.13).
2. Em *Ferramentas > Gerenciar Bibliotecas*, instale exatamente estas versões:

   | Biblioteca | Versão |
   | --- | --- |
   | ESP32_Display_Panel | 2.0.0 |
   | ESP32_IO_Expander | 2.0.0 (dependência) |
   | esp-lib-utils | 0.2.3 (dependência) |
   | lvgl | **8.4.0** (não use a 9.x) |
   | ArduinoJson | 7.4.3 |

3. Abra `firmware/claude_monitor/claude_monitor.ino`.
4. Wi-Fi: não precisa mais pôr no firmware. Na primeira vez, a placa abre uma rede própria e você escolhe o Wi-Fi pelo celular (veja "Conectar ao Wi-Fi" abaixo). O `secrets.h` virou opcional: se existir, o Wi-Fi dele só é usado enquanto nenhuma rede tiver sido salva pela tela.
5. Configure a placa em *Ferramentas*:

   | Opção | Valor |
   | --- | --- |
   | Placa | ESP32S3 Dev Module |
   | Flash Size | 16MB (128Mb) |
   | Flash Mode | QIO 80MHz |
   | PSRAM | **OPI PSRAM** (sem isso não há frame buffer e a tela fica apagada) |
   | Partition Scheme | **16M Flash (3MB APP/9.9MB FATFS)** (o firmware tem cerca de 1,6 MB) |
   | USB CDC On Boot | Disabled |

6. Escolha a porta COM da placa e clique em *Upload*. Para achar a porta certa, desconecte e reconecte a placa e veja qual aparece de novo.
7. Ao ligar, a placa mostra o próprio IP no canto superior direito e responde como `claude-monitor.local` (mDNS).

Para conferir, abra `http://claude-monitor.local/usage` (ou `http://<ip-da-placa>/usage`) no navegador: mostra o último JSON recebido.

### Conectar ao Wi-Fi (sem gravar nada)

![Configurar o Wi-Fi pelo celular](docs/img/wifi-config.png)

1. Ligue a placa. Sem rede salva, ela mostra **Configurar o Wi-Fi** com um QR code, o nome da rede dela (`Claude-Monitor-XXXX`) e uma senha que muda a cada vez.
2. No celular, leia o QR code com a câmera (ou entre na rede e digite a senha). A página de configuração abre sozinha; se não abrir, acesse `http://192.168.4.1`.
   Se a página não abrir nem em `192.168.4.1`, desligue os dados móveis do celular: sem internet na rede da placa, o Android manda o tráfego pelos dados móveis. Use o Chrome e digite `http://` no começo: navegadores que forçam HTTPS (Brave, modo "só HTTPS") não abrem a página da placa.
3. Escolha a sua rede (só 2,4 GHz), digite a senha e toque em **Conectar** (página abaixo). A placa testa a rede, mostra "Conectado!" com o IP e fecha a rede própria depois de 10 s. A rede só é salva se funcionar.

![Página de configuração no celular](docs/img/wifi-pagina.png)

A placa também abre essa tela sozinha se a rede salva não responder (45 s depois de ligar, ou 5 min depois de cair; enquanto ninguém estiver conectado nela, continua tentando a rede salva a cada minuto e fecha sozinha quando ela volta). Para trocar de rede: engrenagem > **Trocar rede Wi-Fi** (a rede antiga continua salva até a nova funcionar, e dá para cancelar). Para apagar o Wi-Fi salvo sem usar a tela: segure o botão **BOOT** por 5 s com a placa ligada.

### Configurações

![Configurações](docs/img/configuracoes.png)

Toque na engrenagem do canto superior direito. Brilho, protetor de tela (1, 5, 15 ou 30 min, ou nunca) e apagar a tela (10 min, 30 min, 1 hora ou nunca) ficam salvos na placa. A gravação acontece 3 s depois do último ajuste, uma vez só, com o mesmo cuidado contra o chuvisco das outras gravações. **Apagar a tela agora** apaga o backlight na hora: toque acorda; sessões trabalhando não acordam, só alertas (aprovação pendente, tarefa longa terminando, aviso de limite).

### Atualizar o firmware sem cabo (OTA)

Depois de gravar por cabo uma vez uma versão com OTA, as próximas vão pela rede. A partição que já usamos (16M Flash, 3MB APP) tem dois espaços de 3 MB: a versão nova é gravada no espaço livre enquanto a atual continua rodando, e só passa a valer depois de reiniciar. O firmware tem cerca de 1,6 MB.

**Senha.** Na primeira vez que liga, a placa cria uma senha de atualização e a guarda. Veja em engrenagem > **Sobre e atualização** > Senha (toque em "toque para ver"). Para usar uma senha sua, defina `OTA_PASSWORD` no `secrets.h`. Sem a senha certa a placa não aceita atualização.

![Atualização na tela](docs/img/ota-tela.png)

**Pela Arduino IDE (mais simples)**

1. Com a placa ligada no Wi-Fi, abra **Ferramentas > Porta**. Em "Portas de rede" aparece `claude-monitor at 192.168.x.x`. Se não aparecer, espere um minuto ou reabra a IDE.
2. Escolha essa porta e clique em **Carregar** como sempre. A IDE pede a senha uma vez.
3. A tela da placa mostra "Atualizando o firmware" com a porcentagem, depois "Atualizado!" e reinicia sozinha. Leva menos de um minuto.
4. Na primeira vez, o Windows pode perguntar se o `espota.exe` pode usar a rede: permita em redes privadas (a placa se conecta de volta no PC para buscar o arquivo).

**Pelo navegador**

1. Na IDE: **Sketch > Exportar binário compilado**. Os arquivos ficam em `build/esp32.esp32.esp32s3/` dentro da pasta do sketch. Use o **`claude_monitor.ino.bin`** (não o `.bootloader.bin`, o `.partitions.bin` nem o `.merged.bin`; a placa recusa esses).
2. Abra `http://claude-monitor.local/update` (ou `http://<ip-da-placa>/update`), escolha o arquivo, digite a senha e clique em **Atualizar**.
3. A página e a tela mostram o progresso. Depois de reiniciar, a página mostra a versão e a data de compilação que voltaram, para conferir que a nova entrou.

![Página de atualização](docs/img/ota-pagina.png)

**Se algo der errado.** Se a transferência cair no meio, nada muda: a versão atual continua. Se a versão nova travar, reiniciar sozinha ou não conectar ao Wi-Fi em 3 minutos, a placa volta para a anterior e as Configurações avisam "A última atualização não iniciou". A versão nova só é confirmada depois de conectar e ficar 30 s de pé. O cabo continua funcionando como antes, para o caso de tudo falhar.

**Para saber se a versão mudou.** Configurações mostra a versão (`FW_VERSION` no topo do `.ino`) e a data e hora em que foi compilada, que muda a cada gravação.

**Ideia futura (não feita).** A placa poderia procurar sozinha versões novas nas releases do GitHub e se atualizar. Como o repositório é privado, isso exigiria guardar um token do GitHub na placa ou publicar os binários num lugar público; por isso ficou de fora.

## 2. Ligar o Claude Code à placa

Precisa só de **Node.js 18 ou mais novo**, sem `npm install`. Rode o instalador **na máquina (ou no WSL) onde o Claude Code roda**:

```bash
node <pasta-do-repo>/collector/install-claude-settings.mjs
```

Sem opções, ele usa `http://claude-monitor.local`: não precisa saber o IP da placa. No WSL, onde o Linux normalmente não resolve nomes `.local`, o `relay.mjs` pergunta ao Windows (`powershell.exe`) e guarda o IP em `~/.claude-monitor/board.json`; se a placa mudar de IP, ele procura o nome de novo sozinho. Se o nome não funcionar na sua rede, use o IP que aparece na engrenagem da placa: `--board http://<ip-da-placa>`.

O instalador:

- adiciona a statusLine e os hooks em `~/.claude/settings.json` sem apagar o que já existe;
- faz um backup do arquivo antes (`settings.json.bak-<data>`);
- pode ser rodado de novo sem duplicar nada.

Para desfazer: `node <pasta-do-repo>/collector/install-claude-settings.mjs --remove`.

Depois, abra uma sessão do Claude Code e mande uma mensagem. Os limites de 5 horas e da semana só chegam depois da primeira resposta e só em assinaturas Pro/Max.

### Usando em outra máquina da mesma rede

Não há nada preso a um PC específico. Em qualquer máquina da mesma rede local que tenha o Claude Code:

1. Clone este repositório (ou copie a pasta `collector/`).
2. Rode o mesmo instalador (sem opções, ou com `--board http://<ip-da-placa>`).

Cada máquina envia o próprio estado com o nome dela, e a placa junta tudo (até 4 máquinas ao mesmo tempo). O nome padrão é o do computador (`hostname`; no WSL é o nome do Windows). Para um apelido:

```bash
node <pasta-do-repo>/collector/install-claude-settings.mjs --name "PC casa"
```

O apelido fica em `~/.claude-monitor/config.json` e vale a partir do próximo envio (não precisa reiniciar o Claude Code). `--name ""` volta ao nome do computador; a variável `CLAUDE_MONITOR_NAME` tem prioridade sobre os dois. Use nomes diferentes em cada máquina: dois computadores com o mesmo nome viram uma máquina só na placa.

Se a placa estiver em outra sub-rede, ela precisa ser alcançável pela porta 80 a partir dessa máquina.

### Token opcional

Para a placa só aceitar dados com um segredo compartilhado, defina `MONITOR_TOKEN` no `secrets.h` e a variável de ambiente `MONITOR_TOKEN` com o mesmo valor onde o Claude Code roda. O `relay.mjs` envia o cabeçalho `X-Monitor-Token`.

## Testar sem a placa

```bash
cd collector
node --test test/state.test.mjs   # testes da lógica
node server.mjs                   # serviço local na porta 8787
node test/simulate.mjs            # em outro terminal: dados de exemplo
```

Abra `http://localhost:8787/` para ver a prévia da tela no navegador, ou `http://localhost:8787/?demo` para dados de exemplo sem o serviço.

O `server.mjs` é o modo antigo (a placa buscava `GET /usage` num serviço do PC). Continua funcionando para testes, mas o firmware atual usa o modo sem serviço descrito acima.

## Problemas comuns

| Sintoma | O que verificar |
| --- | --- |
| Tela apagada | PSRAM precisa estar em **OPI PSRAM** |
| Erro de compilação com LVGL | Use a lvgl **8.4.0**, não a 9.x |
| "Sketch too big" | Partition Scheme 16M Flash (3MB APP) |
| Placa mostra "Configurar o Wi-Fi" | Não há rede salva ou a rede salva não respondeu. Siga "Conectar ao Wi-Fi" |
| Celular não abre a página sozinho, nem em `192.168.4.1` | O Android vê que a rede da placa "não tem internet" e manda o tráfego pelos dados móveis. **Desligue os dados móveis**, toque em "Manter conexão"/"Usar esta rede assim mesmo" se ele perguntar, e acesse `http://192.168.4.1` com o celular ainda na rede `Claude-Monitor-XXXX`. Use o Chrome com `http://` explícito: o Brave e o modo "só HTTPS" trocam para HTTPS e não abrem. Com "DNS privado" fixo (Configurações > Rede), troque para Automático durante a configuração. O monitor serial mostra `Rede própria: N aparelho(s) conectado(s)`, `aparelho recebeu o IP ...` e cada página pedida, para saber até onde o celular chegou |
| "Não achei claude-monitor.local" no instalador | A placa está na mesma rede? Se o nome nunca funcionar, use `--board http://<ip-da-placa>` (o IP está na engrenagem) |
| Tela com chuvisco ou tremida | O sketch já reduz o PCLK para 12 MHz e usa bounce buffer de 20 linhas. Teste outro clock sem gravar nada em `http://claude-monitor.local/tela?pclk=12` e, se melhorar, fixe em `LCD_PCLK_HZ` (`claude_monitor.ino`) |
| Placa não atualiza | Abra `http://claude-monitor.local/usage` (ou o IP) na máquina do Claude Code; confira o endereço usado no instalador, `~/.claude-monitor/board.json` e o firewall |
| Porta de rede não aparece na IDE | A placa e o PC estão na mesma rede? Espere 1 min depois de ligar e reabra o menu Porta. Dá para usar o navegador em `http://<ip-da-placa>/update` |
| IDE: "No response from device" ou "Authentication Failed" | Firewall do Windows bloqueando o `espota.exe` (permita em redes privadas) ou senha errada (veja em Configurações) |
| Percentual não aparece | Precisa de assinatura Pro/Max e de pelo menos uma resposta na sessão; o endpoint de uso pode ter mudado |

## Créditos

- `lvgl_v8_port.*`, `lv_conf.h`, `esp_panel_*_conf.h` e o teste de hardware vêm dos exemplos da [ESP32_Display_Panel](https://github.com/esp-arduino-libs/ESP32_Display_Panel) (Espressif, Apache 2.0; veja `firmware/hardware_test/LICENSE-Espressif.txt`).
- Fonte [Inter](https://rsms.me/inter/), licença SIL Open Font License.
