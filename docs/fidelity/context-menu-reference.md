# Menus de contexto clássicos (estilo Windows 10) — fase 6

Opção: **Opções de Pasta ▸ Geral ▸ "Usar menus de contexto clássicos (estilo Windows 10)"** (chave `Behavior/ClassicContextMenu`, `Settings::classicContextMenu()`, padrão `false`). Desligada, nada muda: o clique direito mostra o menu atual (lista do libfm com a linha de ícones Recortar/Copiar/Renomear/Excluir do Windows 11, `explorerStyleFileMenu`). Ligada, o clique direito abre **direto** o menu clássico. O menu é montado a cada clique, então a opção vale para todas as janelas abertas assim que é aplicada (Aplicar/OK; Cancelar descarta; Restaurar Padrões desmarca e só vale ao aplicar).

Código: `pcmanfm/explorercontextmenu.{h,cpp}` (layout e estilo), ganchos mínimos em `View::prepareFileMenu/prepareFolderMenu`, linha da opção em `ExplorerFolderOptions::buildContextMenuStyleRow()`. Testes: `tests/ctxmenu/tst_ctxmenu.cpp` (`explorer-ctxmenu`).

## Referência medida

`.state/p5/props-20261121/ctx-classic-folder.png` (VM, escuro, pt-BR, 96 dpi, 1×; local, não distribuída). Caixa externa x356–661, y299–775 → **306 × 477 px**.

| Medida | Valor |
|---|---|
| Superfície / borda 1 px / divisores | `#2c2c2c` / `#3e3e3e` / `#3e3e3e` |
| Cantos | raio ≈ 4 px |
| Margem entre borda e primeira/última linha | 4 px |
| Passo de linha | 24 px |
| Divisor | 7 px: 3 + linha de 1 px + 3; a linha começa 4 px dentro da borda (offsets 5…300 de 306) |
| Texto | começa 36 px dentro da borda (x393 − 356 = 37 de borda externa) |
| Ícone (só Terminal e Defender) | 16 px, 10 px dentro da borda |
| Seta de submenu | chevron 5 × 7 px, tinta em x286–290 (≈ 15 px da borda direita), centrado na linha |
| Negrito | só "Abrir" |
| Rótulos | sem atalho de teclado e sem sublinhado de mnemônico |

Tema claro: **sem captura de referência**; mesma geometria com os tokens claros existentes (`menuBg`, `menuBorder`, `menuSep`, `menuHover`, `text`). Escuro: valores medidos acima no lugar dos tokens escuros (que o projeto marca como não medidos: `#2b2b2b/#454545/#3d3d3d`); realce de hover/desabilitado seguem os tokens (não aparecem na captura).

O estilo é um QSS **só da instância** (`QMenu#explorerClassicMenu` + submenus); nenhum stylesheet global muda (teste `modernStaysWhenOffAndStylingIsScoped`). A largura mínima é 306 px (a do Windows é ditada pelo item mais largo, "Verificar com o Microsoft Defender…", que não existe aqui). Os sublinhados de mnemônico só aparecem depois da primeira tecla pressionada no menu; os mnemônicos funcionam sempre.

## Ordem do menu de arquivo/pasta selecionados

Grupos separados por divisor; grupos vazios somem.

1. **Abrir** (negrito) · Abrir em nova guia* · Abrir em nova janela* · Fixar no Acesso rápido* (vira "Desafixar do Acesso rápido" se já fixada) · Abrir no Terminal* · Abrir com ▸ (libfm; posição razoável: fim do grupo)
2. Copiar como caminho
3. *extras do libfm*: ações personalizadas, Montar/Desmontar/Ejetar, Extrair…/Extrair aqui/Comprimir (arquivador), "Confiar" — mantidos, sem rótulo traduzido pelo app, entre "Copiar como caminho" e "Enviar para"
4. Enviar para ▸ · Novo ▸ (libfm "Create New")
5. Recortar · Copiar · Colar (só pasta, quando permitido)
6. Restaurar (só Lixeira) · Criar atalho · Excluir · Renomear
7. Propriedades

