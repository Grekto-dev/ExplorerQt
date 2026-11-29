# Arrastar e soltar (onda 26)

Referência: Windows 11 pt-BR 26H2 (build 26300.9711), 1440x900, 96 DPI, claro e escuro. Medido na VM por quadros: um laço no guest
(SendInput + BitBlt com CAPTUREBLT) grava a região só quando ela muda, com carimbo de tempo de Stopwatch; a resolução temporal real
é ~47–60 ms por quadro com a região de 900x600 (22–26 ms com 300x200). Tudo o que está marcado **NÃO MEDIDO** ou **INFERIDO** abaixo
é escolha do app, não do Windows. As capturas ficam fora do git (`.state/p8/w26-ref/dnd`, MANIFEST com sha256).

## Medido (tabela implementável)

| Item | Valor medido |
|---|---|
| Imagem de arrasto | cartão **100x100 px**, fundo **#FFFFFF opaco** (também no tema escuro), ícone grande (pasta/arquivo) centrado; hotspot: o ponteiro fica a **50 px da esquerda e 91 px do topo** do cartão (cartão em x = ponteiro−50..ponteiro+49, y = ponteiro−91..ponteiro+8) |
| Vários itens | arte de **3 folhas empilhadas** + emblema de contagem: quadrado **15x15 px** `#0074CC`, dígitos brancos, centrado no cartão (a 42 px da esquerda e do topo do cartão). Igual no claro e no escuro. Máximo de dígitos: NÃO MEDIDO |
| Rótulo de dica | caixa em **ponteiro+(11, 13)**, altura **20 px**, largura = texto + 33 px; fundo **#F9F9F9**, borda 1 px **#E5E5E5**, cantos ≈4 px (os mesmos no claro e no escuro); glifo 12 px a 3 px da borda esquerda, texto começa a 20 px da borda (glifo→texto 6 px) e termina a 7 px da borda direita; texto Segoe UI 9 pt, cor escura (núcleo `#1B1B1B`; INFERIDO sólido `#1B1B1B`) |
| Textos exatos | `Mover para %1` (glifo seta →), `Copiar para %1` (glifo +), `Criar link em %1` (glifo seta ↗), `%1` = nome da pasta/unidade (ex.: `dirA`, `Documentos`, `Área de Trabalho`, `W26VOL (V:)`) |
| Aparição do rótulo | no 1º quadro após o ponteiro entrar no alvo válido (≤47 ms) e some no 1º quadro após soltar/Esc (≤70 ms); **sem fade medível** |
| Sem rótulo | sobre espaço vazio da lista, sobre o próprio item arrastado e sobre a própria pasta (pasta dentro dela mesma): nenhum rótulo, o cartão segue o ponteiro; sobre um arquivo (não pasta): nenhum rótulo |
| Rótulo vermelho | sobre o título "Acesso rápido"/Início com arquivo: o mesmo rótulo com glifo ⃠ e texto **#CC0000** (`Fixar no Acesso rápido`). O app NÃO implementa (fixar pastas por arrasto está fora do pedido) |
| Cursor | o cursor do sistema **fica a seta comum** o tempo todo (GetCursorInfo 65539); o sinal vive só no glifo do rótulo. Na barra lateral, antes do arrasto, é a mão (65567); depois de soltar na lateral aparece 65561 (seta+ampulheta) por instantes |
| Ação padrão | mesma unidade = **Mover**; outra unidade = **Copiar** (medido C:→V:). **Ctrl = Copiar**, **Shift = Mover**, **Alt = Criar link**. Ctrl+Shift = link (INFERIDO, o quadro foi medido mas só o texto dos outros 4 foi lido) |
| Botão direito | ao soltar abre o menu (medido em w8-ref/M-F): `Copiar aqui`, **`Mover para cá`** (negrito, padrão), `Criar atalhos aqui`, separador, `Cancelar`; entre unidades o padrão em negrito é `Copiar para cá` (medido agora só o rótulo `Copiar para W26VOL (V:)` com o botão esquerdo) |
| Destaque do alvo (lista, escuro) | linha da pasta: fundo **#626262** + borda 1 px **#60CDFF** (a cor de destaque), mesma linha de 24 px da placa de hover (#4D4D4D); ao soltar/Esc volta à placa de hover (#4D4D4D) em ≤22 ms |
| Destaque do alvo (lista, claro) | fundo **#CCE8FF** + borda 1 px **#0078D4** |
| Destaque do alvo (barra lateral, escuro) | nó: fundo **#626262** + borda 1 px **#60CDFF**, 32 px de altura, a partir de x=10; claro: INFERIDO igual à lista (#CCE8FF / #0078D4) |
| Spring-loaded | só na **barra lateral**: o nó (unidade `W26VOL (V:)`) **expandiu com ≈1,0 s** de ponteiro parado (≤1,05 s medido: a mudança entrou no quadro de 3005 ms, ponteiro chegou em 1953 ms). Na lista, 5 s sobre uma pasta (e 3,5 s sobre a aba, 6 s sobre `Windows (C:)` sem filhos visíveis) **não** abriram a pasta nem trocaram de aba |
| Auto-rolagem (lista, Detalhes) | desce com o ponteiro a ≥792 px (borda inferior da lista ≈803 px; a 786 não rola): **1 passo de 28 px a cada ≈280 ms** (270–295 ms medido), 1º passo 110–480 ms depois de entrar na zona; sobe a ≤166 px, passos de 28 px, mesmo ritmo. **Sem aceleração** de 792 a 826 px. Largura da zona: INFERIDO 11 px (DD_DEFSCROLLINSET) |
| Auto-rolagem (barra lateral) | passos de **32 px (1 linha) a cada ≈270 ms** (70–140 ms até o 1º), nos dois sentidos, sem aceleração; zona 11 px INFERIDO |
| Soltar | cartão e rótulo somem em ≤70 ms, **sem animação de voo** nem fade medível; linha de destaque volta à de hover em ≤22 ms; a lista atualiza ≈210 ms depois (o item movido some de uma vez, sem deslizar: um único estado intermediário em 47 ms) |
| Esc/soltar fora | o cartão some em ≤26 ms (Esc) / ≤70 ms (soltar), sem voltar voando; nada é copiado/movido |
| Sobre o espaço vazio / o item / a própria pasta | nada acontece (nenhum arquivo mudou de lugar nos testes a4/a5/a6) |
| Aba / breadcrumb | arrastar sobre a aba por 3,5 s: nenhum rótulo e nada abre (a aba não é alvo de soltar medido); breadcrumb: o cartão cobre a trilha e nenhum rótulo apareceu: **NÃO MEDIDO** |
| Pasta dentro dela mesma / descendente | a própria pasta: sem rótulo e sem ação (medido); descendente: NÃO MEDIDO (o app recusa também, por segurança) |
| Progresso de cópia | o diálogo de transferência já medido em outras ondas; arquivos pequenos (medidos aqui) terminam sem diálogo visível |

