# Texto que cabe (fase 8, item 9)

"Nenhum texto pode ficar cortado" é verificado por medição, não por inspeção: `tests/textfit/` abre cada janela que o app alcança, e
`tests/textfit/textfit.h` compara o texto de cada widget com a geometria que ele realmente tem.

## O que é medido

| Widget | Regra (falha se…) |
|---|---|
| `QLabel` (texto simples) | uma linha: largura do texto > largura útil, ou altura da fonte > altura; com `wordWrap`: palavra mais larga que a coluna, ou as linhas quebradas (só a altura de tinta da última linha, sem o entrelinha) > altura do rótulo. Rótulo com *buddy* mede o texto sem o `&` do mnemônico |
| `QLabel` rico (links) | `QTextDocument` com a fonte do rótulo e margem 0, mesma regra |
| `…` no meio de um rótulo | elisão **não declarada** (ver abaixo) |
| `QPushButton` / `QToolButton` | legenda + 4 px > largura; botão de tamanho fixo: legenda + 12 px (6 px de ar de cada lado); botão dimensionado pelo estilo: `sizeHint` > largura real |
| `QCheckBox` / `QRadioButton` | `sizeHint().width()` > largura real (os nossos `ClassicCheck` têm `sizeHint` próprio) |
| `QTabBar` | texto + 10 px > `tabRect`, altura da fonte > aba, aba fora da barra (rolagem/corte) |
| `QGroupBox`, `QComboBox` (não editável), `QLineEdit` somente leitura | título/texto + folga > largura |
| `QHeaderView` | texto + 10 px > seção |
| `QListView`/`QTreeView` (linhas visíveis) | texto > largura da célula menos a margem do estilo (`PM_FocusFrameHMargin`+1 de cada lado) e menos o ícone; com `wordWrap` as linhas quebradas > altura da linha |
| Qualquer um dos acima | o widget é cortado pela geometria de um ancestral (fora do `rect()` do pai), exceto conteúdo de área rolável |
| Widgets que pintam o próprio texto (`TabStrip`, `PermissionView`, `ElidedLabel`) | publicam `TextFitProvider::textFitCells()` (texto + retângulo onde é pintado) e são medidos como os de série |

Fora da medição (declarado): `QLineEdit` editável (rola), `QTextEdit`/`QPlainTextEdit` (rolam), menus.

## Elisão declarada (texto longo legítimo)

Caminhos e nomes de aplicativo podem ser maiores que a coluna. Eles são **elididos no meio** (`…` no meio, nunca no fim) e a elisão
precisa ser declarada, senão a auditoria a trata como corte:

* rótulo: `ElidedLabel` (em `explorerproperties.cpp`): `text()` é o texto inteiro, o tooltip é o texto inteiro, `textFitCells()` entrega
  `fullText`; **Copiar** (menu de contexto ou Ctrl+C no rótulo) coloca o texto **inteiro** na área de transferência;
* item de lista/árvore: `ElideMiddle` na vista + tooltip = texto inteiro + `kTextFitElidableRole` (`pcmanfm/explorertextfit.h`) no item;
  na aba Detalhes, Ctrl+C copia as linhas com os valores inteiros;
* campo somente leitura da seleção múltipla: texto elidido no meio, propriedade `textFitFullText` e tooltip com todos os nomes
  (lacuna: copiar do campo copia o texto elidido; o tooltip tem a lista completa).

## A matriz

`tst_textfit` é um executável; o CTest o roda com **DPR 1 / 1,5 / 2 × fonte 100 / 120 / 150 %** (`QT_SCALE_FACTOR`, `TEXTFIT_FONT_SCALE`
= o que um ajuste de fonte do sistema faz com a fonte do aplicativo): 9 entradas `textfit-dpr<d>-font<f>`. Dentro de cada uma: **7 localidades**
(pt_BR, en_US, es_ES, fr_FR, de_DE, ru_RU, ja_JP, com os `.qm` do app e `qtbase_*.qm` instalados) × **claro/escuro** (paleta do
aplicativo): 8 famílias de janelas × 14 + os 2 testes das regras + `initTestCase`/`cleanupTestCase` = 116 casos por entrada.

Janelas medidas: Propriedades de arquivo `.txt` (nome e caminho longos), arquivo de imagem (aba Detalhes com o grupo Imagem), pasta
(contagem assíncrona concluída) e vários itens, em todas as abas; Permissões (Editar…); Abrir com (Alterar…); Opções de Pasta (3 abas);
Sobre (3 abas); Preferências (todas as páginas); Conectar ao servidor; Atalhos ocultos; avisos padrão (confirmar, escolha recursiva,
erro). As próprias regras têm teste (`auditSeesClippedText` precisa achar 6 defeitos sintéticos, `auditAcceptsFittingText` precisa aceitar
texto que cabe).

### Idiomas
As janelas do app (Propriedades, Opções de Pasta, avisos) têm texto-fonte em português: nas outras 6 localidades elas continuam em
português (o que muda é a data/número, `defaultLocale()` agora parte de `QLocale()`) e as janelas herdadas (Sobre, Preferências, Conectar,
Atalhos) mudam de idioma. "7 idiomas disponíveis" foi interpretado como esse conjunto; não há seletor de idioma no app.

