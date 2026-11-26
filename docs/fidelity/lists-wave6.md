# Listas — onda 6 (colunas de Detalhes, ícone selecionado, textos em inglês)

Pedido do usuário (capturas do app real × Windows). Item 1 (segunda divisória da barra lateral) está em `bars-alignment.md` §1c. O recuo direito das duas divisórias foi revertido na onda 7 ao valor medido (largura − 28), a pedido do usuário: `bars-alignment.md` §1d.
Material de referência: só capturas (clean room), `.state/p5/visual-20261118/vm-{dark,light}-details-full.png` (1440×900, 100 %, claro/escuro),
`.state/p8/polish-ref/full/`, `.state/p7/ref/` e `.state/p8/w6l-ref/` (capturas novas da VM desta onda e do app).

## 2. Colunas de Detalhes depois de navegar

**Windows (VM, medido nas capturas existentes `vm-*-details-full.png`, divisores do cabeçalho por varredura de colunas):** ordem
**Nome · Data de modificação · Tipo · Tamanho**; divisores em x = 600 / 744 / 864 / 944 com a lista começando em 328:
Nome 271 (a partir do início da lista; o app mede 258 mais o recuo de 15 px da lista = 273, A03: ±2 px, não alterado), **Data de modificação 144, Tipo 120, Tamanho 80**.
Os valores 258/144/120/80 já eram os padrões do app (`CustomColumnWidths`, `ExplorerDefaultsVersion` 2) e não mudaram.

**Causa do desvio no app.** A ordem Nome/Data/Tipo/Tamanho era aplicada **uma vez** por árvore (`MainWindow::setTabIcon`, `moveSection`). Cada navegação da aba
reinicia o modelo do proxy; o `QHeaderView::reset()` apaga a ordem visual (volta Nome, Tipo, Tamanho, Data), e o libfm (`FolderViewTreeView::layoutColumns`, enfileirado
no mesmo `reset()`) distribui as larguras por coluna **visual** — Data de modificação passava a receber a 4ª largura (80 px, texto truncado) e Tipo/Tamanho as de 144/120.
O título «Tamanho» aparecia cortado porque o cabeçalho trabalhava com a largura errada. Reproduzido por teste (`order QList(0, 1, 2, 3)` depois de `chdir`).

**Correção** (`explorerKeepDetailsOrder` / `explorerApplyDetailsOrder`, `pcmanfm/explorercontent.cpp`): a ordem é reaplicada a cada `modelReset` do modelo
da árvore (a conexão é feita depois da do próprio view, então roda depois do `QHeaderView::reset()` e antes do layout enfileirado do libfm) e, quando uma seção é movida
(aba nova, árvore recriada ao trocar de modo de exibição), o `layoutColumns()` do libfm é reenfileirado para redistribuir as larguras na ordem certa. Colunas restantes (Criação, Exclusão,
Proprietário, Grupo, ocultas por padrão) ficam depois, na ordem lógica.

**Persistência.** O app guarda **uma lista global** de larguras (`FolderView/CustomColumnWidths`, por coluna visual, gravada em `settings.conf` ao sair e
lida ao iniciar), compartilhada por todas as abas, janelas e pastas: uma largura arrastada pelo usuário fica na MESMA coluna depois de navegar, numa aba nova, numa
janela nova e depois de reiniciar (teste `detailsUserWidthsPersistAcrossNavigationAndTabs`; a gravação/leitura do arquivo é o caminho já coberto por
`oldDefaultsMigrateButUserChoicesSurvive`). A ordem não é configurável (sem arrastar seção), sempre Nome/Data/Tipo/Tamanho.

