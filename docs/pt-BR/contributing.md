# Como contribuir

[← Voltar ao README](../../README.pt-BR.md) · [English](../en/contributing.md)

É um projeto pessoal, mas issues e pull requests são bem-vindos. O código, os comentários e os textos da tela são em português; a documentação é em inglês e português.

## Estrutura do repositório

| Caminho | Conteúdo |
| --- | --- |
| `firmware/claude_monitor/` | Sketch do painel. Detalhes internos no [README](../../firmware/claude_monitor/README.md) |
| `firmware/hardware_test/` | Teste de tela e toque sem LVGL |
| `firmware/tools/gen_font.py` | Gera as fontes Inter com acentos (`font_ui_*.c`) |
| `firmware/tools/gen_icon_font.py` | Gera as fontes de ícones Lucide (`font_icon_*.c`) a partir do `lucide.ttf` do pacote npm `lucide-static` |
| `firmware/tools/sim/` | Simulador da interface no PC e testes da junção de máquinas |
| `collector/` | Coletor em Node.js. Veja o [README](../../collector/README.md) |
| `docs/` | Documentação (`en/`, `pt-BR/`) e imagens (`img/`) |

## Testar sem a placa

### Testes do coletor

```bash
cd collector
node --test test/*.test.mjs
```

### Prévia no navegador

```bash
cd collector
node server.mjs            # serviço antigo na porta 8787
node test/simulate.mjs     # em outro terminal: dados de exemplo
```

Abra `http://localhost:8787/` para a prévia, ou `http://localhost:8787/?demo` para dados de exemplo sem o serviço.

### Simulador da interface (Linux ou WSL)

```bash
sh firmware/tools/sim/build.sh         # compila a ui.cpp com LVGL 8.4 e grava capturas em out/*.ppm
sh firmware/tools/sim/build.sh bench   # mede o custo de cada animação com buffers de 20 e 40 linhas
```

Na primeira vez ele clona a LVGL v8.4.0 em `firmware/tools/sim/lvgl`. Também compila e roda o `merge_test.cpp` (junção de máquinas). Se mudar o `lv_conf.h`, apague `firmware/tools/sim/build/liblvgl.a` para recompilar a LVGL. Precisa de `gcc`, `g++` e `git`.

## Ao mexer no firmware

- Compile na Arduino IDE com as versões exatas de [Firmware](firmware.md). A IDE gera protótipos para o `.ino`, o que pode quebrar código que compila em outros lugares (por exemplo, parâmetros de template com nome de macro do Arduino).
- Aumente o `FW_VERSION` no topo do `claude_monitor.ino` (formato `AAAA.MM.DD.N`).
- Fique de olho na RAM interna: confira a `/tela` ou o monitor serial depois da mudança. Veja [Diagnóstico da tela](display-diagnostics.md#ram-interna-e-wi-fi).
- Toda gravação na flash deve passar pela `flash_write` (ela baixa o clock da tela durante a escrita).
- Mantenha o JSON abaixo de 8 KB e mande campos novos só quando existirem, para placas e coletores antigos continuarem funcionando.
- Se a tela mudar, atualize as capturas em `docs/img/` (o simulador gera capturas).

## Ao mexer no coletor

- Só Node.js 18+, sem dependências.
- O relay nunca pode travar ou quebrar o Claude Code: erros de rede são ignorados e os timeouts são curtos.
- Nunca mande tokens ou o texto da conversa para a placa.
- Rode `node --test test/*.test.mjs`.

## Documentação

Ao mudar um comportamento, atualize `docs/en/` e `docs/pt-BR/` (os arquivos têm o mesmo nome nas duas pastas) e os dois READMEs.

## Licença

A definir (MIT está em avaliação). Ainda não há arquivo `LICENSE`.
