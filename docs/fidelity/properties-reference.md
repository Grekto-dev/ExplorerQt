# Janela Propriedades — referência Windows 11 × implementação

Referência: `.state/p5/props-20261121/` (VM 1440×900, pt-BR, 96 dpi; diálogo Win32 **claro** mesmo com o Explorer escuro).
Implementação: `pcmanfm/explorerproperties.{h,cpp}` (diálogo próprio do app, sem fork do libfm-qt).
Capturas offscreen nossas (Qt 6.8.3, `QT_FONT_DPI=96`): `docs/fidelity/properties/ours-*.png`, geradas por
`PROPS_CAPTURE_DIR=<dir> tst_explorerproperties` (slot `captureAll`); lado a lado com `tests/properties/compare_reference.py`.

## Como foi interceptado (sem fork profundo)

| Ponto de entrada | Antes | Agora |
|---|---|---|
| Alt+Enter (`QShortcut` da janela) e `actionFileProperties` | `Fm::FilePropsDialog::showForFiles` | `showExplorerProperties(files, this)` (mainwindow.cpp) |
| Menu … → Propriedades (explorerchrome) | chamava `on_actionFileProperties/FolderProperties_triggered` | idem (sem mudança em explorerchrome) → novo diálogo |
| Botão direito em item (`Fm::FileMenu`) | `FileMenu::onFilePropertiesTriggered` (inline no libfm) | `View::prepareFileMenu` chama `explorerInterceptProperties(menu)`: `disconnect(propertiesAction, triggered, menu)` + conecta ao novo diálogo |
| Botão direito no fundo (`Fm::FolderMenu`) | `FolderMenu::onPropertiesActionTriggered` | `View::prepareFolderMenu` → `explorerInterceptProperties(menu, folderInfo)` |
| Menu de contexto da árvore lateral | `FileMenu` | `sidePane.prepareFileMenu` (mainwindow.cpp) → mesmo intercept |
| D-Bus `ShowItemProperties` | `FilePropsDialog::showForFile` | `showExplorerProperties` (application.cpp) |

`Fm::FilePropsDialog` não é mais instanciado por nenhum ponto do app (teste `legacyDialogs()==0`).
Se o agente de `explorercontextmenu` criar ações próprias, elas devem chamar `showExplorerProperties`.

## Janela avulsa e cantos arredondados (fase 8, item 8)

### Diagnóstico do que existia (Xephyr privado + metacity e Muffin, `tests/props_window_x11.py`, app real com HOME privado)
`QDialog(parent = MainWindow, Qt::Dialog | Qt::FramelessWindowHint)`, sem translucidez, borda de 1 px quadrada, título desenhado por dentro. O gerenciador via:
`WM_TRANSIENT_FOR` = janela do app, `_NET_WM_STATE_SKIP_TASKBAR`, `_NET_WM_WINDOW_TYPE_DIALOG`, visual de 24 bits (opaco), cantos quadrados.
Ou seja: uma janela "filha" colada ao app, fora da lista de janelas, sem canto arredondado.