## O que o Qt/X11 permite e o limite

- `QDrag::setPixmap/setHotSpot` aceita o cartão 100x100 com a contagem desenhada (DPR do dispositivo). O cartão é um pixmap opaco, então o
  Wayland não o altera.
- O rótulo segue o ponteiro como janela de nível superior sem moldura (`Qt::ToolTip | FramelessWindowHint | WindowTransparentForInput`,
  tradução de texto simples) posicionada a cada `QDragMoveEvent` no destino. Em Wayland o compositor decide o desenho do arrasto e uma
  janela posicionada pelo cliente pode ser ignorada: lá o rótulo pode não seguir o cursor (limite documentado, o cartão continua).
- O cursor é uma seta comum em todas as ações (`QDrag::setDragCursor` com a mesma seta para Move/Copy/Link) e a de proibido só para Ignore.

## Segurança

Nada solto é executado; URIs de fora (`file://host/...`, sem esquema, relativos) são ignorados salvo `file:///` ou caminho local absoluto sem `..`
inconsistente; o destino é validado (pasta nela mesma/descendente é recusada, com a mensagem `Não é possível mover ou copiar a pasta para dentro dela mesma` (texto INFERIDO: não foi medido no Windows));
nomes hostis passam por `explorerSafeText` e o rótulo é texto simples. A decisão mover/copiar usa a tabela de montagens em cache
(`MountTable`) com os caminhos **resolvidos** (links seguidos, nunca para dentro de um lugar remoto) e só com a tabela **mais nova que 2 s**;
sem tabela, com tabela velha ou com destino remoto: **copiar** (ver «Revisão da onda 26» abaixo).

## Como o app reproduz (pcmanfm/explorerdragdrop.{h,cpp}, view.cpp, explorerstyle_nav.cpp; testes em tests/dnd)

