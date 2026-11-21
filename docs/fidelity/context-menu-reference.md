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
| Alinhamento vertical do submenu | topo da caixa = topo da linha-pai −3 (Enviar para) / −5 (Exibir): o Windows alinha a caixa ao pai com ajuste não uniforme | alinhamento padrão do Qt (1ª linha do filho com a linha-pai); **diferença de ≤ 2 px não reproduzida** |
| Menus abrem para cima por falta de espaço | sim (arquivos: `dark-file-*.png`) | lógica padrão do `QMenu::popup` (vira para cima/esquerda quando não cabe) |
| Teclas, Esc, mnemônicos | — | setas, Esc, mnemônicos (sublinhado só após a 1ª tecla) |

### Sombra (medida, NÃO implementada)
Diff contra `window-dark.png`: abaixo da caixa a luminância cai ≈ 10% na 1ª linha e decai em ≈ 18 px (tipo gaussiana, deslocada para baixo); nos lados ≈ 3% a 6–8 px (esquerda/direita). Desenhar isso exige margem transparente em volta do popup, o que desloca o ponto de ancoragem escolhido pelo `QMenu::popup` (e a decisão de abrir para cima). Não implementado nesta rodada; sem sombra o contorno é a borda de 1 px. Offscreen não permite verificar composição real.

### Fonte
Segoe UI Variable 9 pt (12 px) no Windows; aqui Selawik (aproximada) — registrado; por isso os testes de pixel comparam geometria/cores/divisores/seta e a estrutura das linhas de texto, não o texto.

### UNMEASURED (as capturas não permitem)
- **Tempo de abertura/fechamento do submenu** (atraso de hover): capturas estáticas; usamos o atraso padrão do Qt (`SH_Menu_SubMenuPopupDelay`) e abertura imediata por → / Enter.
- Cor de **pressionado** (item sob clique): não capturado; igual ao hover.
- Largura do fundo e dos submenus dependentes de texto (fonte diferente).
- Animação de abertura (fade/slide) do Windows.
- Sombra do submenu (ver acima) e ícones coloridos de apps (Copilot, Fotos, Clipchamp).

## Ordem do menu de arquivo/pasta selecionados

Grupos separados por divisor; grupos vazios somem.

1. **Abrir** (negrito) · Abrir em nova guia* · Abrir em nova janela* · Fixar no Acesso rápido* (vira "Desafixar do Acesso rápido" se já fixada) · Abrir no Terminal* · Abrir com ▸ (libfm; posição razoável: fim do grupo)
2. Copiar como caminho
3. *extras do libfm*: ações personalizadas, Montar/Desmontar/Ejetar, Extrair…/Extrair aqui/Comprimir (arquivador), "Confiar" — mantidos, sem rótulo traduzido pelo app, entre "Copiar como caminho" e "Enviar para"
4. Enviar para ▸ · Novo ▸ (libfm "Create New")
5. Recortar · Copiar · Colar (só pasta, quando permitido)
6. Restaurar (só Lixeira) · Criar atalho · Excluir · Renomear
7. Propriedades

\* só para pastas (nova guia/janela/fixar/terminal). Terminal só aparece com comando de terminal configurado (Preferências). Recortar, Copiar, Colar, Excluir, Restaurar, Renomear, Propriedades, Abrir e Abrir com são as próprias `QAction` do libfm (renomeadas e sem ícone, nunca copiadas): comportamento, estados habilitado/desabilitado e confirmações de excluir/lixeira são os do menu atual. Para uma seleção de **arquivo** os grupos 4–7 coincidem com o fim da referência ([Enviar para] [Recortar Copiar] [Criar atalho Excluir Renomear] [Propriedades]); o teste `pixelsMatchTheWindowsReferenceTail` compara essas 201 linhas (y528–728 de `dark-folder-stable.png`) contra o PNG (divisores nas mesmas linhas, bordas, superfície, posição do texto e da seta).