### Decisão e evidência
| Pergunta | Decisão | Evidência |
|---|---|---|
| Quem é o pai? | **nenhum** (`QDialog(nullptr, Qt::Window \| Qt::FramelessWindowHint)`); o app só guarda um `QPointer` do dono para posicionar | X11: sem `WM_TRANSIENT_FOR`, tipo `_NET_WM_WINDOW_TYPE_NORMAL`, sem `SKIP_TASKBAR`, `wm_lists_separately`; teste `standaloneTopLevelWindow` (`parentWidget()==nullptr`, `transientParent()==nullptr`) |
| Decoração do WM ou própria? | **própria** (frameless + barra de título de 30 px desenhada pelo app, arrastada por `startSystemMove`): a referência do Windows é o desenho, não a moldura do Cinnamon; o WM continua dono de mover, Alt+Espaço, Alt+F4 e foco | arrastar pela barra move a janela para fora da área do app (`moved_by_title_drag`, `outside_main_after_drag`); Alt+F4 fecha só a janela de propriedades e não o app (Muffin) |
| Raio | **8 px** a 96 dpi | medido em `.state/p5/props-20261121/props-folder-general.png`: o arco da borda vai de (404,304) a (412,297); teste `roundedCornersTranslucent` (corrida de pixels transparentes → 6…9 px) |
| Cantos com compositor | janela ARGB (`WA_TranslucentBackground`), cantos com antialias, 1 px `#4a4a4a`, sombra própria de 12 px (anéis de 1 px que somem) e `_GTK_FRAME_EXTENTS` = 12 | Muffin em Xephyr com GL (`depth 32`, `_GTK_FRAME_EXTENTS 12,12,12,12`), capturas; testes `roundedCornersTranslucent`, `shadowMarginSurroundsTheFrame` |
| Cantos sem compositor | janela **opaca** com `setMask` de retângulo arredondado (serrilhado, mas sem canto preto); a máscara só existe nesse caso | metacity sem composição (`depth 24`), captura; teste `roundedCornersMaskWithoutCompositor` |
| Como saber se há compositor | **só por prova**: `_NET_WM_CM_S0` com dono (Muffin, Mutter, KWin e picom a tomam; verificado em Xephyr+Muffin, `tests/run_props_window_x11.sh compositor`). O **nome** do WM não prova nada (Mutter/KWin rodam sem composição) e o visual ARGB existe com ou sem compositor, então ambos foram removidos: sem a seleção → máscara (sem cantos pretos). Wayland/offscreen: sempre composto. `EXPLORER_PROPS_CHROME=translucent\|mask\|plain` força o modo | Custo: um WM que compõe sem publicar a seleção ganha cantos serrilhados (máscara) em vez de antialias; é o lado seguro |
| Modal? | **não modal**, várias janelas ao mesmo tempo, cada uma independente; fechar a janela do Explorer não derruba as de Propriedades | `windows_open_after_second_alt_enter = 2`; teste `standaloneTopLevelWindow` |
| Título/ícone | título "Propriedades de X" (`_NET_WM_NAME`) e o ícone do arquivo como ícone da janela (`_NET_WM_ICON`) | `windowTitle`, `windowIconChanged` (teste existente), `_NET_WM_ICON_present` |
| Teclado/acessibilidade | Esc cancela, Enter = OK, setas na faixa de abas, ✕ com `accessibleName` "Fechar", papel `QAccessible::Dialog` com o título como nome | `windowAccessibilityAndKeys`, `escapeCancels` |
| Posição inicial | perto do cursor (como antes), limitada à área disponível da tela onde está o cursor; **a posição do Windows não foi medida** | — |

Consequência de ser avulsa: o processo continua vivo enquanto houver uma janela de Propriedades aberta, mesmo depois de fechar a última janela do Explorer (antes, a janela filha morria junto com o app; SIGTERM ainda fecha tudo).

Não resolvido/declarado: sem sombra em Wayland (o app só desenha a margem em X11 composto); cliques na margem de sombra são engolidos pela janela
transparente (sem região de entrada); a sombra é uma aproximação visual (a do DWM não foi medida); em Alt+F4 sob metacity sem composição, depois de clicar na
barra de título de uma janela em segundo plano o foco não passou para ela (não reproduzido no Muffin); o Windows traz para a frente a janela já aberta do mesmo
item em vez de abrir outra: não implementado (não medido).

## Medidas (px, 96 dpi) — referência × nossa captura

