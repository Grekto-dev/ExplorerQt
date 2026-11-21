# Menus de contexto clássicos (estilo Windows 10) — fase 6

Opção: **Opções de Pasta ▸ Geral ▸ "Usar menus de contexto clássicos (estilo Windows 10)"** (chave `Behavior/ClassicContextMenu`, `Settings::classicContextMenu()`, padrão `false`). Desligada, nada muda: o clique direito mostra o menu atual (lista do libfm com a linha de ícones Recortar/Copiar/Renomear/Excluir do Windows 11, `explorerStyleFileMenu`). Ligada, o clique direito abre **direto** o menu clássico. O menu é montado a cada clique, então a opção vale para todas as janelas abertas assim que é aplicada (Aplicar/OK; Cancelar descarta; Restaurar Padrões desmarca e só vale ao aplicar).

Código: `pcmanfm/explorercontextmenu.{h,cpp}` (layout e estilo), ganchos mínimos em `View::prepareFileMenu/prepareFolderMenu`, linha da opção em `ExplorerFolderOptions::buildContextMenuStyleRow()`. Testes: `tests/ctxmenu/tst_ctxmenu.cpp` (`explorer-ctxmenu`).

## Referência medida (rodada 2: capturas da VM, 2026-11-21)

Fonte: `.state/p5/classic-ctx-20261121/` (raiz do repo; 1440×900, 1×, 96 dpi, Windows 11 build 26300.9711, pt-BR; locais, não distribuídas; sha256 em `guest-manifest.json`). Medido com Python/PIL (runs de cor, perfis de linha/coluna, diff contra `window-dark.png`). Use a versão **estável** do menu (`dark-folder-stable.png`, com "Abrir no Terminal"): o menu real varia com o carregamento de extensões.

| Medida | Referência (Windows) | Nossa (QSS/QStyle local à instância) |
|---|---|---|
| Caixa externa, pasta (escuro) | x417–722, y252–728 → **306 × 477** | largura mínima 306; altura = soma das linhas (teste `geometryRowsSeparatorsWidthBothThemes`) |
| Caixa, fundo da pasta | 240 × ~285 (largura ditada pelo item mais largo) | largura pelo conteúdo (Selawik ≠ Segoe UI) |
| Submenu "Enviar para" / "Exibir" | 270 × 154 / 220 × 202 (conteúdo) | idem, pelo conteúdo |
| Superfície / borda 1 px / divisor — **escuro** | `#2c2c2c` / `#3e3e3e` / `#3e3e3e` | idem (`CM::palette(true)`) |
| Superfície / borda / divisor — **claro** | `#f9f9f9` / `#e5e5e5` / `#e5e5e5` | idem (`CM::palette(false)`) |
| Texto escuro / claro | `#ffffff` / `#000000` | idem |
| Hover (pílula) escuro / claro | `#353535` / `#f0f0f0`; linhas 281–304 (24 px), x422–717 (4 px dentro da borda), raio ≈ 4 | idem: `margin:0 4px; border-radius:4px; height:24px` (teste `hoverPillDisabledInkAndCornersBothThemes`) |
| Texto desabilitado ("Colar") | escuro tinta máx. `#797979`; claro `#9f9f9f` (medido na tinta do glifo, pode ser levemente mais forte que a cor nominal) | idem |
| Padding borda→primeira/última linha | 4 px | 4 px |
| Passo de linha | 24 px | 24 px |
| Divisor | 7 px = 3 + linha 1 px + 3; linha 4 px dentro da borda (x422–717) | idem |
| Cantos externos | raio ≈ 4 px (borda reta começa a 4 px do canto; arco antialiased) | `border-radius:4px` + popup translúcido (`WA_TranslucentBackground`) |
| Texto: origem | ink do 1º glifo em x454 = caixa+37 (origem ≈ +36) | `kTextOffset = 36` |
| Ícone | 16 px, ink x428–443 = caixa+11 (10 dentro da borda), centrado na linha | `QMenu::icon { padding-left }` idem (ícones Fluent/tema do app, nunca os do Windows) |
| Seta de submenu | chevron 1 px, 5 × 7 px (ink x704–708 de 417–722 → 14 px da borda; y543–549 na linha 535–558, 1 px acima do centro) | chevron 5 × 7 PNG gerado; teste compara x (±1) e centro vertical (±2) |
| Marca de opção (Exibir ▸ Detalhes) | ● 7 × 6 px, x16–22 dentro da caixa do submenu, centro na linha; texto do submenu em +38 | `QMenu::indicator` com ● 7 × 6 (`kBulletOffset`) |
| Negrito | só "Abrir" | idem |
| Altura de caixa do texto | cap-height 9 px (A: y264–272) ⇒ Segoe UI 9 pt = 12 px | fonte do app (Selawik, aproximada; não é Segoe UI) |
| Deslocamento do submenu | caixa do filho começa **5 px dentro** da borda direita do pai (717 vs 722; 934 vs 939); linha-pai fica realçada | `kSubmenuOverlap = 5`, aplicado em `QEvent::Show` do submenu (o QSS-style ignora `PM_SubMenuOverlap`); teste `submenuOverlapsParentByFivePixels` |
| Alinhamento vertical do submenu | topo da caixa = topo da linha-pai **−3 px** (Enviar para 535→532, Conceder acesso 408→405, Incluir na biblioteca 456→453, Novo 605→602) e **−5 px** em Exibir (385→380: 1ª linha alinhada à linha-pai) | `kSubmenuTopOffset = 3`, `kSubmenuTopOptions = 5` (submenu com itens marcáveis), aplicados no `Show` do submenu só se o Qt não moveu a janela para caber na tela; teste `submenuTopMatchesTheReferenceOffsets`. Classificar por (também marcável) usa −5 por analogia: **UNMEASURED** (sem captura) |
| Menus abrem para cima por falta de espaço | sim (arquivos: `dark-file-*.png`) | lógica padrão do `QMenu::popup` (vira para cima/esquerda quando não cabe) |
| Teclas, Esc, mnemônicos | — | setas, Esc, mnemônicos (sublinhado só após a 1ª tecla) |

