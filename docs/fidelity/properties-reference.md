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

## Medidas (px, 96 dpi) — referência × nossa captura

| Elemento | Referência (medida nos PNGs) | Nossa (teste `measuredGeometry`) |
|---|---|---|
| Janela (pasta, 2–5 abas em 2 fileiras) | 363×498 (x 404..766, y 297..794, borda 1 px #3b3b3b/#4a4a4a) | 363×498 |
| Janela (arquivo, 5 abas em 1 fileira) | ≈405×508 (x 402..806) — mais larga só para caber as 5 abas | 363×498 (3 abas cabem; ver diferenças) |
| Barra de título | 30 px (#f0f4f9), ícone 16, X de 46 px | 30 px, ícone 16, X 46×30 (hover #c42b1c) |
| Faixa de abas | fileira 18 px (borda #e5e5e5, inativa #f3f3f3); x 7..353 | fileira 18 px, mesmas cores, x 7..353 |
| Página | #f9f9f9, borda #e5e5e5, termina em y=460 | idem |
| Botões | caixa 75×23 com retângulo desenhado 73×21 (borda #d0d0d0; OK contorno #0078d4) | widget 75×23 com `margin:1px` ⇒ 73×21; OK é `default` com contorno #0078d4 |
| Posição dos botões | y 469..489; x 119/200/281 (passo 81) | y 468 (+margem 1); x 119/200/281 |
| Campo de nome | 244×23, x 88, borda inferior mais escura (#838383) | 244×23, mesma borda |
| Separadores | filete 1 px #d5d5d5, x 15..330 | idem |
| Rótulos / valores | rótulo x 15 (largura ~70, “Tamanho em disco:” quebra em 2 linhas), valor x 87 | idem (QLabel com quebra) |
| Fonte | Segoe UI 9 pt (12 px) | fonte do app (Selawik 9 pt) forçada a 12 px |
| Aplicar | desabilitado até haver alteração | idem (testado) |

Valores 1× adicionais (pt-BR): `64,0 KB (65.536 bytes)`, `0 bytes`, `sábado, 14 de novembro de 2026, 16:35:01`
(testes `formatSizePtBr`, `formatDatePtBr`). Tamanho usa 3 algarismos significativos truncados como o Explorer
(`2047 → 1,99 KB`). `defaultLocale()` usa a locale do sistema; se for `C`/inglês usa pt-BR porque a UI é em português.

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
  Pasta pergunta (“Confirmar Alterações de Atributos”) entre só a pasta ou recursivo (symlinks ignorados); cancelar não altera nada.
  Multisseleção com mistura mostra estado parcial (tri-state real).
* **Oculto**: desabilitado com dica (no Linux é o nome iniciar com ponto; o app não tem função de ocultar por `.hidden`), só espelha o estado.
* **Avançados…**: **omitido** — não há atributo avançado real (compactar/criptografar/indexar do NTFS não existem; `chattr` exige root).
* **Vários itens**: nome = lista, “Todos de tipo X”/“Vários tipos”, “Todos em <pasta>”/“Vários locais”, soma recursiva de tamanho e “Contém”.

## Diferenças conhecidas / lacunas

* Sombra e sombra/blur da janela dependem do compositor (Qt sem decoração própria; borda 1 px desenhada). Não verificado em X11 real com compositor.
* Janela de arquivo é 363×498 (referência 405×508 por causa das 5 abas em uma fileira).
* “Pasta: Somente leitura (arquivos da pasta)” tri-state da referência é semântica NTFS; aqui o rótulo é “Somente leitura” e mostra o bit real da pasta.
* Segurança: sem “Avançadas…”, sem lista dinâmica de ACL; **chown não implementado** (só root poderia, fora do escopo seguro). Colunas Permitir/Negar refletem bits ausentes como “Negar”.
* Detalhes: sem filetes sob os títulos de grupo; duração/áudio/vídeo não há lib empacotada ⇒ não exibidos; imagem lê pixels (resolução/profundidade) só até 20 MB, na thread da UI.
* `QMessageBox` de confirmação/erro herda o tema claro do diálogo, mas é o estilo padrão do Qt (não replicado pixel a pixel).
* Dimensões e cores medidas apenas do tema claro/96 dpi; nenhuma medição em outros dpi.
* Não foi feita comparação numérica de pixel (SSIM); só medidas e comparação visual lado a lado.
