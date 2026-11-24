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

## Lacunas declaradas
* A tela virtual do `offscreen` tem 800×600 físicos (400×300 lógicos em DPR 2): janela, árvore ou caixa de combinação que já ocupa a largura toda da tela
  é contada como "limitada pela tela" (`screen-limited`, impresso ao fim de cada execução) e não como defeito de layout, porque nenhum layout cresce além da tela.
  Contagem medida na última execução: build `clean` 0 (DPR 1) ou 2 (DPR 1,5 e 2: a linha mais longa de Atalhos ocultos em russo, claro/escuro); build só-Fluent 4 (DPR 1) ou 6
  (DPR 1,5 e 2): as mesmas 2 mais as caixas "Abrir na aba atual" e "Modo de exibição padrão" de Preferências em russo, claro/escuro (a página já tem 824 px de 800).
  Com o `.ts` russo e uma tela real de 1366 px elas cabem. A contagem é a fonte para auditar o que foi dispensado.
* O audit mede texto contra geometria; não compara pixels. Cortes por `clip` de pintura dentro de um widget próprio sem `TextFitProvider` não são vistos.
* Só as janelas listadas acima foram alcançadas; diálogos de operação de arquivos (cópia/exclusão/conflito) são de outros fronts.
* Folder Options (`ExplorerFolderOptions`) usa tamanho fixo 380×487 com layouts internos e fonte de 11 px fixa (passa a medição porque o texto-fonte
  cabe nas 3 abas nas 14 combinações localidade×tema das 9 entradas, mas não escala com a fonte do sistema como Propriedades escala): fora do escopo do item 8, registrado.