### Sombra (medida e implementada, com ressalvas)
Medida por diff `window-dark.png` × `dark-folder-stable.png` (razão de escurecimento do fundo, média de 45 colunas): **abaixo** da caixa 10,1 % → 9,7 % (2 px) → 8,6 % (4) → 7,0 % (6) → 5,4 % (8) → 3,5 % (10) → 2,4 % (12) → 1,2 % (14) → 0,4 % (16) → 0 (18+); **laterais** 3,2 % junto à borda → 2,5 % (2) → 1,1 % (4) → 0,9 % (6) → 0,3 % (8) → 0 (10); **acima**: não mensurável nas capturas (conteúdo da janela difere), assumido 0.

Implementação: `MenuShadow`, uma janela translúcida irmã (Qt::ToolTip, sem foco, transparente a entrada) com margens 10 px (lados) e 19 px (embaixo) em volta do popup, mapeada em `aboutToShow` — **antes** do popup, para o servidor empilhá-la abaixo dele — e que segue `Show/Move/Resize/Hide` do menu. O popup **não** muda de tamanho nem de posição, então a âncora do `QMenu::popup` (inclusive abrir para cima/esquerda por falta de espaço) fica intacta. Vale para o menu e seus submenus. Teste `shadowWindowMatchesTheMeasuredFalloffAndKeepsThePopupAnchor`: geometria da janela de sombra, alpha por pixel (tolerância 3/255) abaixo (d = 1, 7, 11, 13, 19) e nos lados, nada acima, mesmo `geometry()` do popup em duas aberturas, e o perfil comparado com as capturas reais (tolerância 0,03).