\* só para pastas (nova guia/janela/fixar/terminal). Terminal só aparece com comando de terminal configurado (Preferências). Recortar, Copiar, Colar, Excluir, Restaurar, Renomear, Propriedades, Abrir e Abrir com são as próprias `QAction` do libfm (renomeadas e sem ícone, nunca copiadas): comportamento, estados habilitado/desabilitado e confirmações de excluir/lixeira são os do menu atual. Para uma seleção de **arquivo** os grupos 4–7 coincidem com o fim da referência ([Enviar para] [Recortar Copiar] [Criar atalho Excluir Renomear] [Propriedades]); o teste `pixelsMatchTheWindowsReferenceTail` compara essas 198 linhas contra o PNG (divisores nas mesmas linhas, bordas, superfície, posição do texto e da seta).

### Ações reais
- **Fixar/Desafixar no Acesso rápido**: marcadores de pasta do libfm (`Fm::Bookmarks`), os mesmos do painel lateral e do ⋯.
- **Copiar como caminho**: caminho absoluto entre aspas duplas, um por linha (como o Windows; o "Copiar caminho" do ⋯ não usa aspas).
- **Criar atalho**: link simbólico na mesma pasta do item, `<nome> - Atalho`, `… (2)`… sem sobrescrever; desabilitado se a pasta não é gravável; erro em caixa de mensagem.
- **Enviar para ▸**: copia (`Fm::FileOperation::copyFiles`, como colar) para Área de Trabalho e Documentos do XDG (se existirem) e para os marcadores de pasta locais. Sem destino real, o item é omitido.

### Omitidos (não existem no Linux; nada é simulado)
Verificar com o Microsoft Defender…, Conceder acesso a ▸, Restaurar versões anteriores, Incluir na biblioteca ▸, Fixar em Iniciar. Sem eles o menu fica menor que o da referência (grupos 1 e 2 diferem); a geometria por linha é idêntica.

## Menu de fundo da pasta (sem referência medida)
Mesma estética e geometria. Ordem: Classificar por ▸ · Mostrar arquivos ocultos (marcável) · Selecionar tudo | Colar | Abrir no Terminal | extras do libfm | Novo ▸ | Propriedades. Não há captura do menu clássico de fundo; a ordem acima é a melhor aproximação com itens reais (Exibir, Agrupar por, Atualizar, Personalizar e Colar atalho do Windows não têm equivalente ligado a uma ação existente aqui).

## Lacunas conhecidas
- O menu **moderno** continua sendo o atual (lista completa do libfm + linha de ícones); não foi criado o menu curto do Windows 11 com "Mostrar mais opções" (a referência `ctx-modern-folder-kbd.png` não foi implementada: fora do escopo pedido, o padrão não muda).
- Sem captura de referência no tema claro nem de menu de arquivo (só de pasta) nem do fundo.
- Testes não exercitam Excluir (iria à Lixeira) nem o editor inline de Renomear: sob QPA offscreen nenhum editor abre nem com o menu moderno (sonda feita durante o desenvolvimento); o teste verifica que "Renomear" é a `QAction` do libfm e está habilitada.
- Fonte do texto no teste de pixels: Selawik/fallback do ambiente, não Segoe UI; por isso o texto é comparado por estrutura (linhas, primeira coluna com tinta, centro vertical), não por pixel.
- A linha da opção divide a linha do botão "Restaurar Padrões" (checkbox em duas linhas) porque a página Geral tem altura fixa de 487 px; ela espreme levemente o grupo Privacidade. A seção Folder11 (outro agente) pode exigir rever esse espaço.
- Não há item marcável no menu ⌄ (`explorerAdvanced`): opcional, e o chevron é de outro agente.
