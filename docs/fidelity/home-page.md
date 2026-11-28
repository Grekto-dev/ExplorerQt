# Página "Início" — Windows 11 × implementação

Pedido do usuário (fase 8, onda 19): "também preciso recriar a página \"início\", com todos itens (acesso rápido, recentes, favoritos, compartilhado, etc),
ícone na tab, etc."
Referência: `.state/p8/w19-ref/home/{RESUMO.md,MANIFEST.md,a0.uia.txt,*.png,light/,dpi125/}` (VM Windows 11 Pro 26H2 build 26300.9711, pt-BR, 1440×900, 100 %/125 %,
claro e escuro; medição w19v) e os quadros antigos `.state/p8/ref/full/inicio-*.png`.
Código: `pcmanfm/explorerhomepage.{h,cpp}` (widget), `explorerhomesource.{h,cpp}` (fonte de dados + leitor do `recently-used.xbel`),
`explorerhomestore.{h,cpp}` (estado do app: privacidade, favoritos, frequentes), `explorerhomehost.cpp` (lado do `TabPage`).
Testes: `tests/home/tst_home.cpp` (`explorer-home`, `explorer-home-dpr15`, `explorer-home-dpr2`).

## O que existia antes

"Início" era só o primeiro item da barra lateral e abria a **pasta pessoal** (`file:///home/<user>`) no `Fm::FolderView`; não havia página, aba
com ícone próprio, Acesso rápido em blocos, Recentes, Favoritos nem Compartilhado. O ícone de casa só existia no item da barra lateral e na silhueta
da barra de endereço da pasta pessoal.

## Como funciona agora

* **Endereço**: `home:///` (esquema virtual, igual ao `computer:///`): `TabPage::chdir` não cria `Fm::Folder`; o `folderView_` fica oculto e o
  `ExplorerHomePage` (`QAbstractScrollArea`, pintado à mão, só a faixa visível é desenhada) ocupa a aba. Para o resto do app a aba tem
  `path() == home:///` (histórico, voltar/avançar, atualizar = F5, pesquisar, nova aba/janela, barra lateral, barra de endereço).
* **Entradas**: item **Início** da barra lateral (abre a página; "Abrir em nova guia/janela" do menu dele também); **Alt+Home**;
  **"+" e Ctrl+T abrem uma aba Início** (medido: frame 50, "2 abas Início"); a pasta pessoal continua na barra lateral em *Este Computador*.
* **Aba**: título `Início` (`tr`), ícone **casa** = papel `home` de `tools/icons/role_sources.py` (Windows: *Redesenho*, o Hayden não tem casa; Fluent: ícone Fluent
  `home`). A barra de endereço mostra a casa + `Início`; a caixa de pesquisa `Pesquisar em Início` filtra blocos e linhas pelo nome (sem caixa/acento).
* **Fontes de dados, sem bloquear a janela** (nada de cookie, rede ou `stat` na GUI):
  * *Acesso rápido* = pastas conhecidas XDG (`QStandardPaths`: Área de Trabalho, Downloads, Documentos, Imagens, Músicas, Vídeos; fixas, com alfinete,
    subtítulo "Armazenado localmente") + pastas fixadas pelo usuário (os mesmos favoritos da barra lateral, `Fm::Bookmarks`) + **frequentes** (contagem de aberturas guardada pelo
    app, ≥ 3, até 20, sem alfinete, subtítulo = pasta-pai estilo Windows `pedro/w8-fixture`). Existência das pastas verificada na *thread* de trabalho.
  * *Recentes* = `~/.local/share/recently-used.xbel` lido com `QXmlStreamReader` numa **thread desanexada** (`pthread`, no máximo 8 MiB lidos, 300 candidatos, 100 linhas
    mostradas), + arquivos abertos pelo app (`Launcher::launchedFiles/Paths`). Entradas locais só aparecem se o `stat` da *thread* confirmar; URIs não locais (`smb://`, `sftp://`…)
    **nunca são tocados**. Um ponto de montagem de rede morto atrasa a lista, nunca a janela (teste com 5000 entradas inexistentes: `refresh()` volta em < 0,5 s e o resultado chega por sinal).
  * *Favoritos* = lista do app (`home.conf`), "Adicionar aos Favoritos" no menu de uma linha.
  * *Compartilhado* = montagens de rede do GVfs (`smb://`, `sftp://`, `nfs://`, `dav://`…; `GVolumeMonitor`, sem E/S). **O Windows lista arquivos compartilhados com a conta Microsoft**; não há equivalente no Linux:
    com nenhuma montagem aparece o estado vazio medido. (INFERIDO: o que a aba lista.)