Limitações (registradas, não escondidas):
- **X11 sem compositor**: janelas ARGB sem compositor ficam pretas onde deveriam ser transparentes. Por isso `compositingAvailable()` consulta a seleção `_NET_WM_CM_S0` (via xcb); sem compositor o menu fica **opaco, de cantos retos e sem sombra** (nenhuma sombra/canto preto). Em Wayland/offscreen presume-se composição. `EXPLORER_CTXMENU_FORCE_COMPOSITING=0|1` força o resultado (diagnóstico).
- **Empilhamento real** (sombra por baixo do popup) só pode ser verificado num servidor X11 com compositor; o teste offscreen prova geometria e alpha, não a ordem de empilhamento. Não houve verificação em `:0/:1` (proibido nesta tarefa).
- O perfil de cima (0) e o das quinas é aproximado (distância euclidiana); a sombra do Windows tem leve deslocamento para baixo que aqui é modelado pelos dois perfis.

### Fonte
Segoe UI Variable 9 pt (12 px) no Windows; aqui Selawik (aproximada) — registrado; por isso os testes de pixel comparam geometria/cores/divisores/seta e a estrutura das linhas de texto, não o texto.

### UNMEASURED (as capturas não permitem)
- **Tempo de abertura/fechamento do submenu** (atraso de hover): capturas estáticas; usamos o atraso padrão do Qt (`SH_Menu_SubMenuPopupDelay`) e abertura imediata por → / Enter.
- Cor de **pressionado** (item sob clique): não capturado; igual ao hover.
- Largura do fundo e dos submenus dependentes de texto (fonte diferente).
- Animação de abertura (fade/slide) do Windows.
- Sombra de submenus (não há captura de submenu com fundo uniforme; usamos o mesmo perfil), alinhamento vertical de Classificar por e ícones coloridos de apps (Copilot, Fotos, Clipchamp).

## Menu de arquivo/pasta: referência × nossa, por tipo

Regra: a sequência da referência (capturas `dark-file-*.png`, `dark-multi-all.png`, `dark-folder-stable.png`) é mantida na ordem; entradas de `kWindowsOnlyOmitted` somem e os divisores que ficam vazios colapsam. Itens reais do Linux sem item no Windows (extras do libfm) entram onde descrito. Os testes `fileMenuOrderPerTypeMatchesReferenceMinusOmitted` (txt, jpg, mp3, zip, multi; escuro e claro) e `classicFolderOrderLabelsBoldArrowsIcons` derivam o esperado **da transcrição da referência** no próprio teste.