| Elemento | Referência (medida nos PNGs) | Nossa (teste `measuredGeometry`) |
|---|---|---|
| Janela (pasta, 2–5 abas em 2 fileiras) | 363×498 (x 404..766, y 297..794, borda 1 px #3b3b3b/#4a4a4a), raio 8 | 363×498 mínimo, raio 8; cresce para os lados (até +40 %) se a data longa da localidade não couber, e para baixo se as legendas precisarem de mais linhas; com compositor em X11 a janela tem 12 px de margem de sombra em volta desse quadro |
| Janela (arquivo, 5 abas em 1 fileira) | ≈405×508 (x 402..806) — mais larga só para caber as 5 abas | 363×498 (3 abas cabem; ver diferenças) |
| Barra de título | 30 px (#f0f4f9), ícone 16, X de 46 px | 30 px, ícone 16, X 46×30 (hover #c42b1c) |
| Faixa de abas | fileira 18 px (borda #e5e5e5, inativa #f3f3f3); x 7..353 | fileira 18 px, mesmas cores, x 7..353 |
| Página | #f9f9f9, borda #e5e5e5, termina em y=460 | idem |
| Botões | caixa 75×23 com retângulo desenhado 73×21 (borda #d0d0d0; OK contorno #0078d4) | widget 75×23 com `margin:1px` ⇒ 73×21; OK é `default` com contorno #0078d4 |
| Posição dos botões | y 469..489; x 119/200/281 (passo 81) | y 468 (+margem 1); x 119/200/281 |
| Campo de nome | 244×23, x 88, borda inferior mais escura (#838383) | 244×23, mesma borda |
| Separadores | filete 1 px #d5d5d5, x 15..330 | idem |
| Rótulos / valores | rótulo x 15 (largura ~70, “Tamanho em disco:” quebra em 2 linhas), valor x 87 | **diferença declarada (onda 17):** a coluna das legendas tem a largura da legenda INTEIRA mais larga do idioma e da fonte (pt-BR: “Tamanho em disco:” ≈ 109 px ⇒ valores em x ≈ 126), então toda legenda fica em UMA linha em pt-BR/en/en-GB, DPR 1/1,5/2, fonte 100/120/150 % (`tests/cosm/tst_cosmprops.cpp`); a janela cresce o mesmo tanto para os valores manterem os 245 px da referência. Só uma legenda mais larga que 150 px (idiomas sem catálogo) quebra, na palavra mais longa; os valores quebram em quantas linhas precisarem e as linhas de baixo descem; valores longos (caminho) elidem no meio com tooltip |
| Fonte | Segoe UI 9 pt (12 px) | fonte do app, no mínimo 12 px; toda medida do diálogo é multiplicada por `s = pixel da fonte / 12` (fonte do sistema 120/150 % escala a janela inteira) |
| Aplicar | desabilitado até haver alteração | idem (testado) |

Valores 1× adicionais (pt-BR): `64,0 KB (65.536 bytes)`, `0 bytes`, `sábado, 14 de novembro de 2026, 16:35:01`
(testes `formatSizePtBr`, `formatDatePtBr`). Tamanho usa 3 algarismos significativos truncados como o Explorer
(`2047 → 1,99 KB`). `defaultLocale()` usa a locale do sistema; só `C` (nenhum idioma escolhido) usa pt-BR, a língua-fonte. Inglês e demais idiomas mantêm a sua própria (onda 10: antes o inglês caía em pt-BR e a janela mostrava legendas em inglês com data em português). Em inglês a data longa é «Saturday, November 14, 2026, 4:35:01 PM» (data longa da locale, vírgula, hora com segundos e sem fuso; o espaço fino U+202F do CLDR vira espaço comum) e os tamanhos usam o ponto decimal («1.99 KB (2,047 bytes)»; testes `formatsEnUs`, `defaultLocaleKeepsEnglishAndMapsOnlyCToPtBr`).

## Abas

| Referência | Estado | Motivo |
|---|---|---|
| Geral (pasta e arquivo) | **implementada** | funções reais, abaixo |
| Segurança | **implementada como equivalente POSIX** | lista Dono / Grupo / Outros reais; caixa de permissões com Leitura/Gravação/Execução (✓ em *Permitir* se o bit existe, ✓ em *Negar* se ausente); **Editar…** abre diálogo de 9 caixas, pede confirmação e faz `chmod` (nunca atravessa symlink); desabilitado se o usuário não é dono nem root |
| Detalhes (só arquivo) | **implementada** | grupos Descrição / Imagem (só imagens, via `QImageReader`) / Arquivo; campos sem fonte real ficam vazios; sem “Remover Propriedades…” |
| Compartilhamento | omitida | não há equivalente real (SMB/NFS não gerenciados pelo app) |
| Versões Anteriores | omitida | não há snapshots do sistema de arquivos acessíveis |
| Assinaturas Digitais | omitida | não existe no Linux |
| Personalizado | omitida | ícone de pasta por metadado GIO ficou fora do escopo (opcional) |

### Abas com várias fileiras
`TabStrip` implementa a regra Win32 `TCS_MULTILINE`: as abas são distribuídas em fileiras da largura disponível,
a fileira que contém a aba ativa vai para a de baixo (junto da página) e, havendo mais de uma fileira, as abas são
justificadas na largura (`layoutTabRows`, testado com as larguras da referência: Geral+Compartilhamento+Segurança em
baixo, Versões Anteriores+Personalizado em cima, e o inverso ao ativar Versões Anteriores). Com as 2–3 abas reais
(Geral, Segurança, Detalhes) tudo cabe em **uma** fileira, então o diálogo real nunca mostra a rotação — a página
começa 18 px mais acima que a referência de pasta (que tem 2 fileiras) e o conteúdo é posicionado relativo ao topo da
página, não à janela. Essa é a diferença principal de pixel entre as capturas.

## Funções da aba Geral

* **Nome**: campo editável; só renomeia ao **Aplicar/OK** (`renameat2(RENAME_NOREPLACE)`: nunca sobrescreve; `/`, vazio, `.` e `..` recusados;
  erro mantém o diálogo aberto e “Aplicar” ativo). O título passa a “Propriedades de <novo nome>”.
* **Tipo**: pasta → “Pasta de arquivos”; arquivo → descrição do tipo MIME + `(.ext)`.
* **Abre com** (só arquivo único) lê `g_app_info_get_default_for_type`; **Alterar…** lista os apps do tipo
  (`g_app_info_get_all_for_type`) e grava com `g_app_info_set_as_default_for_type` (mimeapps.list). Sem apps ⇒ aviso.
* **Tamanho / Tamanho em disco / Contém**: pasta e multisseleção usam `TreeCounter` (thread própria, cancelável, `lstat`, **não segue symlinks**,
  hard links contados uma vez; “Calculando…” enquanto roda; fechar o diálogo cancela e faz `wait()`). Tamanho em disco = `st_blocks*512`.
* **Datas**: `statx`; *Criado em* só se o sistema de arquivos tem `btime` (senão o campo é omitido); pasta mostra só *Criado em*, como a referência.
* **Atributos**: *Somente leitura* = nenhum bit de escrita (`mode & 0222 == 0`); marcar zera `0222`, desmarcar devolve só `S_IWUSR`.
  Pasta pergunta (“Confirmar Alterações de Atributos”) entre só a pasta ou recursivo (symlinks ignorados, outras montagens não percorridas, trabalhador com progresso/cancelamento/relatório: `properties-attributes-job.md`); cancelar a pergunta não altera nada.
  Multisseleção com mistura mostra estado parcial (tri-state real).
* **Oculto**: desabilitado com dica (no Linux é o nome iniciar com ponto; o app não tem função de ocultar por `.hidden`), só espelha o estado.
* **Avançados…**: **omitido** — não há atributo avançado real (compactar/criptografar/indexar do NTFS não existem; `chattr` exige root).
* **Vários itens**: nome = lista, “Todos de tipo X”/“Vários tipos”, “Todos em <pasta>”/“Vários locais”, soma recursiva de tamanho e “Contém”.

## Tela pequena, fonte grande e ciclo de vida (p8-fix-addr)
* **Limite à área útil**: `setFixedSize` já não pode passar da tela. Largura e altura são limitadas a `availableGeometry` da tela onde a janela abre (menos a margem de sombra; piso 240×260 lógicos). Cada página (Geral/Segurança/Detalhes) vive num `QScrollArea` (`propsPageScroll`): o corpo tem a altura que o conteúdo pede, a área a que a janela deixa, e **rola** em vez de cortar; os botões OK/Cancelar/Aplicar ficam sempre dentro da janela. Sem limite de tela nada rola. `EXPLORER_PROPS_SCREEN=WxH` finge a área útil (diagnóstico/testes). Teste: `windowIsCappedToTheScreenAndThePageScrolls` (fonte 18 px: natural > 600 px; em 700×520 a janela cabe e a página rola até a última linha). Captura: `properties/props-window-nocompositor-compositor-capped.png` (3º painel, tela de 430 px). **Declarado**: a largura capada elide/quebra os valores em vez de crescer; Segurança/Detalhes herdam a rolagem mas só Geral foi exercitada com tela pequena.
* **Processo vivo enquanto houver janela de Propriedades**: `tests/properties/tst_props_lifetime.cpp` (CTest `explorer-props-lifetime-with` / `-control`) roda o laço de eventos real com `quitOnLastWindowClosed` padrão (os `QtTest` o desligam): fecha a última janela do gerenciador com Propriedades aberta → o processo continua; fecha Propriedades → sai sozinho. O `control` (só janela principal) prova que a sonda enxerga uma saída.
* **Verificador X11**: `tests/props_window_x11.py --verify` agora **afirma** (sem `WM_TRANSIENT_FOR`, `_NET_WM_WINDOW_TYPE_NORMAL`, sem `SKIP_TASKBAR`, listada pelo WM, visual 32 bits + `_GTK_FRAME_EXTENTS` com compositor / 24 bits e sem extents sem ele, arrasto pela barra de título para fora da janela do app, duas janelas, Esc fecha só a focada, Alt+F4, app sobrevive). `tests/run_props_window_x11.sh <bin> <none|compositor> <out>` sobe um **Xephyr privado** (número livre ≥ 71, dono conferido por `ss`) com metacity `--no-composite` ou Muffin e mata só os pids que iniciou. CTest **opcional**: `-DEXPLORER_X11_TESTS=ON` → `ctest -L x11` (`props-window-x11-none`, `props-window-x11-compositor`; sem Xephyr/WM/python-xlib sai 77 = pulado). Não entra no CTest padrão. Quirk do banco de teste: no metacity sem composição o clique na barra de título desenhada pelo app não passa o foco à janela restante; o script ativa por EWMH (`_NET_ACTIVE_WINDOW`) e registra `needed_ewmh_activation_for_alt_f4`.

## Diferenças conhecidas / lacunas

* Cantos e sombra: ver a seção "Janela avulsa e cantos arredondados". Verificado em Muffin (GL) e metacity (sem composição) dentro do Xephyr; **não** verificado no Cinnamon real (sessão pessoal intocada).
* Janela de arquivo é 363×498 no mínimo e alarga para a data longa (referência 405×508 por causa das 5 abas em uma fileira).
* “Pasta: Somente leitura (arquivos da pasta)” tri-state da referência é semântica NTFS; aqui o rótulo é “Somente leitura” e mostra o bit real da pasta.
* Segurança: sem “Avançadas…”, sem lista dinâmica de ACL; **chown não implementado** (só root poderia, fora do escopo seguro). Colunas Permitir/Negar refletem bits ausentes como “Negar”.
* Detalhes: datas em formato curto (`ShortFormat`, como o Explorer usa nessa aba; formato **não medido** na referência); sem filetes sob os títulos de grupo; duração/áudio/vídeo não há lib empacotada ⇒ não exibidos; imagem lê pixels (resolução/profundidade) só até 20 MB, na thread da UI.
* `QMessageBox` de confirmação/erro herda o tema claro do diálogo, mas é o estilo padrão do Qt (não replicado pixel a pixel).
* Dimensões e cores medidas apenas do tema claro/96 dpi; em outros dpi/fontes a janela escala (`s`) e o texto é verificado por `tests/textfit` (docs/fidelity/text-fit.md), não comparado com o Windows.
* Não foi feita comparação numérica de pixel (SSIM); só medidas e comparação visual lado a lado.