**Windows guarda por pasta? SIM (medido na VM, `.state/p8/w6l-ref/vm/`, 2026-11-25, tema escuro, 100 %).** Duas pastas novas e nunca visitadas, `w6l-a` e `w6l-b` (task-owned, criadas e
apagadas nesta rodada), abertas em Detalhes (o padrão de uma pasta nova). Divisores do cabeçalho medidos por varredura de colunas (`tools/hdrdiv.py`, cor #636363):

| Captura | x dos divisores (lista começa em 168) | larguras Nome / Data / Tipo / Tamanho |
|---|---|---|
| `10-a-fresh` (pasta nova) | 439 · 583 · 703 · 783 | 271 · **144 · 120 · 80** |
| `11-a-date-wider` (arrasto do divisor da Data, +60 px) | 439 · 643 · 763 · 843 | 271 · **204** · 120 · 80 |
| `12-b-same-window` (mesma janela navegou para `w6l-b`, nunca vista) | 439 · 583 · 703 · 783 | volta ao padrão 144 · 120 · 80 |
| `13-a-back-same-window` (voltou para `w6l-a` na mesma janela) | 439 · 643 · 763 · 843 | **204 mantida** |
| `14-a-new-window` (outra janela em `w6l-a`) | 439 · 643 · 763 · 843 | **204 mantida** |

Ou seja: o Windows lembra a largura **por pasta** (e a pasta nova começa com 144/120/80); o app guarda **uma lista global** (a última largura que o usuário arrastou vale para todas as pastas).
O padrão medido bate com o do app (258/144/120/80). **Desvio conhecido e deliberado desta onda:** a memória por pasta do Windows (`Shell\Bags`) não foi reproduzida, só a
ordem e os padrões; o app não pode cortar nem trocar colunas ao navegar, que era o pedido. **NÃO MEDIDO:** persistência do Windows depois de **reiniciar o Explorer/a máquina** (não é permitido
reiniciar processos nesta VM; o estado fica no registro `HKCU\Software\Classes\Local Settings\Software\Microsoft\Windows\Shell\Bags/BagMRU`, 90 bags na VM, o que indica persistência), e o
efeito do «Aplicar às pastas» / de outro tipo de pasta (Imagens, Músicas, Downloads têm modelos de coluna próprios no Windows).

Testes (`tests/content/tst_content.cpp`): `detailsColumnsSurviveNavigation` (claro/escuro: ordem, larguras 258/144/120/80 e **título que cabe na seção** — largura do texto ≤ seção − 7 − 8 (primeira coluna 16) —
depois de abrir, `chdir`, voltar, avançar, pasta vazia, recarregar, aba nova e janela nova) e `detailsUserWidthsPersistAcrossNavigationAndTabs`. CTest: `explorer-content`,
`explorer-content-clean` (DPR 1), `explorer-content-clean-dpr-{1.5,2}` e `explorer-content-lists-fluent-dpr-{1.5,2}`.
RED na base: `after chdir: order QList(0, 1, 2, 3)`; uma versão da correção sem o relayout do libfm ainda falhava na aba nova com larguras trocadas (`258, 80, 200, 120`).

## 3. Ícone da pasta selecionada oliva/acinzentado

**Causa:** o `QCommonStyle` pinta o ícone de uma linha selecionada com `QIcon::Selected`, que o Qt *gera* misturando o pixmap com a cor de realce da paleta
(pasta amarela → oliva no escuro, azulada no claro). O Windows mantém as cores do ícone e só muda o fundo.
**Correção** (`ExplorerContentStyle::drawControl`, `NoSelectionTintIconEngine`): o item selecionado é pintado com um `QIcon` cujo modo Selected devolve o pixmap Normal
(Disabled e Active continuam como estavam); o fundo da linha (pílula, cores e borda) não mudou. Vale para a árvore Detalhes e para os modos horizontais
(Lista/Compacto), que passam pelo mesmo `CE_ItemViewItem`; os modos de ícones já pintavam o ícone em Normal (o libfm seleciona o texto). A árvore da barra lateral já
pintava em `QIcon::Normal`.
**Teste:** `selectedFolderIconKeepsItsColour` — o pixel mais vivo (S·V) dentro da caixa de 16 px do ícone da pasta selecionada tem o mesmo matiz (< 8°) e saturação (< 0,12) que o da pasta não
selecionada, janela ativa e inativa, claro e escuro, `clean` e Fluent, DPR 1/1,5/2. RED na base: `#b9a63e` (selecionada) × `#f5b205` no escuro, `#28519a` × `#f5b205` no claro.

## 4. Textos em inglês

**De onde vêm** (capturas no Xephyr privado em `LC_ALL=C` e `LC_ALL=pt_BR.UTF-8`, `.state/p8/w6l-ref/app/`):

| Texto em inglês | Origem | Traduzido |
|---|---|---|
| Name · Date modified · Type · Size, «File folder», «CSV File», «Text Document» (cabeçalho e coluna Tipo) | **do próprio app**: `ExplorerContent` (`explorercontent.cpp`, `ctr()`), fonte em inglês + catálogo `pcmanfm-qt_pt_BR.ts` | catálogo (ver abaixo); **não alterado** |
| By File Name… · Ascending/Descending · Folder First… (menu Classificar), Show Hidden · Show Thumbnails (Mostrar), Open Terminal | **do próprio app**: `main-win.ui` | **sim, fonte em português** |
| Open in New Tab / New Window / Terminal (menu de contexto moderno) | **do próprio app**: `view.cpp` | **sim, fonte em português** |
| Open · Open With… · Create New · Paste · Select All · Sorting · Show Hidden · Folder Properties · Compress · Properties (menu de contexto moderno) | **libfm-qt** (`filemenu.cpp`/`foldermenu.cpp`), catálogo próprio `libfm-qt_pt_BR.qm` | **não** — lacuna ambiental |

**Catálogos e o app instalado em pt-BR.** `Application::init()` carrega `pcmanfm-qt_<locale>.qm` de `<exe>/../share/win11-explorer-qt/translations`. Com o locale
`pt_BR` **e** o `.qm` instalado (prefixo portátil e `.state/install`) tudo do app aparece em português (capturado: «Por nome», «Ascendente», cabeçalho «Nome · Data de modificação · Tipo · Tamanho», «Pasta de arquivos»).
Executando o binário de um diretório de build (sem `share/`) ou com um locale que não é pt, aparece o inglês. Os textos de coluna e de tipo (`ExplorerContent`) continuam
dependendo do catálogo (a tabela de tipos é inteira em inglês na fonte); a lista pedida pelo usuário (Mostrar, Abrir no Terminal, Crescente/Decrescente) passou a ter fonte em português.
Palavras escolhidas do Windows pt-BR (Crescente/Decrescente medidas em `this-computer-page.md`): Crescente, Decrescente, Itens ocultos, Miniaturas, Nome, Data de modificação, Tipo, Tamanho,
Abrir em nova guia/janela, Abrir no Terminal. A tradução das entradas do `.ts` das demais línguas deixa de casar com estas fontes (voltam ao português); o `pcmanfm-qt_pt_BR.ts` mantém as entradas antigas (teste `ptBrTermsAreConsistent` as lê).

**LACUNA AMBIENTAL (corrigida na onda 8 / L6: ver `i18n-l6.md`; texto da época abaixo): libfm-qt sem catálogo.** `libfm-qt_pt_BR.qm` existe no SDK (`.deps/prefix/share/libfm-qt6/translations/`, contém «Show Hidden», «Create &New»…),
mas o libfm-qt procura em `LIBFM_QT_DATA_DIR/translations` — no overlay privado é `<overlay>/share/libfm-qt6` (sem `translations/`) e o prefixo portátil instalado
(`~/.local/opt/win11-explorer-qt/share`: `doc icons win11-explorer-qt`) não traz `share/libfm-qt6/translations`. Por isso Open, Open With…, Create New, Paste, Select All, Sorting, Show Hidden,
Folder Properties, Compress e Properties do menu de contexto moderno aparecem em inglês **mesmo em pt_BR** no app instalado. Corrigir é empacotamento (copiar os `.qm` do libfm-qt) ou
substituir esses rótulos no menu clássico/moderno (hoje só o clássico é renomeado, `explorercontextmenu.cpp`); fora do escopo deste pedido.

Testes: `ExplorerTest::sortAndShowMenusAreInPortugueseWithoutACatalogue` e `CtxMenuTest::modernMenuEntriesOfTheAppAreInPortugueseWithoutACatalogue` (RED com `view.cpp` revertido:
`find(m, "Abrir em nova guia")` falso).

## NÃO MEDIDO
* Persistência do Windows após reiniciar o Explorer e colunas de pastas de tipos especiais (Imagens, Músicas, Downloads): ver §2.
* Windows a 150 %/200 %: só 100 % na VM; os testes comparam os mesmos valores em px lógicos.
* Fluent: capturas do app com o conjunto Fluent foram feitas com o binário do build `clean` forçando `EXPLORER_ICON_SET=fluent`.