| Tipo | Referência (Windows 11, transcrição) | Nossa (Linux) |
|---|---|---|
| **pasta** | **Abrir**, nova guia, nova janela, Fixar no Acesso rápido, Terminal, Defender ‖ Conceder acesso, Restaurar versões, Incluir na biblioteca, Fixar em Iniciar, Copiar como caminho ‖ Enviar para ‖ Recortar, Copiar ‖ Criar atalho, Excluir, Renomear ‖ Propriedades | **Abrir**, nova guia, nova janela, Fixar, Terminal, Abrir com ▸ ‖ Copiar como caminho ‖ [extras libfm] ‖ Enviar para ▸, Novo ▸ ‖ Recortar, Copiar, Colar ‖ Criar atalho, Excluir, Renomear ‖ Propriedades |
| **txt** | **Abrir**, Copilot, Editar, Imprimir, Editar no Bloco de Notas, Favoritos, Defender, Abrir com… ‖ Conceder acesso ▸, Copiar como caminho, Compartilhar, Restaurar versões ‖ Enviar para ▸ ‖ Recortar, Copiar ‖ Criar atalho, Excluir, Renomear ‖ Propriedades | **Abrir**, Editar no editor de texto*, Abrir com ▸ ‖ Copiar como caminho ‖ Enviar para ▸ ‖ Recortar, Copiar ‖ Criar atalho, Excluir, Renomear ‖ Propriedades |
| **jpg** | **Abrir**, Editar com Fotos, Copilot, Editar com o Paint, Clipchamp, Definir como fundo, Imprimir, Editar no Bloco de Notas, Favoritos ‖ Girar à direita, Girar à esquerda ‖ Transmitir para Dispositivo ▸, Defender, Abrir com ▸ ‖ Conceder acesso ▸, Copiar como caminho, Compartilhar, Restaurar versões ‖ Enviar para ▸ ‖ … | **Abrir**, Editar no editor de texto* ‖ Abrir com ▸ (grupo próprio, como na referência) ‖ Copiar como caminho ‖ Enviar para ▸ ‖ … |
| **mp3** | **Abrir**, Clipchamp, Adicionar à fila (Reprodutor), Tocar (Reprodutor), Editar no Bloco de Notas, Favoritos, Transmitir ▸, Defender, Abrir com ▸ ‖ Conceder acesso ▸, Copiar como caminho, Compartilhar, Restaurar versões ‖ Enviar para ▸ ‖ … | **Abrir**, Editar no editor de texto*, Abrir com ▸ ‖ Copiar como caminho ‖ Enviar para ▸ ‖ … |
| **zip** | **Abrir**, nova guia, nova janela, Favoritos ‖ **Extrair Tudo…**, Fixar em Iniciar, Defender, Abrir com… ‖ Conceder acesso ▸, Copiar como caminho, Compartilhar, Restaurar versões ‖ Enviar para ▸ ‖ … | **Abrir** ‖ **Extrair Tudo…** (arquivador do libfm), Extrair aqui, Abrir com ▸ ‖ Copiar como caminho ‖ Enviar para ▸ ‖ … (sem editor de texto: igual à referência) |
| **seleção múltipla** (pastas + arquivos) | **Abrir**, nova janela, Fixar no Acesso rápido, Editar no Bloco de Notas, Terminal, Defender ‖ Conceder acesso ▸, Copiar como caminho ‖ Enviar para ▸ ‖ Recortar, Copiar ‖ Criar atalho, Excluir, Renomear ‖ Propriedades | **Abrir**, nova janela (só as pastas), Fixar (só as pastas), Editar no editor de texto* (só os arquivos), Terminal (só as pastas) ‖ Copiar como caminho ‖ Enviar para ▸ ‖ … (sem Abrir com: tipos mistos) |

\* "Editar no editor de texto" substitui "Editar no Bloco de Notas": só aparece se há um aplicativo padrão **real** para `text/plain` (GIO `g_app_info_get_default_for_type`), em seleções com pelo menos um arquivo comum que não seja arquivo compactado (txt, jpg, mp3 e multi, como na referência; zip não). Abre os arquivos no aplicativo padrão (teste `editorEntryRunsTheDefaultTextEditorOnRegularFiles` usa um editor de fixture que grava os argumentos). Sem aplicativo configurado, o item some.

Detalhes:
- **Abrir com**: submenu do libfm (apps reais por MIME + "Outro aplicativo…"); na referência é diálogo "Abrir com…" em txt/zip e submenu em jpg/mp3 — mantido submenu nos dois casos. Posição: fim do grupo 1; no zip fica ao lado de "Extrair Tudo…"; em imagens fica em grupo próprio; some em seleção de tipos mistos.
- **Extrair Tudo…** = "Extract to…" do arquivador do libfm (`Fm::Archiver`, ex.: file-roller), rótulo reconhecido pelo texto de origem ou traduzido (`libfmTexts`); **Extrair aqui** = "Extract Here" (sem par no Windows, mantido logo depois). Sem arquivador configurado, o libfm não os cria (o teste de zip então pula o par).
- **Comprimir** (libfm) virou **Enviar para ▸ Pasta compactada** (como no Windows), usando o mesmo arquivador; se o arquivador não cria arquivos, a entrada do libfm continua nos extras.
- Seleções mistas: o menu clássico cria "Abrir em nova janela", "Fixar" e "Abrir no Terminal" agindo só nas **pastas** da seleção (`Application::openFolders`, `Fm::Bookmarks`, `openFolderInTerminal`); "nova guia" só para seleção só de pastas.
- Terminal só aparece com comando de terminal configurado (Preferências). Recortar, Copiar, Colar, Excluir, Restaurar, Renomear, Propriedades, Abrir e Abrir com são as próprias `QAction` do libfm (renomeadas e sem ícone, nunca copiadas): comportamento, estados habilitado/desabilitado e confirmações de excluir/lixeira são os do menu atual.
- Para uma seleção de **arquivo** os grupos finais coincidem com o fim da referência; o teste `pixelsMatchTheWindowsReferenceTail` compara essas 201 linhas (y528–728 de `dark-folder-stable.png`) contra o PNG (divisores nas mesmas linhas, bordas, superfície, posição do texto e da seta).
- Extras do libfm (ações personalizadas, Montar/Ejetar, "Confiar"): entre "Copiar como caminho" e "Enviar para" (sem posição na referência).