* **Privacidade** (API para o diálogo Opções de Pasta; a caixa de seleção/UI é do agente do diálogo): `ExplorerHomeStore::instance()`
  * `showRecent()` / `setShowRecent(bool)` — chave `[Privacy] ShowRecentFiles` (padrão ligada). **Desligada de verdade**: o `xbel` não é lido, nada é gravado, a aba mostra o estado
    "Não é possível mostrar a atividade recente" com o link **Abrir configurações de privacidade em Opções de Pasta** (abre `showExplorerFolderOptions`).
  * `showFrequent()` / `setShowFrequent(bool)` — `[Privacy] ShowFrequentFolders`: desligada, os frequentes somem e nada é contado.
  * `clearHistory()` — botão **Limpar**: zera frequentes, arquivos abertos e remoções; tudo que foi acessado antes de agora some também da lista do sistema (guarda `History/ClearedBefore`; o `xbel` do sistema **não** é editado). Favoritos ficam.
  * Sinais `changed()` / `privacyChanged()`. Arquivo: `<perfil>/home.conf` (mesmo diretório do `settings.conf`).
  * **Integrado na onda 19 (`w19-int`)**: Opções de Pasta > Geral > Privacidade tem as caixas «Mostrar arquivos usados recentemente» (`showRecentFiles`) e «Mostrar pastas usadas frequentemente» (`showFrequentFolders`) ligadas a
    `showRecent()`/`showFrequent()` (OK/Aplicar gravam, Cancelar não, Restaurar Padrões liga as duas) e o **Limpar** (pendente até Aplicar/OK, como o resto do diálogo) chama `clearHistory()` além de limpar os recentes/buscas de `Settings`.

## Medidas (px físicos a 100 %; origem do viewport = (168,136) da janela 1440×900)

| Elemento | Windows | Implementação (`ExplorerHomeMetrics`) | Teste |
|---|---|---|---|
| Cabeçalho Acesso rápido | caixa da seta 36×36 em (182,142); chevron 11×6 centrado; texto x226, 14 px semibold | `kChevronBox*`, `kHeaderTextX=58` | `geometryIsTheMeasuredOne` |
| Bloco | célula UIA 270×64, passo X 284, Y 60; placa visível = célula −3 px (264×58); ícone 48 em (+79,+8); nome 12 px em (+139,+8), subtítulo (+139,+24); alfinete 10 px centro (+148,+48) | idem | idem, `hoverAndSelectionPlates` |
| Colunas da grade | 4 a 1264 px; 3 a 125 % | `(w − 37 + 14) / 284` | `fewerColumnsOnANarrowView…` |
| Placas | hover do bloco = fill `#272727` + borda 2 px `#343434`; selecionado = fill `#272727` + borda `#4CC2FF`; selecionado+ponteiro = `#222222` / `#47B2E9`; claro `#F6F6F6`/`#EDEDED`, `#0067C0`, `#F9F9F9`/`#1875C5`; raio 6; linha: hover só fill | `Tokens` | `darkPixels…`, `lightPixels…`, `hoverAndSelectionPlates` |
| Pílulas | grupo y370; cápsula 104/104/141 × 31 em y379, x226/338/450 (gap 8); ativa `#4CC2FF`/`#0067C0` com texto preto/branco; inativa `#272727`+borda `#212121` / `#F6F6F6`+`#FAFAFA`; hover `#222222`/`#F9F9F9`; texto 14 px, ícone 16 px a 12 px | `kPill*` | idem |
| Recolher Acesso rápido | pílulas sobem de y379 para y197 | `kGapCollapsed=6` | `collapsingAcessoRapido…` |
| Lista | cabeçalho y432 h26 (`Nome` x258, `Data de acesso` x780, `Atividade` x1099, 14 px); linhas pitch 44, 1ª em y475, placa x182..1417 (1236×40); ícone 32 em x258; nome/local/data 12 px em x302/302/780 | `kCol*`, `kRow*` | `geometryIsTheMeasuredOne`, `rowsShowNameLocationAndDate` |
| Botões da linha | 3 botões 24×24 (pasta, Copilot, ···) em hover/seleção, centros x672/712/752 | 2 botões 24×24 (**sem Copilot**: pasta e ···) em dateX−68 / dateX−28 | `rowButtonsOpenTheLocationAndTheMenu` |
| Estados vazios | textos exatos do RESUMO §2; ilustração 117 px; título negrito; corpo 20 px de pitch; link `#99EBFF` | `emptyTitle/Body/Link*` | `emptyStatesUseTheMeasuredWording`, `recentsOffShowsThePermissionState…` |
| Cores | fundo `#191919`/`#FFFFFF`; texto `#FFFFFF`/`#1B1B1B`; secundário `#CBCBCB`/`#616161` | `Tokens` | idem; contraste ≥ 4,5:1 medido em pixels (`textContrastIsAtLeast4_5InBothThemes`, `emptyStateTextContrast`) |
| Menus de contexto | bloco fixado, frequente, linha de Recentes/Favoritos, fundo | itens abaixo | `knownFolderMenuUnpinsOnThePage`, `frequentFolderMenuPinsAndRemoves`, `recentRowMenu…`, `theBackgroundMenu…` |
| Tooltips | bloco fixado `Fixo` / `Caminho: Armazenado localmente`; comum `Caminho: Imagens`; linha `Caminho: …`; botões `Abrir o local do arquivo` / `Confira mais ações para esse arquivo` | texto simples (`Qt::convertFromPlainText`) | `tooltipsAreThePathAndThePinnedWord` |
| Barra de status | `29 itens` (9 blocos + 20 linhas na VM); `1 item selecionado` + tamanho do arquivo | `explorerStatusTotalText/SelectionText` | `geometryIsTheMeasuredOne`, `clickSelectsAndDoubleClickOpens` |

