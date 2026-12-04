# Origem do ExplorerQt e o quanto do código original ainda existe

Autor: Grekto. Este documento é a fonte dos números mostrados na página **Sobre → Origem e créditos**; eles são medidos, não estimados.

## O que o ExplorerQt é, juridicamente e tecnicamente

- **Fork / derivado do PCManFM-Qt 2.4.1** (projeto LXQt, https://github.com/lxqt/pcmanfm-qt). O histórico do git deste repositório contém o histórico completo do upstream (de 2012 até o commit base abaixo) e, depois dele, os commits do projeto. Autores originais: Hong Jen Yee (PCMan), a equipe LXQt, tsujan (também como «Tsu Jan»), Alf Gaida, Luís Pereira, Jerome Leclanche, Palo Kisa e muitas outras pessoas; os nomes estão em `AUTHORS` (resumo) e no `git log` (lista completa; algumas pessoas aparecem com mais de uma grafia).
- **Usa a libfm-qt** (https://github.com/lxqt/libfm-qt, LGPL-2.1-ou-posterior, versão 2.4.0) como biblioteca. Ela não está neste repositório: é obtida do upstream e compilada com os 10 patches de `patches/libfm-qt/` (descritos no `README.md` dessa pasta). Os patches são trabalho do projeto sobre código da libfm-qt, sob a mesma licença.
- **Licença**: GPL-2.0-ou-posterior (o texto de `LICENSE` é a GPL v2; os cabeçalhos dos arquivos do PCManFM-Qt dizem «version 2 of the License, or (at your option) any later version», e os arquivos novos levam `SPDX-License-Identifier: GPL-2.0-or-later`). Verificado por `tests/test_licenses.py`.
- **Independente da Microsoft**: «Windows» e «Explorer» são marcas da Microsoft; o projeto não tem afiliação com ela e não distribui nenhum ativo dela (ícones do Windows são baixados sob demanda, depois de um aviso, de um repositório de terceiros; veja `packaging/THIRD_PARTY_NOTICES.md`).

## Método (reproduzível)

`python3 tools/origin_stats.py --json` (ou `--write`, que também regrava a tabela abaixo, `docs/origin-stats.json` e `pcmanfm/explorerorigindata.h`). `--check` recalcula no commit gravado no JSON e falha se algo difere (CTest `origin-stats-contract`). Como atualizar os números: veja «Como atualizar» no fim.

1. **Base** = o pai do primeiro commit do projeto (autor `Grekto` ou `Hermes Agent`, as contas deste repositório): o último commit do upstream, tag `2.4.1`.
2. **Escopo** = os arquivos rastreados `*.cpp`, `*.h`, `*.ui` de `pcmanfm/` (o aplicativo). O arquivo gerado `explorerorigindata.h` fica de fora.
3. **Linha original** = linha do commit medido que `git blame -w -M -C` atribui a um commit que é a base ou seu ancestral. `-w` ignora mudanças só de espaço em branco; `-M`/`-C` seguem linhas movidas dentro de um arquivo e copiadas entre arquivos. Sem `-C`, o código movido para um arquivo novo contaria como novo.
4. **Arquivos** (contra a base): *idêntico* (mesmo blob), *alterado*, *reescrito* (alterado e com menos de 50 % de linhas originais), *removido* (some, seguindo renomeações) e *novo*.
5. **Só o que é compilado** = os arquivos listados em `pcmanfm/CMakeLists.txt`.
6. **Testes** = arquivos e linhas em `tests/`, funções de teste (QtTest, por expressão regular: aproximado) e entradas de CTest (informadas por `--ctest-entries N`, medidas com `ctest -N` na compilação). O upstream não tinha testes automatizados na base.
7. **Patches da libfm-qt** = linhas `+`/`-` dos arquivos `patches/libfm-qt/*.patch`.

O número é gravado em arquivo e **nunca é calculado quando o programa roda**.

## Números (gerados)

Medidos no commit `9e57d33326`, o último commit de código antes do commit que grava este documento (campo `measured_at` de `docs/origin-stats.json`). O commit fica gravado para que `--check` reproduza o mesmo resultado a qualquer momento; a tabela **não se atualiza sozinha** quando o código muda, só quando alguém roda `--write` (veja «Como atualizar»). Ela deixou de estar presa ao commit `29fb8b6097`, medido antes da fase 8 (veja «Por que o número caiu»).

<!-- origin-stats:begin -->
| Medida | Valor |
|---|---|
| Base (último commit do upstream) | `56312ce4a0` (tag 2.4.1), 1.757 commits do upstream |
| Medido no commit | `9e57d33326` (984 commits do projeto depois da base) |
| Fonte do aplicativo na base (`pcmanfm/*.{cpp,h,ui}`) | 43 arquivos, 17.542 linhas |
| Fonte do aplicativo agora | 185 arquivos, 68.711 linhas |
| Linhas ainda originais (blame -w -M -C) | 12.127 (17,6 % do código atual) |
| Linhas novas | 56.584 (82,4 % do código atual) |
| Linhas não vazias novas | 83,0 % |
| Do código da base, ainda presente | 69,1 % das 17.542 linhas |
| Só o que é compilado (listado em `pcmanfm/CMakeLists.txt`) | 134 arquivos, 61.521 linhas, 83,8 % novas |
| Arquivos novos / removidos | 152 / 10 |
| Arquivos do upstream: idênticos / alterados / reescritos (< 50 % original) | 6 / 27 / 6 |
| `git diff --shortstat` base..atual em `pcmanfm/` | +392.680 −34.947 linhas |
| Testes | 174 arquivos, 85.670 linhas, ~2.365 funções de teste, 348 entradas de CTest (o upstream não tinha testes) |
| Patches locais da libfm-qt | 10 (+1.029 −84 linhas) |
<!-- origin-stats:end -->

<!-- origin-files:begin -->
| Arquivo do upstream | Linhas na base | Ainda originais | % | Situação |
|---|---|---|---|---|
| `pcmanfm/desktopwindow.cpp` | 2.491 | 0 | 0,0 | removido |
| `pcmanfm/desktop-preferences.ui` | 729 | 0 | 0,0 | removido |
| `pcmanfm/application.cpp` | 1.134 | 747 | 65,9 | presente |
| `pcmanfm/desktoppreferencesdialog.cpp` | 371 | 0 | 0,0 | removido |
| `pcmanfm/settings.h` | 1.217 | 988 | 81,2 | presente |
| `pcmanfm/desktopwindow.h` | 216 | 0 | 0,0 | removido |
| `pcmanfm/about.ui` | 193 | 0 | 0,0 | removido |
| `pcmanfm/autorundialog.cpp` | 144 | 0 | 0,0 | removido |
| `pcmanfm/mainwindow.cpp` | 2.428 | 2.302 | 94,8 | presente |
| `pcmanfm/autorun.ui` | 96 | 0 | 0,0 | removido |
| `pcmanfm/tabpage.cpp` | 1.157 | 1.079 | 93,3 | presente |
| `pcmanfm/preferencesdialog.cpp` | 554 | 480 | 86,6 | presente |
| `pcmanfm/desktoppreferencesdialog.h` | 68 | 0 | 0,0 | removido |
| `pcmanfm/desktop-folder.ui` | 60 | 0 | 0,0 | removido |
| `pcmanfm/autorundialog.h` | 54 | 0 | 0,0 | removido |
| `pcmanfm/settings.cpp` | 1.023 | 971 | 94,9 | presente |
| `pcmanfm/main-win.ui` | 1.028 | 997 | 97,0 | presente |
| `pcmanfm/application.h` | 174 | 166 | 95,4 | presente |
| `pcmanfm/view.cpp` | 250 | 245 | 98,0 | presente |
| `pcmanfm/desktopentrydialog.cpp` | 173 | 169 | 97,7 | presente |
| `pcmanfm/tabpage.h` | 352 | 348 | 98,9 | presente |
| `pcmanfm/mainwindow.h` | 291 | 289 | 99,3 | presente |
| `pcmanfm/launcher.cpp` | 115 | 114 | 99,1 | presente |
| `pcmanfm/tabbar.cpp` | 186 | 185 | 99,5 | presente |
| (outros 19 arquivos do upstream) | 3.038 | 3.038 | 100,0 | presentes, sem perda |
| (cópias de linhas da base em arquivos novos, seguidas por `-C`) | | 9 | | novos |
| **Total** | **17.542** | **12.127** | **69,1** | |
<!-- origin-files:end -->


## Por que o número caiu (94,6 % → 69,1 %)

Esta versão do documento e o `README.md` diziam antes **75,5 % de código novo e 94,6 % do código da base ainda presente**, medidos no commit `29fb8b6097`. Os números de hoje são **82,4 % e 69,1 %**. Os dois pares estavam certos para o commit em que foram medidos; o que mudou foi o código. Entre aquele commit e `9e57d33326` a fase 8 removeu código morto e o modo «área de trabalho» do PCManFM-Qt, e reescreveu partes de arquivos do upstream.

Das 17.542 linhas que o PCManFM-Qt 2.4.1 tinha em `pcmanfm/`, **30,9 % já não estão no código**, assim:

- **25,2 % (4.422 linhas) estavam em 10 arquivos que o projeto removeu por inteiro**: 9 arquivos do modo «área de trabalho» do PCManFM-Qt (`desktopwindow.*`, `desktoppreferencesdialog.*`, `autorundialog.*`, `desktop-preferences.ui`, `desktop-folder.ui` e `autorun.ui`; 4.229 linhas) e o `about.ui` da página Sobre antiga (193 linhas), trocada por código novo. O upstream compila o modo «área de trabalho»; o ExplorerQt nunca o compilou (a lista de arquivos do `CMakeLists.txt` deixou de incluí-lo no primeiro commit do projeto) e a fase 8 apagou os arquivos. Dois modelos `.desktop.in` do mesmo modo também saíram, mas ficam fora do escopo da medição (só `*.cpp`, `*.h`, `*.ui`).
- **5,7 % (1.002 linhas) foram removidas ou reescritas dentro de arquivos que continuam.** As maiores perdas estão em `application.cpp` (perdeu 34,1 % das linhas originais), `settings.h`, `mainwindow.cpp`, `tabpage.cpp` e `preferencesdialog.cpp`; a tabela por arquivo acima tem todos. Aqui há reescrita de verdade, e é parte da queda.

O resto, 69,1 %, continua nos arquivos de hoje: a tabela por arquivo mostra `mainwindow.cpp` com 94,8 %, `tabpage.cpp` com 93,3 % e `settings.cpp` com 94,9 % das linhas originais, e 19 arquivos do upstream sem nenhuma linha perdida.

Duas observações para ler os números sem erro:

- «Do código da base, ainda presente» (69,1 %) e «linhas ainda originais» do código atual (17,6 %) respondem a perguntas diferentes (a primeira tem como denominador o que o upstream tinha, a segunda o que o projeto tem hoje, que cresceu). Nenhuma delas diminui a atribuição: o que ficou é código do PCManFM-Qt.
- «Reescrito» na tabela de números quer dizer que menos da metade das linhas **atuais** do arquivo é original; isso também acontece quando o arquivo só cresceu (`view.cpp` guarda 245 das suas 250 linhas originais e hoje tem 777). Por isso a contagem (6 arquivos) não é a contagem de arquivos reescritos por inteiro.

**A atribuição não mudou.** O ExplorerQt continua sendo um derivado do PCManFM-Qt 2.4.1 (GPL-2.0-ou-posterior; autores Hong Jen Yee (PCMan), a equipe do LXQt, tsujan e muitos outros, 175 nomes de autor distintos no histórico; veja `AUTHORS`). Os arquivos que vieram do upstream mantêm seus cabeçalhos e avisos de copyright, o histórico completo do upstream está neste repositório (a base `56312ce4a0`, tag 2.4.1, tem todos os arquivos removidos) e `LICENSE`, `AUTHORS` e `README.upstream.md` seguem como estão.

## Veredito

- **82,4 % do código atual** (56.584 de 68.711 linhas de `pcmanfm/`) foi escrito depois do fork; só 17,6 % das linhas de hoje ainda vêm do PCManFM-Qt. O conjunto de testes (85.670 linhas, que o upstream não tinha) é maior que o próprio aplicativo.
- **69,1 % das 17.542 linhas** do PCManFM-Qt 2.4.1 ainda estão no código; 30,9 % saíram, a maior parte (25,2 %) com 10 arquivos removidos por inteiro e o resto (5,7 %) removido ou reescrito dentro de arquivos que continuam.
- Portanto o ExplorerQt é um **derivado do PCManFM-Qt**: cerca de dois terços do código original continuam nos arquivos atuais, e o projeto também removeu e reescreveu parte dele. Dizer que o original «quase não foi reescrito» seria exagero, e dizer que «foi reescrito quase por inteiro» seria falso. O que se pode dizer com estes números: a maior parte do código de hoje foi escrita depois do fork, em cima do PCManFM-Qt, e cerca de dois terços do código original ainda está lá. A página Sobre mostra os mesmos números.

## Como atualizar

1. Primeiro entram os commits de código; os números descrevem um commit e **o commit que grava o resultado nunca é o medido** (ele vem depois dele).
2. Conte as entradas de CTest com `ctest -N` na compilação com ganchos de teste (a de Release lista menos entradas; veja `docs/PACKAGING.md`). Esta medição usou 348.
3. Rode `python3 tools/origin_stats.py --at <último commit de código> --ctest-entries N --write` (sem `--at`, o padrão é `HEAD`). Isso regrava `docs/origin-stats.json`, `pcmanfm/explorerorigindata.h` (dados da página Sobre; recompile) e as duas tabelas deste documento.
4. Reescreva à mão a prosa que cita números: «Por que o número caiu» e «Veredito» aqui, e as linhas de «Origin and credits» do `README.md`. `tests/test_origin_stats.py` e `tests/test_public_docs.py` comparam cada percentual da prosa com o JSON e falham se algum difere.
5. Confira com `python3 tools/origin_stats.py --check` e rode esses dois testes; depois commite. Commits de código posteriores não quebram o `--check` (ele mede sempre o commit gravado), mas deixam os números defasados: refaça a medição antes de cada versão publicada.