### Ações reais
- **Fixar/Desafixar no Acesso rápido**: marcadores de pasta do libfm (`Fm::Bookmarks`), os mesmos do painel lateral e do ⋯.
- **Copiar como caminho**: caminho absoluto entre aspas duplas, um por linha (como o Windows; o "Copiar caminho" do ⋯ não usa aspas).
- **Criar atalho**: link simbólico na mesma pasta do item, `<nome> - Atalho`, `… (2)`… sem sobrescrever; desabilitado se a pasta não é gravável; erro em caixa de mensagem.
- **Enviar para ▸** (ordem da referência `dark-folder-hover-sendto.png`, sem email/Bluetooth): **Área de Trabalho (criar atalho)** (cria o link simbólico `<nome> - Atalho` na Área de Trabalho XDG, não copia), **Documentos** (copia, `Fm::FileOperation::copyFiles`, como colar), **Pasta compactada** (arquivador, se cria arquivos), unidades montadas e graváveis em `/media`, `/run/media`, `/mnt`, e por fim os marcadores de pasta locais (extra nossa). Sem destino real, o item é omitido.

### Omitidos (`ExplorerContextMenu::kWindowsOnlyOmitted`; nada é simulado)
Entradas exclusivas do Windows sem função real no Linux, omitidas por decisão do coordenador (o usuário pode reverter depois, item a item):

| Entrada | Onde aparece | Motivo |
|---|---|---|
| Verificar com o Microsoft Defender… | pasta, arquivo, multi | antivírus do Windows |
| Conceder acesso a ▸ (+ "Configurações de compartilhamento avançadas…") | pasta, arquivo, fundo | compartilhamento do Windows |
| Restaurar versões anteriores | pasta, arquivo | VSS |
| Incluir na biblioteca ▸ (Documentos, Imagens, Músicas, Vídeos) | pasta | bibliotecas do Windows |
| Fixar em Iniciar | pasta, arquivo | menu Iniciar |
| Perguntar ao Copilot, Compartilhar | arquivo | serviços do Windows |
| Dispositivo Bluetooth, Destinatário de email (em Enviar para ▸) | submenu | sem equivalente |
| Personalizar esta pasta…, Agrupar por ▸ | fundo | sem equivalente / o modelo não agrupa |
| Editar (verbo), Imprimir | txt, jpg | duplicata de "Editar no editor de texto" / sem comando de impressão seguro e portável (lpr depende de fila de impressão) |
| Editar com Fotos, Editar com o Paint, Edite com o Clipchamp, Perguntar ao Copilot | jpg, mp3, txt | apps do Windows; os apps reais ficam em Abrir com ▸ |
| **Definir como fundo da área de trabalho** | jpg | **sem comando real e seguro**: depende do ambiente (gsettings do Cinnamon/GNOME, xfconf…) e mudaria o papel de parede do usuário; registrado aqui por decisão |
| Girar para a direita / esquerda | jpg | reescreveria o arquivo (ImageMagick/exiftran): operação destrutiva, não ligada |
| Adicionar à fila / Tocar (Reprodutor Multimídia) | mp3 | players do Windows; o player real fica em Abrir com ▸ |
| Transmitir para Dispositivo ▸ | jpg, mp3 | DLNA/Miracast do Windows |
| Abrir em nova guia/janela, Fixar no Acesso rápido (para .zip) | zip | o Windows trata .zip como pasta; aqui é arquivo |
| Adicionar aos Favoritos | arquivo | só com persistência real; não existe |
| "Editar no Bloco de Notas" | txt, jpg, mp3, multi | **ligado** como "Editar no editor de texto" (só com aplicativo real); não é omissão |

