# Wi-Fi e configurações

[← Voltar ao README](../../README.pt-BR.md) · [English](../en/wifi.md)

A senha do Wi-Fi nunca vai no firmware. A placa abre uma rede própria e você escolhe o seu Wi-Fi pelo celular.

## Primeira conexão

![Tela Configurar o Wi-Fi](../img/wifi-config.png)

1. Ligue a placa. Sem rede salva, ela mostra **Configurar o Wi-Fi** com um QR code, o nome da rede dela (`Claude-Monitor-XXXX`, o fim do endereço MAC) e uma senha que muda a cada vez.
2. No celular, leia o QR code com a câmera (ou entre na rede e digite a senha). A página de configuração deve abrir sozinha. Se não abrir, acesse **`http://192.168.4.1`** no navegador.
3. Escolha a sua rede (só 2,4 GHz), digite a senha e toque em **Conectar**. A placa testa a rede por até 20 s, mostra "Conectado!" com o IP e fecha a rede própria 10 s depois.

A rede **só é salva se a conexão funcionar**. Senha errada ou rede fora de alcance aparecem na tela e na página.

![Página de configuração no celular](../img/wifi-pagina.png)

### Se a página não abrir no Android

A placa faz um portal cativo: um servidor DNS que responde qualquer nome com o IP da placa, a opção 114 do DHCP (endereço do portal, Android 11+ e iOS 14+) e desvios para os testes de internet conhecidos (`/generate_204`, `/hotspot-detect.html`, `/connecttest.txt` e outros). Mesmo assim, **o Android pode não abrir a página sozinho**. É uma limitação conhecida no celular do autor. Nesse caso:

1. **Desligue os dados móveis.** Sem internet na rede da placa, o Android manda o tráfego pelos dados móveis.
2. Se o Android perguntar, escolha "Manter conexão" / "Usar esta rede assim mesmo".
3. Acesse **`http://192.168.4.1`** com o celular ainda na rede `Claude-Monitor-XXXX`.
4. Use o Chrome e digite `http://` no começo. Navegadores que forçam HTTPS (Brave, modo "só HTTPS") não abrem a página. No Brave, o autor também precisou dar a permissão de "descoberta de rede" (rede local).
5. Se você usa "DNS privado" fixo (Configurações > Rede), troque para Automático durante a configuração.

O monitor serial mostra `Rede própria: N aparelho(s) conectado(s)`, `aparelho recebeu o IP ...` e cada página pedida, para saber até onde o celular chegou.

## Quando a placa abre a rede de configuração sozinha

- Não há rede salva.
- A rede salva não responde **45 s** depois de ligar, ou caiu há **5 min**.
- Enquanto ninguém estiver conectado nela, a placa tenta a rede salva a cada minuto e fecha a rede própria quando ela volta.

## Trocar de rede

- Na placa: engrenagem > **Trocar rede Wi-Fi**. A rede antiga continua salva até a nova funcionar, e dá para cancelar.
- Sem usar a tela: segure o botão **BOOT** por **5 s** com a placa ligada. Isso apaga o Wi-Fi salvo e abre a rede de configuração.

## Tela de configurações

![Configurações](../img/configuracoes.png)

Toque na engrenagem do canto superior direito:

| Item | Opções |
| --- | --- |
| Brilho | 10 a 100%; muda na hora enquanto você arrasta |
| Protetor de tela | 1, 5, 15 ou 30 min, ou nunca |
| Apagar a tela | 10 min, 30 min, 1 hora ou nunca |
| Apagar a tela agora | Apaga o backlight na hora. Toque acorda; sessões trabalhando não acordam, só alertas (aprovação pendente, tarefa longa terminando, aviso de limite) |
| Wi-Fi | Rede atual, sinal, IP, `claude-monitor.local` e o botão Trocar rede Wi-Fi |
| Sobre e atualização | Versão do firmware, data da compilação, tempo ligada, senha da OTA |

Os ajustes são gravados na flash da placa **3 s depois do último ajuste**, uma vez só, e só se algo mudou. Toda gravação na flash passa pela mesma rotina que baixa o clock da tela durante a escrita, para evitar chuvisco (veja [Diagnóstico da tela](display-diagnostics.md)).

Os padrões de fábrica do protetor ficam no começo de `firmware/claude_monitor/ui.cpp` (`SAVER_AFTER_S`, `SAVER_OFF_AFTER_S`, `BRIGHT_AWAKE`, `BRIGHT_SAVER`).

## Próximo passo

[Ligar o Claude Code →](collector.md)