## Causas corrigidas
| Defeito | Causa | Correção |
|---|---|---|
| "Acessado em:" cortado (e "Modificado em:" nos outros idiomas/fontes) | coluna de legenda fixa de 70 px, linha fixa de 16 px; Selawik 12 px mede 72 px | colunas e alturas calculadas do texto (`reflowGeneral`), legendas quebram em linhas conforme o necessário e o resto desce |
| Datas longas cortadas (`segunda-feira, 23 de novembro de 2026, 19:35:28` = 278 px em 245 px) | valor com largura fixa e sem quebra | a janela alarga até +40 % para a data inteira; na aba Detalhes a data é curta (`ShortFormat`) |
| Local / Nome do objeto / "Abre com" cortados na direita | `QLabel` de largura fixa | `ElidedLabel` (elisão no meio, tooltip, cópia completa) |
| Fonte maior ignorada | `propsFont()` fixava `setPixelSize(12)` e toda a geometria era literal | `s = pixel da fonte do app / 12`; toda medida do diálogo é multiplicada por `s` |
| Permissões: "Gravação"/"Execução" cortadas | caixas de 68 px, `sizeHint` 73–74 px | largura da coluna = maior `sizeHint` |
| Abrir com: nome do app e legenda cortados | lista e rótulo de largura fixa, rótulo sem quebra | lista com elisão no meio declarada, legenda com quebra e altura calculada |
| Escolha recursiva: três botões longos lado a lado | `QMessageBox` horizontal, largura = soma | botões empilhados (largura = o maior) |
| Sobre: abas sem texto e fora da barra | `QTabBar::tab { color:transparent; min-width:176px … }` do estilo da janela principal vazava para **todas** as `QTabBar` | regras limitadas a `QTabBar#explorerTabs` |
| Atalhos ocultos: descrições cortadas com "…" (ru/de/fr) | coluna 50/50 com elisão | coluna das teclas com largura fixa, janela alargada até caber a maior descrição (limitada pela tela) |
| Seleção múltipla: lista de nomes cortada | `QLineEdit` somente leitura com texto longo | elisão no meio declarada |
| Onda 5: «Executar» (Segurança) com legenda longa | `ClassicCheck` só desenhava uma linha | `ClassicCheck::setWrapWidth`: a legenda quebra, a altura vem das linhas; `propertiesExecuteGroup` mede arquivo, pasta e vários itens em todo DPR × fonte |
| Onda 5: barra de status com a linha centralizada | rótulo central sem limite de largura | largura limitada pela menor folga até a margem/botões de modo, elisão no meio, tooltip e `textFitFullText` (`tests/statusinfo`) |

## Lacunas declaradas
* **Casos "limitados pela tela" não somem mais**: a varredura roda numa tela virtual de **1920×1080 lógicos** em todo DPR (1080p a 100 %, 2880×1620 físicos a 1,5, 3840×2160 a 2; arquivo de configuração do plugin `offscreen`, `tests/textfit/CMakeLists.txt`), e não nos 800×600 do padrão. O `Audit` registra cada caso limitado como `Limited` (janela, widget, texto, problema), nunca retorna calado, e `screenLimitProblems` o **reprova** se não estiver na lista nomeada `screenLimitNamed()` e conta contra o teto `screenLimitCap()`. Lista e teto estão **vazios/0** em `tst_textfit.cpp`: nenhum caso limitado hoje, nos 9 DPR×fonte, nos dois builds. `theSweepScreenIsAsBigAsARealOne` falha se a tela virtual encolher; `auditReportsAScreenLimitedCaseAndFailsUnlessItIsNamed` prova o mecanismo (RED sem nome, RED acima do teto, verde nomeado dentro do teto).
* **Famílias com caso RED sintético** (`auditSeesAClippedTextInEveryWidgetFamily`, defeituoso reprovado e o mesmo widget corrigido aprovado): QComboBox, QCheckBox, QRadioButton, QTabBar, QGroupBox, QHeaderView, QLineEdit somente leitura, QTableView (célula), QTreeView (coluna), `TextFitProvider` (célula cortada e elisão declarada sem tooltip), além dos 5 do teste antigo (QLabel, QLabel com quebra, QPushButton, elisão não declarada, filho cortado pelo ancestral). **QListView**: um item de lista em modo lista cresce até o texto e a vista rola, então não há corte a medir; fica fora de propósito (a célula de tabela cobre o delegate).
* O audit mede texto contra geometria; não compara pixels. Cortes por `clip` de pintura dentro de um widget próprio sem `TextFitProvider` não são vistos.
* Só as janelas listadas acima foram alcançadas; diálogos de operação de arquivos (cópia/exclusão/conflito) são de outros fronts.
* Folder Options (`ExplorerFolderOptions`) usa tamanho fixo 380×487 com layouts internos e fonte de 11 px fixa (passa a medição porque o texto-fonte
  cabe nas 3 abas nas 14 combinações localidade×tema das 9 entradas, mas não escala com a fonte do sistema como Propriedades escala): fora do escopo do item 8, registrado.

## Elisão do meio e o «Local» das Propriedades (integração da onda 5)

A matriz falhou uma vez (`textfit-dpr1.5-font1.5`, ru_RU, «texto de 560,1 px não cabe em 557 px») e não reproduziu ao repetir: dependia do nome
**aleatório** do diretório temporário que aparece no «Local». Causa raiz: `QFontMetrics::elidedText(..., Qt::ElideMiddle)` mede as duas metades
separadamente, e quando o corte cai dentro de uma ligadura («fi», «ff») o texto unido sai mais largo que o pedido (até ~5 px; cerca de 1 nome em
10 000). `ElidedLabel::elided()` agora usa as métricas com dispositivo (as mesmas da pintura e da auditoria) e encolhe o pedido de 1 px em 1 px até
o texto caber. Teste determinístico `elidedLocationNeverOverflowsItsColumnWhateverTheName`: 30 000 nomes semeados (4242) × 400 larguras no rótulo real
da janela real, em toda a matriz DPR × fonte; sem a correção falha (2–4 estouros por rodada) em DPR 1, 1,5 e 2.
