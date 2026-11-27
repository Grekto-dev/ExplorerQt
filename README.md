# Win11 Explorer Qt

Fork de PCManFM-Qt que está reconstruindo, em Qt, uma interface inspirada no Explorador de Arquivos do Windows 11. Este repositório contém o **primeiro marco funcional**, não um clone completo.

## Estado atual

A janela já combina abas CSD, navegação, comandos e a visualização de pastas/arquivos baseada nos modelos do libfm-qt. A interface está apenas no tema claro. Sidebar e menus ainda estão sendo reconstruídos; o filtro atual procura na pasta aberta e **não** é uma busca recursiva.

## Compilar e executar

Dependências de desenvolvimento: Qt 6.6 ou superior, libfm-qt 2.4 e lxqt-build-tools 2.4, além de CMake e Ninja. Consulte [docs/BUILDING.md](docs/BUILDING.md) para detalhes do SDK local verificado; não há bootstrap portátil de uma etapa para um checkout novo.

```bash
./scripts/build.sh                 # RelWithDebInfo; instala em .state/install
./scripts/build.sh Debug           # alternativa para depuração
./scripts/run.sh                   # executa o binário instalado
```

Opcionalmente, `./scripts/install-dev.sh` cria apenas links de desenvolvimento do launcher, desktop entry e ícone próprio no escopo do usuário (`~/.local`). `--prefix HOME_DE_TESTE` permite testar em outro diretório. O instalador não muda associações MIME, padrões, autostart, configurações do desktop ou arquivos do sistema, e não abre a aplicação.

## Isolamento e limites

O projeto não se registra como gerenciador padrão de pastas, não substitui Nemo/Cinnamon e não instala serviço de sessão nem autostart. Veja [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md) e use `python3 scripts/check-isolation.py save .state/desktop-baseline.json` antes da primeira execução e `python3 scripts/check-isolation.py verify .state/desktop-baseline.json` depois. Não sobrescreva uma baseline existente. Ainda faltam acabamento visual, funcionalidades e testes extensivos; não há pacote `.deb` neste marco. O painel duplo legado não é exposto nesta interface de painel único.

## Verificação

Os comandos, cenários exercitados e limites dos testes estão em [docs/VERIFICATION.md](docs/VERIFICATION.md).

## Ícones

O app tem dois temas de ícones, escolhidos em **Preferências > Exibição** e em **Opções de Pasta > Geral** (valem na hora, em todas as janelas; a escolha fica em `[Appearance] IconTheme=fluent|windows` no `settings.conf`):

* **Fluent** (padrão): os [Fluent UI System Icons](https://github.com/microsoft/fluentui-system-icons) da Microsoft, licença **MIT**, já embutidos no programa (atribuição em `icons/fluent/LICENSE`, `icons/fluent/NOTICE` e `packaging/THIRD_PARTY_NOTICES.md`).
* **Windows** (opcional, em **três camadas por papel**: ícone do pacote Hayden, onde houver equivalente; senão **nosso redesenho** (`icons/clean`, SVG desenhados à mão, obra do projeto, embutidos no programa e usados só neste tema); senão Fluent, apenas para o que não tem nenhum dos dois): os ícones do Windows são propriedade da Microsoft e **não fazem parte deste software, não estão neste repositório e não são redistribuídos nos pacotes**. Só se o usuário escolher esse tema e aceitar o aviso, o programa baixa, no computador dele, um subconjunto pequeno (cerca de 40 arquivos `.ico`) de um repositório de terceiros sem licença declarada ([HaydenReeve/WindowsIcons](https://github.com/HaydenReeve/WindowsIcons), commit fixo `9442e3e`), sobre HTTPS, conferindo o sha256 de cada arquivo contra a tabela embutida no programa. O uso é por conta e risco do usuário e para uso pessoal. Qualquer falha, ou a falta do cache validado, deixa o tema Fluent inteiro. **Remover ícones baixados** apaga tudo. Detalhes, mapeamento papel→arquivo e lacunas: [docs/fidelity/icon-themes.md](docs/fidelity/icon-themes.md).

## Créditos e licenças

O código deriva do [PCManFM-Qt](https://github.com/lxqt/pcmanfm-qt), licenciado sob GPL-2.0-or-later; o [libfm-qt](https://github.com/lxqt/libfm-qt) é LGPL-2.1-or-later. Os avisos e atribuições do fork permanecem em [LICENSE](LICENSE) e [AUTHORS](AUTHORS). A interface e o tratamento de cores são código original do fork. Os glifos dos ícones são os **Fluent UI System Icons** (repositório open source [microsoft/fluentui-system-icons](https://github.com/microsoft/fluentui-system-icons), licença MIT, © Microsoft Corporation, commit `67e6dec1ee956af3ab4c746a2b3bb6a2e5520a44`), recoloridos por `scripts/build_fluent_theme.py`; o texto da licença acompanha o código em [icons/fluent/LICENSE](icons/fluent/LICENSE) e [icons/fluent/NOTICE](icons/fluent/NOTICE) e é instalado nos pacotes como `LICENSE.Fluent-MIT`. Nenhuma fonte (Segoe Fluent Icons/Segoe UI Variable), ícone ou outro arquivo do Windows faz parte deste repositório ou dos pacotes (veja a seção «Ícones»).

O README original do upstream foi preservado em [README.upstream.md](README.upstream.md).