Sem eles o menu fica menor que o da referência; a geometria por linha é idêntica.

### Funções do Linux sem posição na referência (nada se perde)
Extras do libfm (ações personalizadas, montar/ejetar, "Confiar") ficam entre "Copiar como caminho" e "Enviar para"; "Extrair aqui" logo após "Extrair Tudo…"; "Abrir com ▸" conforme a tabela por tipo. Fundo: "Selecionar tudo" e "Mostrar arquivos ocultos" ficam no grupo onde "Conceder acesso a" aparece na referência.

## Menu de fundo da pasta (referência: `dark-background*.png`, `light-background.png`)
Referência: Exibir ▸ (Ícones extra grandes…, Grandes, Médios, Pequenos, Lista, **Detalhes ●**, Blocos, Conteúdo), Classificar por ▸, Agrupar por ▸, Atualizar | Personalizar esta pasta… | Colar (desabilitado) · Abrir no Terminal | Conceder acesso a ▸ | Novo ▸ (Pasta, Atalho, Imagem de bitmap, Documento…, Pasta compactada…) | Propriedades.
Nossa (real): **Exibir ▸** (os modos reais de Visualizar da janela, exclusivos, ● no atual — `MainWindow::fillContextViewMenu`, as mesmas ações do botão Visualizar; modos indisponíveis não aparecem), **Classificar por ▸** (campos/ordem do libfm), **Atualizar** (`TabPage::reload`) | Colar · Abrir no Terminal | Selecionar tudo · Mostrar arquivos ocultos | extras do libfm | **Novo ▸** (Pasta/arquivo/modelos do libfm) | Propriedades.

## Lacunas conhecidas
- O menu **moderno** continua sendo o atual (lista completa do libfm + linha de ícones); não foi criado o menu curto do Windows 11 com "Mostrar mais opções" (a referência `ctx-modern-folder-kbd.png` não foi implementada: fora do escopo pedido, o padrão não muda).
- Sombra: implementada como janela irmã (ver "Sombra"); só verificada offscreen (geometria/alpha). Em X11 **sem compositor** o menu fica opaco, de cantos retos e sem sombra; empilhamento real não foi verificado em servidor X11 (proibido nesta tarefa).
- Menu de arquivo: ordem por tipo copiada da referência (tabela acima). Itens exclusivos do Windows omitidos (`kWindowsOnlyOmitted`), incluindo **Definir como fundo da área de trabalho** (sem comando real e seguro) e Girar/Imprimir. "Abrir com" continua submenu (no Windows txt/zip é diálogo).
- Alinhamento vertical do submenu medido e aplicado (−3/−5); Classificar por assume −5 (UNMEASURED); tempo de abertura: ver UNMEASURED.
- Testes de ações cobrem: criar atalho (symlink), copiar caminho, nova guia, Enviar para Área de Trabalho/Documentos, Exibir muda o modo, Atualizar, Novo ▸ presente, fixar/desafixar, teclado, claro/escuro, persistência da opção. Hover/seta/divisores/cantos: pixels contra os recortes das referências (tolerância 1/canal; 3 para hover e pixels filtrados).
- Testes não exercitam Excluir (iria à Lixeira) nem o editor inline de Renomear: sob QPA offscreen nenhum editor abre nem com o menu moderno (sonda feita durante o desenvolvimento); o teste verifica que "Renomear" é a `QAction` do libfm e está habilitada.
- Fonte do texto no teste de pixels: Selawik/fallback do ambiente, não Segoe UI; por isso o texto é comparado por estrutura (linhas, primeira coluna com tinta, centro vertical), não por pixel.
- A linha da opção divide a linha do botão "Restaurar Padrões" (checkbox em duas linhas) porque a página Geral tem altura fixa de 487 px; ela espreme levemente o grupo Privacidade. A seção Folder11 (outro agente) pode exigir rever esse espaço.
- Não há item marcável no menu ⌄ (`explorerAdvanced`): opcional, e o chevron é de outro agente.
