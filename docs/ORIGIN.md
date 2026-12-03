# Origem do ExplorerQt e o quanto do código original ainda existe

Autor: Grekto. Este documento é a fonte dos números mostrados na página **Sobre → Origem e créditos**; eles são medidos, não estimados.

## O que o ExplorerQt é, juridicamente e tecnicamente

- **Fork / derivado do PCManFM-Qt 2.4.1** (projeto LXQt, https://github.com/lxqt/pcmanfm-qt). O histórico do git deste repositório contém o histórico completo do upstream (de 2012 até o commit base abaixo) e, depois dele, os commits do projeto. Autores originais: Hong Jen Yee (PCMan), a equipe LXQt, tsujan (também como «Tsu Jan»), Alf Gaida, Luís Pereira, Jerome Leclanche, Palo Kisa e muitas outras pessoas; os nomes estão em `AUTHORS` (resumo) e no `git log` (lista completa; algumas pessoas aparecem com mais de uma grafia).
- **Usa a libfm-qt** (https://github.com/lxqt/libfm-qt, LGPL-2.1-ou-posterior, versão 2.4.0) como biblioteca. Ela não está neste repositório: é obtida do upstream e compilada com os 10 patches de `patches/libfm-qt/` (descritos no `README.md` dessa pasta). Os patches são trabalho do projeto sobre código da libfm-qt, sob a mesma licença.
- **Licença**: GPL-2.0-ou-posterior (o texto de `LICENSE` é a GPL v2; os cabeçalhos dos arquivos do PCManFM-Qt dizem «version 2 of the License, or (at your option) any later version», e os arquivos novos levam `SPDX-License-Identifier: GPL-2.0-or-later`). Verificado por `tests/test_licenses.py`.
- **Independente da Microsoft**: «Windows» e «Explorer» são marcas da Microsoft; o projeto não tem afiliação com ela e não distribui nenhum ativo dela (ícones do Windows são baixados sob demanda, depois de um aviso, de um repositório de terceiros; veja `packaging/THIRD_PARTY_NOTICES.md`).

## Método (reproduzível)

`python3 tools/origin_stats.py --json` (ou `--write`, que também regrava a tabela abaixo, `docs/origin-stats.json` e `pcmanfm/explorerorigindata.h`). `--check` recalcula no commit gravado no JSON e falha se algo difere (CTest `origin-stats-contract`).

1. **Base** = o pai do primeiro commit do projeto (autor `Grekto` ou `Hermes Agent`, as contas deste repositório): o último commit do upstream, tag `2.4.1`.
2. **Escopo** = os arquivos rastreados `*.cpp`, `*.h`, `*.ui` de `pcmanfm/` (o aplicativo). O arquivo gerado `explorerorigindata.h` fica de fora.
3. **Linha original** = linha do commit medido que `git blame -w -M -C` atribui a um commit que é a base ou seu ancestral. `-w` ignora mudanças só de espaço em branco; `-M`/`-C` seguem linhas movidas dentro de um arquivo e copiadas entre arquivos. Sem `-C`, o código movido para um arquivo novo contaria como novo.
4. **Arquivos** (contra a base): *idêntico* (mesmo blob), *alterado*, *reescrito* (alterado e com menos de 50 % de linhas originais), *removido* (some, seguindo renomeações) e *novo*.
5. **Só o que é compilado** = os arquivos listados em `pcmanfm/CMakeLists.txt` (no commit medido, os arquivos do gerenciador de área de trabalho do upstream ainda estavam no repositório sem serem compilados; veja «Depois da medição» abaixo).
6. **Testes** = arquivos e linhas em `tests/`, funções de teste (QtTest, por expressão regular: aproximado) e entradas de CTest (informadas por `--ctest-entries N`, medidas com `ctest -N` na compilação). O upstream não tinha testes automatizados na base.
7. **Patches da libfm-qt** = linhas `+`/`-` dos arquivos `patches/libfm-qt/*.patch`.

O número é gravado em arquivo e **nunca é calculado quando o programa roda**.

## Números (gerados)

<!-- origin-stats:begin -->
| Medida | Valor |
|---|---|
| Base (último commit do upstream) | `56312ce4a0` (tag 2.4.1), 1.757 commits do upstream |
| Medido no commit | `0abf622287` (980 commits do projeto depois da base) |
| Fonte do aplicativo na base (`pcmanfm/*.{cpp,h,ui}`) | 43 arquivos, 17.542 linhas |
| Fonte do aplicativo agora | 185 arquivos, 68.706 linhas |
| Linhas ainda originais (blame -w -M -C) | 12.127 (17,7 % do código atual) |
| Linhas novas | 56.579 (82,3 % do código atual) |
| Linhas não vazias novas | 83,0 % |
| Do código da base, ainda presente | 69,1 % das 17.542 linhas |
| Só o que é compilado (listado em `pcmanfm/CMakeLists.txt`) | 134 arquivos, 61.516 linhas, 83,8 % novas |
| Arquivos novos / removidos | 152 / 10 |
| Arquivos do upstream: idênticos / alterados / reescritos (< 50 % original) | 6 / 27 / 6 |
| `git diff --shortstat` base..atual em `pcmanfm/` | +392.675 −34.947 linhas |
| Testes | 174 arquivos, 85.601 linhas, ~2.363 funções de teste, 281 entradas de CTest (o upstream não tinha testes) |
| Patches locais da libfm-qt | 10 (+1.029 −84 linhas) |
<!-- origin-stats:end -->

## Depois da medição

A tabela acima está presa ao commit `29fb8b6097` (campo `measured_at` de `docs/origin-stats.json`) e continua reproduzível por `--check`. Depois dela, a fase 8 removeu 11 arquivos do modo «área de trabalho» do PCManFM-Qt que o ExplorerQt nunca compilou (`desktopwindow.*`, `desktoppreferencesdialog.*`, `autorundialog.*`, `desktop-preferences.ui`, `desktop-folder.ui`, `autorun.ui` e dois modelos `.desktop.in`; ~4 250 linhas, vindas do upstream). Os arquivos continuam no histórico do git (a base `56312ce4a0`, tag 2.4.1, os tem) e a licença/atribuição do restante não mudou. Quem remedir num commit posterior a essa remoção verá o «ainda presente da base» menor (70,7 % das 17.542 linhas, medido no commit da remoção, em vez de 94,6 %) e 10 arquivos removidos em vez de 1: é a remoção de código que nunca foi compilado, não uma reescrita do que roda; o texto do «Veredito» abaixo descreve o commit medido e precisa ser reescrito junto com os limites de `tests/test_origin_stats.py` se a tabela for regerada.

Também depois da medição (w45), a libfm-qt ganhou os patches `0007` a `0010` (filas de eventos da pasta com índice hash, cópia em blocos no mesmo sistema de arquivos, remoção de lote no modelo, consulta do `FileInfoJob`): são 10 patches; a linha «Patches locais da libfm-qt» da tabela (6) é a do commit medido e só muda quando o coordenador refizer a medição (por último, `tools/origin_stats.py --write`).

## Veredito

- A maior parte do código **de hoje** é nova (mais de dois terços das linhas de `pcmanfm/`), e o conjunto de testes, que não existia, é maior que o próprio aplicativo.
- Mas o código **original** quase não foi reescrito: a imensa maioria (mais de 90 %) das linhas que o PCManFM-Qt 2.4.1 tinha ainda está lá, só um arquivo do upstream foi removido (o `about.ui` da página Sobre antiga, substituída por código novo) e só uma minoria dos arquivos do upstream tem menos da metade de linhas originais. O ExplorerQt **acrescentou** (a interface do Explorador, diálogos, ícones, transferências, página Início, etc.) muito mais do que **substituiu**.
- Portanto, «o projeto reescreveu boa parte do original» descreve mal o que aconteceu; o que se pode dizer com os números é «a maior parte do código atual foi escrita depois do fork, em cima do PCManFM-Qt, que continua sendo a base». É isso que a página Sobre registra.
