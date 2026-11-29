# ExplorerQt

**ExplorerQt** é um gerenciador de arquivos nativo para Linux com a interface do Explorador de Arquivos do Windows 11, construído em Qt Widgets (Qt 6).
*English: a native Linux file manager with the Windows 11 File Explorer interface, built with Qt Widgets. Not affiliated with Microsoft.*

> **Aviso: projeto independente.** O ExplorerQt não tem afiliação, patrocínio nem aprovação da Microsoft. «Windows» e «Explorer» são marcas da Microsoft Corporation, citadas só para dizer qual aparência o programa imita. Nenhum ativo da Microsoft é distribuído (veja «Ícones»).

Versão atual: **0.1.0**. Página do projeto: https://github.com/Grekto-dev/ExplorerQt

## O que é

Abas, barra de endereço com migalhas, barra lateral, comandos e menus de contexto como no Explorador do Windows 11, tema claro e escuro que acompanha o sistema ao vivo, janelas de cópia/exclusão, Propriedades, página Início e Este Computador, tudo sobre os modelos do libfm-qt (GLib/GIO). O filtro da barra procura na pasta aberta (não é busca recursiva).

O programa **não** se registra como gerenciador padrão de pastas, não substitui o gerenciador de arquivos nem o ambiente de área de trabalho da sessão e não instala serviços nem autostart. Veja [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md); `python3 scripts/check-isolation.py save .state/desktop-baseline.json` antes da primeira execução e `... verify ...` depois confere isso (não sobrescreva uma baseline existente).

## Instalar

**Pacote `.deb`** (Ubuntu 24.04 / Linux Mint 22, amd64): `sudo apt install ./explorerqt_0.1.0_amd64.deb`. O pacote leva Qt 6.8 e uma libfm-qt com patches em `/opt/explorerqt`, o comando `/usr/bin/explorerqt`, a entrada de menu e o ícone. Como gerar o `.deb` e o prefixo de usuário (sem root): [docs/INSTALL.md](docs/INSTALL.md).

Primeira execução depois de uma versão com o nome antigo (`win11-explorer-qt`): as configurações (`~/.config/win11-explorer-qt`) e o cache de ícones baixados (`~/.local/share/Grekto/win11-explorer-qt`) são **copiados** (nunca movidos nem apagados) para `~/.config/explorerqt` e `~/.local/share/explorerqt`, uma única vez, se a pasta nova ainda não existir.

## Compilar e executar

Dependências: Qt 6.6 ou superior, libfm-qt 2.4 e lxqt-build-tools 2.4, além de CMake e Ninja. [docs/BUILDING.md](docs/BUILDING.md) descreve o SDK local verificado; não há bootstrap portátil de uma etapa para um checkout novo.

```bash
./scripts/build.sh                 # RelWithDebInfo; instala em .state/install
./scripts/build.sh Debug           # alternativa para depuração
./scripts/run.sh                   # executa o binário instalado (explorerqt)
```

Opcionalmente, `./scripts/install-dev.sh` cria apenas links de desenvolvimento do launcher, da entrada de menu e do ícone no escopo do usuário (`~/.local`); `--prefix HOME_DE_TESTE` usa outro diretório. Ele não muda associações MIME, padrões, autostart nem arquivos do sistema.

## Origem e créditos

O ExplorerQt é um **fork do [PCManFM-Qt](https://github.com/lxqt/pcmanfm-qt) 2.4.1** (projeto LXQt; autores: Hong Jen Yee (PCMan), a equipe LXQt, tsujan e muitas outras pessoas, veja [AUTHORS](AUTHORS)) e usa o [libfm-qt](https://github.com/lxqt/libfm-qt) 2.4.0 como biblioteca, com 5 patches locais (`patches/libfm-qt/`). Quanto do código original ainda existe foi **medido** com `git blame -w -M -C` por `tools/origin_stats.py`; método e números em [docs/ORIGIN.md](docs/ORIGIN.md) e na janela *Sobre → Origem e créditos*. Em resumo: a maior parte do código atual foi escrita depois do fork, mas o código original quase não foi reescrito, foi estendido.

O README original do upstream foi preservado em [README.upstream.md](README.upstream.md).

## Licenças

- ExplorerQt: **GPL-2.0-or-later** (texto da GPL v2 em [LICENSE](LICENSE); como o PCManFM-Qt).
- libfm-qt: LGPL-2.1-or-later. Qt 6: LGPL-3.0-only (ligado dinamicamente e substituível). Fluent UI System Icons: MIT (© Microsoft). Selawik: SIL OFL 1.1 (© Microsoft). Avisos completos: [packaging/THIRD_PARTY_NOTICES.md](packaging/THIRD_PARTY_NOTICES.md).

## Verificação

Os comandos, cenários exercitados e limites dos testes estão em [docs/VERIFICATION.md](docs/VERIFICATION.md). `ctest` roda toda a bateria (entradas `naming-contract`, `no-other-fm-names`, `origin-stats-contract`, `license-headers`, `explorer-about*`, `legacy-migration` cobrem o nome, a origem, as licenças, a página Sobre e a migração de configurações).

## Ícones

O app tem dois temas de ícones, escolhidos em **Preferências > Exibição** e em **Opções de Pasta > Geral** (valem na hora, em todas as janelas; a escolha fica em `[Appearance] IconTheme=fluent|windows` no `settings.conf`):

* **Fluent** (padrão): os [Fluent UI System Icons](https://github.com/microsoft/fluentui-system-icons) da Microsoft, licença **MIT**, já embutidos no programa (atribuição em `icons/fluent/LICENSE`, `icons/fluent/NOTICE` e `packaging/THIRD_PARTY_NOTICES.md`).
* **Windows** (opcional, em **três camadas por papel**: ícone do pacote Hayden, onde houver equivalente; senão **nosso redesenho** (`icons/clean`, SVG desenhados à mão, obra do projeto, embutidos no programa e usados só neste tema); senão Fluent, apenas para o que não tem nenhum dos dois): os ícones do Windows são propriedade da Microsoft e **não fazem parte deste software, não estão neste repositório e não são redistribuídos nos pacotes**. Só se o usuário escolher esse tema e aceitar o aviso, o programa baixa, no computador dele, um subconjunto pequeno (cerca de 40 arquivos `.ico`) de um repositório de terceiros sem licença declarada ([HaydenReeve/WindowsIcons](https://github.com/HaydenReeve/WindowsIcons), commit fixo `9442e3e`), sobre HTTPS, conferindo o sha256 de cada arquivo contra a tabela embutida no programa. O uso é por conta e risco do usuário e para uso pessoal. Qualquer falha, ou a falta do cache validado, deixa o tema Fluent inteiro. **Remover ícones baixados** apaga tudo. Detalhes, mapeamento papel→arquivo e lacunas: [docs/fidelity/icon-themes.md](docs/fidelity/icon-themes.md).