Menus (o que o app consegue fazer; o resto do menu do Windows — Verificar com o Defender, Conceder acesso a, Restaurar versões anteriores, Incluir na biblioteca, Fixar em Iniciar,
Enviar para, Abrir no Terminal, Criar atalho, Abrir com…, Editar/Imprimir/Perguntar ao Copilot — **não existe aqui e foi omitido**):

* bloco fixado: **Abrir** (negrito) · Abrir em nova guia · Abrir em nova janela · Desafixar do Acesso rápido ‖ Copiar como caminho ‖ Copiar ‖ Propriedades
  (nas pastas conhecidas, "Desafixar" as esconde na página — `home.conf [Quick] UnpinnedKnown`; a lista fixa da barra lateral não muda);
* bloco frequente: Abrir · nova guia · nova janela · **Fixar no Acesso rápido** · **Remover do Acesso rápido** ‖ …;
* linha de Recentes: Abrir · **Adicionar aos Favoritos** (ou Remover dos Favoritos) · **Remover da lista** ‖ Copiar como caminho ‖ Copiar ‖ Abrir local do arquivo ‖ Propriedades;
  Favoritos: **Remover dos Favoritos** no lugar de Remover da lista; o botão ··· abre o mesmo menu;
* fundo: Exibir ▸ (Blocos ✓, Conteúdo cinza) · Classificar por ▸ (cinza) · Agrupar por ▸ (cinza) · **Atualizar** ‖ Colar (cinza).

Teclado: setas movem a seleção (grade de blocos; ↓ do último bloco entra na lista), Home/End/PgUp/PgDn, Shift estende, Ctrl move sem selecionar, **Enter** abre,
**Ctrl+Enter** abre em nova guia, **Delete** = Remover da lista / dos Favoritos (o arquivo nunca é tocado), Ctrl+A, Menu/Shift+F10, Backspace e botões do mouse voltam/avançam.
Duplo clique abre; clique do meio num bloco abre em nova guia.

## INFERIDO (não medido na VM)

* Cores claras de hover/seleção de linhas e do link do estado desligado; anel de foco do teclado (= placa de seleção); hover do botão da seta.
* Número de colunas em larguras ≠ 1264 px (fórmula acima, a 125 % o Windows mostra 3); largura da coluna Data em janelas estreitas (`51 %` da largura, entre 300 e 612); coluna Atividade escondida quando não cabe.
* Texto máximo dos subtítulos (106 px nos fixados, 114 nos demais, das elisões dos quadros); contagem do status (`blocos + linhas`).
* Limite de 100 linhas em Recentes e 20 frequentes (a VM tinha < 30); regra de "frequente" (≥ 3 aberturas).
* Wording de "Recentes" ligado porém vazio (`Seus arquivos recentes aparecerão aqui.` / `Os arquivos que você abrir aparecerão aqui para acesso rápido.`).
* Ilustrações: vetores próprios no lugar dos bitmaps do Windows. Ícones das pílulas: vetores próprios (relógio, estrela, duas pessoas).

## Divergências conscientes

* **Alt+Home**: no Windows 11 medido **não faz nada** (testado 2×); o app mantém a ação `Home` (Alt+Home) e agora ela abre a página Início.
* Barra de comandos e menu Visualizar da Início (Copiar habilitado com seleção, Visualizar = Blocos/Conteúdo, Filtro por tipo) **não** foram replicados: a página usa o mesmo comportamento
  da página Este Computador (comandos de arquivo desabilitados); o menu de contexto traz Copiar.
* Rolagem: a barra do app (a do Windows é um indicador de 2 px que expande no hover).
* Seção **Recomendado** (ausente na VM) e OneDrive/conta Microsoft: não existem aqui.
* Painel de detalhes na Início (só informa a pasta atual; sem tratamento próprio).

## Capturas

`docs/fidelity/home-page/` (offscreen, fixture da VM): `home-{dark,light}-dpr{1,2}-{recent,favorites,shared,collapsed}.png` e `window-dpr{1,2}.png`
(janela inteira com a barra lateral e a aba). `cmp-*.png`: **em cima o quadro da VM** (área de conteúdo 1264×684), **embaixo a implementação** (mesma largura, dados de fixture diferentes):
dark-recent, dark-favoritos, dark-compartilhado, dark-collapsed, light-recent. Diferenças visíveis restantes: ícones de arquivo (Fluent no lugar dos do Windows), ilustrações vetoriais, vírgula do
separador de pasta (`/` em vez de `\\`), glifos 8 % mais largos (Selawik × Segoe UI Variable).