### Ações reais
- **Fixar/Desafixar no Acesso rápido**: marcadores de pasta do libfm (`Fm::Bookmarks`), os mesmos do painel lateral e do ⋯.
- **Copiar como caminho**: caminho absoluto entre aspas duplas, um por linha (como o Windows; o "Copiar caminho" do ⋯ não usa aspas).
- **Criar atalho**: link simbólico na mesma pasta do item, `<nome> - Atalho`, `… (2)`… sem sobrescrever; desabilitado se a pasta não é gravável; erro em caixa de mensagem.
- **Enviar para ▸**: copia (`Fm::FileOperation::copyFiles`, como colar) para Área de Trabalho e Documentos do XDG (se existirem) e para os marcadores de pasta locais. Sem destino real, o item é omitido.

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
| Editar, Imprimir, Editar com Fotos/Paint/Clipchamp, Reproduzir/Adicionar à fila, Girar, Definir como fundo da área de trabalho | arquivos por tipo | verbos de associação do Windows (os reais ficam em "Abrir com ▸") |
| Adicionar aos Favoritos | arquivo | só com persistência real; não existe |
| "Editar no Bloco de Notas" | txt | só se houver editor real; não ligado |

Sem eles o menu fica menor que o da referência; a geometria por linha é idêntica.

### Funções do Linux sem posição na referência (nada se perde)
Extras do libfm (arquivador: Extrair…/Extrair aqui/Comprimir, montar/ejetar, ações personalizadas) ficam entre "Copiar como caminho" e "Enviar para" (no zip do Windows, "Extrair Tudo…" fica logo após "Adicionar aos Favoritos"; posição razoável, sem ordem exata). "Abrir com ▸" continua no fim do grupo 1 (a referência tem "Abrir com…" como diálogo no mesmo lugar). Fundo: "Selecionar tudo" e "Mostrar arquivos ocultos" ficam no grupo onde "Conceder acesso a" aparece na referência.

## Menu de fundo da pasta (referência: `dark-background*.png`, `light-background.png`)
Referência: Exibir ▸ (Ícones extra grandes…, Grandes, Médios, Pequenos, Lista, **Detalhes ●**, Blocos, Conteúdo), Classificar por ▸, Agrupar por ▸, Atualizar | Personalizar esta pasta… | Colar (desabilitado) · Abrir no Terminal | Conceder acesso a ▸ | Novo ▸ (Pasta, Atalho, Imagem de bitmap, Documento…, Pasta compactada…) | Propriedades.
Nossa (real): **Exibir ▸** (os modos reais de Visualizar da janela, exclusivos, ● no atual — `MainWindow::fillContextViewMenu`, as mesmas ações do botão Visualizar; modos indisponíveis não aparecem), **Classificar por ▸** (campos/ordem do libfm), **Atualizar** (`TabPage::reload`) | Colar · Abrir no Terminal | Selecionar tudo · Mostrar arquivos ocultos | extras do libfm | **Novo ▸** (Pasta/arquivo/modelos do libfm) | Propriedades.

## Lacunas conhecidas
- O menu **moderno** continua sendo o atual (lista completa do libfm + linha de ícones); não foi criado o menu curto do Windows 11 com "Mostrar mais opções" (a referência `ctx-modern-folder-kbd.png` não foi implementada: fora do escopo pedido, o padrão não muda).
- A sombra do popup não foi reproduzida (ver "Sombra"); o popup translúcido (cantos) depende de compositor no X11 real — sem compositor, os cantos podem aparecer opacos.
- Menu de arquivo: a ordem e os itens dos tipos txt/jpg/mp3/zip dependem de verbos do Windows (omitidos); Abrir com continua submenu (no Windows é diálogo "Abrir com…").
- Alinhamento vertical do submenu (−3 vs −5 px) e tempo de abertura: ver tabela / UNMEASURED.
- Testes de ações cobrem: criar atalho (symlink), copiar caminho, nova guia, Enviar para Área de Trabalho/Documentos, Exibir muda o modo, Atualizar, Novo ▸ presente, fixar/desafixar, teclado, claro/escuro, persistência da opção. Hover/seta/divisores/cantos: pixels contra os recortes das referências (tolerância 1/canal; 3 para hover e pixels filtrados).
- Testes não exercitam Excluir (iria à Lixeira) nem o editor inline de Renomear: sob QPA offscreen nenhum editor abre nem com o menu moderno (sonda feita durante o desenvolvimento); o teste verifica que "Renomear" é a `QAction` do libfm e está habilitada.
- Fonte do texto no teste de pixels: Selawik/fallback do ambiente, não Segoe UI; por isso o texto é comparado por estrutura (linhas, primeira coluna com tinta, centro vertical), não por pixel.
- A linha da opção divide a linha do botão "Restaurar Padrões" (checkbox em duas linhas) porque a página Geral tem altura fixa de 487 px; ela espreme levemente o grupo Privacidade. A seção Folder11 (outro agente) pode exigir rever esse espaço.
- Não há item marcável no menu ⌄ (`explorerAdvanced`): opcional, e o chevron é de outro agente.