| Parte | Implementação |
|---|---|
| Ação padrão | `planDrop()`: mesma montagem = mover, outra/desconhecida/remota/destino não local = copiar; Ctrl copiar, Shift mover, Alt ou Ctrl+Shift criar link; cai para Mover→Copiar→Link conforme o que a origem permite. A montagem vem de `CrumbIO::realPlaceOfCached` (caminho canônico + tabela de montagens com menos de 2 s; sem tabela / velha = copiar) |
| Imagem de arrasto | `DragOverlay`: janela sem moldura, sem foco e transparente à entrada, com o cartão 100x100 e o rótulo, que segue o ponteiro (temporizador de 16 ms + cada evento de arrasto). A janela de imagem do próprio Qt (`QShapedPixmapWindow`) fica com máscara 1x1. O pixel do ponteiro (3x3) fica fora da forma: no X11 o alvo do XDND é a janela sob o ponteiro (verificado com um arrasto real num Xephyr privado: sem isso o soltar não chegava) |
| Rótulo | texto simples desenhado com `drawText`, nome passado por `explorerSafeText`; cores fixas (#F9F9F9/#E5E5E5/#1B1B1B), iguais no claro e no escuro (como medido); contraste tinta/fundo ≥ 4,5:1 (testado) |
| Cursor | `QDrag::setDragCursor` com a seta comum para Mover/Copiar/Link (o sinal está só no rótulo) |
| Destaque | token `dropFill`/`dropBorder` (lista: `paintRowPill`, propriedade `explorerDropRow`; barra lateral: `explorerNavDrop` no delegado) |
| Spring-loaded | só na barra lateral: `HoverDwell` 1000 ms expande o nó com filhos |
| Auto-rolagem | `AutoScroller`: zona de 11 px, 1 linha a cada 270 ms (1º passo em 150 ms), sem aceleração, nas duas listas |
| Soltar / Esc | nada anima: rótulo, cartão e destaque somem no mesmo quadro (medido: ≤70 ms, sem voo, sem fade); por isso não há `QPropertyAnimation` nem dependência da preferência de animações |
| Recusas | pasta nela mesma/descendente (também por **caminho real**: um link para ela ou para algo dentro dela): aceita o arrasto de propósito (só um arrasto aceito recebe o Drop), sem rótulo nem destaque, e ao soltar mostra a caixa e não faz nada; URL de fora (host ≠ vazio/localhost, sem esquema, http, `recent:`, esquema desconhecido, `/`, NUL, query) recusa a entrada |
| Lixeira, rede, celular | `trash:///`, `smb:`, `sftp:`, `ftp:`, `mtp:`, `gphoto2:`, `afp:`, `nfs:`, `dav:`, `davs:`, `google-drive:`, `onedrive:` soltos com o botão esquerdo numa pasta local: **copiar** (Shift move; Alt/link não se aplica), **menos a Lixeira, que move** (o libfm move de `trash:///` por desenho: copia e só apaga o item depois da cópia, o «restaurar noutro lugar» do Explorer; conferido com `gio move trash:///x pasta/` num barramento privado: o arquivo chega e o item some da Lixeira). Os URLs vão como estão para o trabalho de arquivos (`performUrls`) |
| Botão direito / outros | o que não é arrasto com o botão esquerdo continua no menu de soltar de antes (`Copiar aqui / Mover aqui / Criar atalhos aqui`) |

Limites e INFERIDO: Wayland não deixa o cliente esconder a imagem de arrasto do compositor (o cartão e o rótulo próprios aparecem, mas a imagem do compositor continua); a miniatura do cartão é o ícone do tema, não a miniatura de página do Windows; o contorno do cartão no escuro; o hotspot `(0,0)` das setas de cursor; a largura da zona de auto-rolagem; a aba e o breadcrumb não são alvos (não medido no Windows).

## Revisão independente da onda 26 (w28-fix)

| Achado | O que mudou |
|---|---|
| DND-1 (alta) | `localPathsOf` deduplicava com `QStringList::contains` (O(n²): 50 000 URLs = 35 s por movimento). Agora `classifyDrop()` usa `QSet` (ordem preservada, linear) e guarda o resultado **por `QMimeData`** (enquanto os URLs forem os mesmos): cada `DragMove` seguinte só compara a lista; `planDrop` decide por **pasta de origem**, não por arquivo. Medido (50 000 URLs de ~60 caracteres, build Debug sob carga): 1ª análise ≈ 60–90 ms, depois ≈ 8 ms, plano ≈ 20 ms; o teste limita cada evento a 100 ms |
| DND-2 (alta) | A recusa de tudo que não fosse `file://` quebrou arrastar da Lixeira / rede / celular para uma pasta local. Voltou, com lista de esquemas (linha «Lixeira, rede, celular» acima); `recent:`, `http:`, esquemas desconhecidos, `file://outro-host`, relativos, NUL e query seguem recusados. Vale na lista e na barra lateral |
| DND-3 (média) | A tabela de montagens vale **2 s** para decidir (10 s para o resto): mais velha, o arrasto **copia** e a tabela é relida numa thread curta (o arrasto em si a renova: `Session::begin` e cada movimento). Os caminhos são resolvidos (`realpath` passo a passo, parando antes da primeira E/S num lugar remoto: nunca rede na GUI) antes de achar a montagem: destino que é link para outra unidade, ou pasta de origem alcançada por um link, **copia**. Não é olhado o próprio item arrastado quando ele mesmo é um ponto de montagem (a decisão é pela pasta onde ele está) |
| DND-4 (média) | A recusa «dentro dela mesma» olha também os **caminhos reais** (a origem é a pasta onde está + o nome: um link arrastado é folha); um link para a pasta de origem, ou para uma subpasta dela, é recusado; um link para a pasta onde a origem já está é «já está aqui». Sem tabela nova, só vale o texto (sem E/S) |
| DND-5 (média) | O Windows **não confirma** soltar com o botão esquerdo na barra lateral (medido: rótulo e ação direta; a lista de antes era do menu do botão direito): mantido. Teste novo `aPlainLeftDragOnAPlaceReallyMovesCopiesAndLinksTheFiles` faz mover, copiar e criar link **de verdade** (arquivos num `QTemporaryDir`, trabalhos reais do libfm, esperando o fim); Ctrl+Z de arrastar não foi verificado |

