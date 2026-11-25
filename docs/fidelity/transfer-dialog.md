# Diálogo de copiar / mover — gráfico de velocidade, claro e escuro, conflito e erro (Onda 5, item D)

Medido na VM Windows 11 (pt-BR, 100 % físico, uma única sessão de operador) em 2026-11-25 (onda 5) e 2026-11-25 à noite (onda 6: lista de conflito, excluir/Lixeira, tempo restante em minutos/horas, persistência; evidência em `.state/p8/w6c-ref/`, `shots/` = quadros, `logs/` = estado inicial/final, incidente, `tools/` = scripts). Evidência bruta (quadros, eventos, logs, OCR,
ferramentas de medição): `.state/p8/copydlg-ref/` (`MANIFEST.md` com SHA-256, `REPORT.md`). Esta página complementa
`transfer-dialog-measurements.md` (fase 3, escuro, geometria e fontes) e `transfer-controls-reference.md` (pausar/cancelar).
Tudo o que **não** foi observado está marcado **NÃO MEDIDO** — não há valor adivinhado por trás dessas linhas.

Código: `pcmanfm/explorertransferdialog.{h,cpp}` (janela e estados), `explorerspeedgraph.{h,cpp}` (gráfico), `explorertransferformat.{h,cpp}` (textos),
`explorerdialogchrome.{h,cpp}` (cantos, sombra, tema), `explorerconflictdialog.{h,cpp}` (conflito/erro). Testes: `tests/transferdlg/`
(`explorer-transferdlg`, e o mesmo gráfico em DPR 1,5 e 2), `tests/textfit/` (`transferDialog`: compacto e expandido com nome/contagens longos, conflito de um e de vários arquivos e erro, claro e escuro, fontes 1×/1,2×/1,5×, DPR 1/1,5/2), `tests/tst_explorer.cpp` (contrato escuro da fase 3).

## 1. Janela

| Item | Medido (px físicos, DPR 1) |
|---|---|
| Menos detalhes | 449 × 165 (separador do rodapé em y = 120) |
| Mais detalhes | 449 × 287 (separador em y = 242) |
| Barra / gráfico | x = 27, largura 395; barra y = 90, 15 px; gráfico y = 90, 80 px |
| Corpo | escuro `#2C2C2C`, claro `#FFFFFF`; borda de 1 px da janela (escuro `#383838`) |
| Janela | avulsa, sem moldura do sistema, cantos arredondados (raio 8), título `NN% concluído`, botões minimizar/maximizar/fechar de 46 × 30 |
| Posição inicial | VM (tela 1440 × 900): canto em (496, 152), centralizada na horizontal (496 + 449/2 = 720). **NÃO MEDIDO:** a regra completa; o app centraliza na horizontal da tela disponível e abre operações simultâneas em cascata de 32 px (decisão do app) |
| Preferência | **Registro (onda 6, lido no guest):** `HKCU\Software\Microsoft\Windows\CurrentVersion\Explorer\OperationStatusManager`, valor `EnthusiastMode` (REG_DWORD). Estava `0x0` (Menos detalhes); depois de clicar em “Mais detalhes” leu `0x1` e as operações seguintes abriram já expandidas; o `0x1` **sobreviveu a um reinício do guest** — é por usuário e persistente entre sessões/logons. A volta a `0` ao clicar em “Menos detalhes” não foi observada no registro (o valor foi restaurado à mão). O app guarda a escolha em `transfer-dialog.conf` (config do aplicativo; entre operações e execuções) e o padrão é Menos detalhes — **replica a persistência confirmada** (teste `detailsPreferenceIsRememberedBetweenWindowsAndRuns`) |

Linhas de texto (escuro, deslocamentos a partir da origem da janela): título (28, 6–28); resumo (24, 44–60); porcentagem (24, 62–82);
rótulo de velocidade (300–420, 118–137, só no modo expandido); `Nome:` (24, 180–196); `Tempo restante:` (24, 196–212); `Itens restantes:` (24, 212–228).

## 2. Textos (pt-BR, observados)

* Antes de existir a lista: `Descobrindo itens`. Depois: `Copiando 1 item de <origem> para <destino>` (origem e destino são links), `Copiando 4.021 itens de …`,
  `Movendo …` para mover. **NÃO MEDIDO:** a frase exata do cabeçalho em mover/excluir (sc20/sc21 existem como quadros, mas o texto não foi transcrito); os verbos
  `Movendo`, `Excluindo`, `Movendo para a lixeira` do app são o que o diálogo já tinha e não foram confrontados com a VM.
* Título e linha da barra: `NN% concluído`; ao pausar: `Pausando - NN% concluído` até a confirmação, depois `Pausado - NN% concluído`;
  ao cancelar: `Cancelando - NN% concluído` (o gráfico continua azul; a linha `Tempo restante:` esvazia).
* `Nome: <arquivo>`; `Tempo restante: Calculando…` → `Tempo restante: Cerca de 15 segundos` → `Cerca de 5 segundos`;
  `Itens restantes: 1 (2,28 GB)` … `0 (0 bytes)`; rótulo `Velocidade: 212 MB/s`.
* Tamanhos e velocidades: base 1024, três algarismos significativos **truncados** (não arredondados), vírgula decimal:
  `97,6 KB` (100000 B), `2,50 GB`, `11,4 MB/s`, `120 MB`, `0 bytes`, `1 byte`, `1023 bytes`.
* Tempo restante (onda 6: cópia com o disco do guest limitado por QEMU `blkdeviotune` a 6 MiB/s … 30 KiB/s, e exclusão de 20.000 arquivos). O Windows mostra o tempo numa **grade que engrossa** (valores EXATOS vistos; `5 segundos` fica até o fim, nunca 0):
  `5, 10, 15, 20, 25, 30` segundos (passo 5) · `45 segundos` · `60 segundos` (nunca “1 minuto”) · `1 minuto e 15 segundos`, `1 minuto e 30 segundos`, `1 minuto e 45 segundos`, `2 minutos`,
  `2 minutos e 15 segundos`, `2 minutos e 30 segundos`, `2 minutos e 45 segundos`, `3 minutos` (passo 15 s até 3 min) · `3 minutos e 30 segundos`, `5 minutos e 30 segundos`, `6 minutos e 30 segundos` (passo 30 s)
  · `14 minutos`, `30 minutos` (minutos inteiros, sem segundos) · `2 horas e 25 minutos` (horas + minutos, passo 5). O valor muda devagar (cerca de uma vez a cada 15 s acima de 1 min). A regra do app
  (`explorertransferformat::remaining`, arredonda PARA CIMA o número do motor): ≤ 30 s passo 5 · ≤ 60 s passo 15 · ≤ 3 min passo 15 · ≤ 10 min passo 30 · < 1 h minutos inteiros · ≥ 1 h passo de 5 min (`1 hora`, `N horas`, `N horas e M minutos`).
  **NÃO MEDIDO:** a fronteira exata entre o passo de 30 s e os minutos inteiros (10 min no app), `1 hora`/horas exatas (o app usa o plural/singular padrão) e se o Windows arredonda para cima ou para o mais próximo (o app arredonda para cima). O app mostra o valor que o libfm estima (não o do Windows): só a **formatação** é a medida.
* Exclusão / Lixeira (onda 6, 20.000 arquivos de 4 KB): **a mesma janela** com outro texto. Fase de descoberta: título `Descoberto N itens (S)...` (ex.: `Descoberto 6.316 itens (24,6 MB)...`), resumo `Preparando-se para reciclar de bin1` / `Preparando-se para excluir de perm1`, barra indeterminada (blocos a deslizar), pausar e fechar esmaecidos no começo, gráfico com brilho a deslizar; depois `NN% concluído`, resumo `Reciclando 20.000 itens de bin1` / `Excluindo 20.000 itens de perm1` (a pasta é link). Expandido: gráfico em **itens por segundo** (`Velocidade: 123 itens/s`, `96 itens/s`, `582 itens/s`), `Nome: d04897.txt`, `Itens restantes: 15.112 (59,0 MB)` … `0 (0 bytes)`, `Tempo restante: Cerca de 2 minutos e 15 segundos` (a Lixeira levou ≈ 3 min para 20.000 itens; a exclusão permanente ≈ 50 s). Excluir 40 arquivos pequenos (sc21, 43 quadros analisados): **nenhum diálogo** (terminou antes de ≈ 1 s). Exclusão permanente (Shift+Del): além da janela de progresso, uma confirmação clássica `Sim`/`Não` (não replicada aqui; é do libfm/Configurações do app).
* Milhares com ponto: `4.021 itens`.

## 3. Gráfico de velocidade (Mais detalhes)

Retângulo externo 395 × 80: borda de 1 px (escuro `#575757`, claro `#BCBCBC`), anel de 1 px logo dentro (escuro `#383838`, claro `#E6E6E6`),
área de traçado de 391 × 76 (em y = 244…319 na tela).

* **Eixo x = fração dos bytes já copiados** (não o tempo): a área tingida termina na porcentagem (82 % → 327 px de 395). Depois do progresso só há fundo e grade.
* **Eixo y = taxa**, em escala automática. A primeira curva sobe a ~50 % da altura; quando o pico passa de ~70 %, **todo o perfil é redesenhado menor**
  (observado: alturas × 0,69…0,71 entre dois quadros). Picos observados: 38–55 px de 76.
* **Curva** preenchida (escuro `#60CDFF`, claro `#06B025`) sobre a área tingida (escuro `#3C5C6B`, claro `#A6E590`). Ela encosta na borda esquerda na altura da primeira amostra.
* **Grade:** 9 verticais em x = 1 + 39,2 k (escuro sobre a área `#3F6476`, depois do progresso `#30383C`; claro `#8EDD7B` / `#CDEFD3`) e 4 horizontais a cada 15 px (y = 17, 32, 48, 63).
* **Linha da velocidade atual:** 1 px, branca no escuro e preta no claro, na altura da leitura instantânea; rótulo `Velocidade: N` logo acima, alinhado à direita
  (inverte para baixo da linha quando a linha está no topo). Pausado: a linha e o rótulo **somem** e as cores viram amarelo (escuro `#FCE100`, área `#4B4725`;
  claro `#B09800`, área `#F1E997`). Cancelando: continua com as cores de execução.
* **Amostragem:** uma leitura por segundo (a mesma cadência do `onUiTimeout` de 1 s do libfm); buffer circular de 512 amostras, fundindo pares quando enche
  (bytes e tempo conservados). Sem suavização própria: o Windows liga os pontos (a curva medida é poligonal).
* **Dado vivo:** o libfm informa só os arquivos já terminados, mas a porcentagem inclui o arquivo em andamento; o diálogo usa o maior dos dois valores
  (a porcentagem é `floor`, nunca superestima). Assim um único arquivo grande desenha curva e não fica em 0 byte.
* **Acessibilidade:** `QAccessible::Graphic`, nome “Gráfico de velocidade da transferência”, valor `Velocidade: N` (ou `Pausado`).

Barra compacta: preenchimento escuro `#60CDFF`, pausado `#FCE100`, trilho `#383838`, borda `#575757`; claro `#0F7B0F`, trilho `#E6E6E6`, borda `#BCBCBC`.

## 4. Conflito e erro (páginas de `ExplorerConflictDialog`) — textos transcritos dos quadros

* **Substituir ou Ignorar Arquivos** (só botão X ativo; ícone de relógio): resumo `Copiando 1 item de src para dst1`; `O destino já tem um arquivo chamado "grande-2g5.bin"`;
  opções de 395 × 40 em x = 27, y = 103 / 144 / 185, a primeira com foco (realce azul): `Substituir o arquivo no destino` (✓), `Ignorar este arquivo` (↶), `Comparar informações para ambos os arquivos` (⇄).
  Vários: `Copiando 40 itens de small para dst1`, `O destino tem 40 arquivos com os mesmos nomes`, `Substituir os arquivos no destino`, `Ignorar estes arquivos`, `Deixe-me decidir para cada arquivo`.
  Rodapé cinza “Mais detalhes”/“Menos detalhes”: **inerte** nas capturas (sc5: o clique não mudou nada). Fechar no X ou Cancelar cancela a operação inteira (sc7, sc8, sc19).
* **Conflito de Arquivo 1 / N Conflitos de arquivo no Total** (onda 6, 12 arquivos medidos; é **a mesma página** para 1 e para vários arquivos — “Deixe-me decidir” e “Comparar informações” abrem a MESMA lista): janela 528 × 525 (x 456..983, y 160..684), só botão ✕; título `Conflito de Arquivo 1` ou `12 Conflitos de arquivo no Total` (milhar com ponto); `Quais arquivos você deseja manter?` (15 px, cor de link), `Se você selecionar as duas versões, um número será adicionado ao nome do arquivo copiado.` (12 px, 2 linhas); duas caixas de cabeçalho, `Arquivos de <origem>` (x 26) e `Arquivos já em <destino>` (x 268), com **três estados** (vazia, parcial “–”, marcada); lista rolável de **uma linha por arquivo** (passo 104 px, separador de 1 px `#4D4D4D` em y 144, 248, 352, 456 e 481 no rodapé; nome do arquivo cinza 12 px; duas caixas de 13 × 13 `#AAAAAA` em x 26 / 268, y +30; ícone de página 42 × 55 em x 56 / 298; data `20/11/2026 10:00` e tamanho `1,01 MB` ao lado) com **negrito** na data mais nova e no tamanho maior de cada par (quando os textos diferem; nos dois lados); roda do mouse: 3 notches = 92 px; barra de rolagem fina (traço de 3 px) à direita. Rodapé (faixa `#202020`): caixa `Ignorar N arquivos com mesma data e tamanho` (N = pares idênticos, plural fixo “1 arquivos”) e `Continuar` (x 326, 91 × 24) / `Cancelar` (x 425, 91 × 24).
  Comportamento medido: caixa de cabeçalho marca/desmarca a coluna de TODAS as linhas visíveis (parcial → marca tudo); `Ignorar N…` **esconde** os pares idênticos da lista (desmarcar traz de volta, mantendo as marcações) e eles não são tocados; `Continuar` está sempre habilitado. Resultado no disco da execução medida (3 marcada só origem → substituído; 4 só destino → mantido; 5 as duas → o destino fica e a cópia vira `arq-05 (2).dat`; 7 e 11 sem nenhuma caixa → mantidos (**nada marcado = ignorar**, a operação continua); 9 só origem → substituído; 12 só destino → mantido). `Esc` na lista **volta à página de três opções** (e `Esc` nela cancela a operação); `Cancelar` e o ✕ cancelam a operação inteira. O app: `ExplorerConflictListDialog` (`explorerconflictdialog.{h,cpp}`), uma lista com as colisões de arquivos do primeiro nível do destino (as de arquivos dentro de pastas que se fundem aparecem uma a uma, em lista de uma linha), a decisão de cada arquivo chega ao motor pela chave do caminho de destino (`ExplorerTransferDialog::askRename`), padrão seguro = **nunca sobrescrever** (✕, Esc na primeira página, Cancelar ou lista sem decisão → o motor recebe CANCEL).
  **NÃO MEDIDO:** a lista com 0 pares idênticos (o app mantém a caixa, desabilitada), clique no texto de cabeçalho (o app só marca pela caixa), teclado/foco da lista, miniaturas reais, tema claro da lista (cores do rodapé/caixa claras são inferidas) e a posição inicial exata (y = 160 na VM; o app usa os 17 % da altura).
* **Arquivo em Uso** (449 × ≈ 268): `A ação não pode ser concluída porque o arquivo está aberto em Windows PowerShell.` · `Feche o arquivo e tente novamente.` · ícone, `bloqueado.txt`, `Tipo: Documento de Texto`, `Tamanho: 97,6 KB`,
  `Data de modificação: 25/11/2026 11:36` · `Tentar novamente` (borda direita em x = 318, y = 184, 104×23 medido; o app alarga o botão para legenda + 7 px por lado quando a fonte é mais larga — contrato do textfit) / `Cancelar` (330,184, 92×23). **Divergência:** o Windows nomeia o programa que segura o arquivo; o app diz “outro programa” (o libfm não informa quem) e não mostra a ficha do arquivo no erro.
* **Permissão:** o Windows mostrou (sc23) um diálogo **clássico claro** ao abrir a pasta negada: `No momento, você não tem permissão para acessar esta pasta.` / `Clique em Continuar para obter acesso permanente a esta pasta.` com `Continuar` e `Cancelar`.
  O erro de **gravação negada durante a cópia**: **NÃO MEDIDO** (o app usa a mesma página de erro com o título “Você precisa de permissão” — texto escolhido pelo app, sem captura).
* **NÃO MEDIDO:** miniaturas reais nas páginas de conflito (só ícone genérico) e o diálogo de administrador para `Program Files`.

## 5. Quadros usados

escuro: sc3/sc9 (grande, expandido), sc10 (arquivo grande + carga de disco, 136 quadros, OCR em `logs/ocr_sc10.json`), sc11 (pausar/retomar/cancelar), sc12/13 (muitos arquivos),
sc15/16 (60 × 2000 arquivos: “Descobrindo itens” + cancelar), sc4–8 e sc17–19 (conflito, comparar, decidir, fechar), sc20 (mover), sc21 (lixeira), sc22 (em uso), sc23 (permissão).
light: sc26–sc34 (grande + pausar/retomar, conflito, compacto, duas operações simultâneas).

## 6. Resumo do que não foi possível medir ou diverge

* **Mover na mesma unidade:** o Windows **não mostra diálogo** (sc20: em +442 ms os 40 arquivos já estão no destino e nenhuma janela de progresso aparece em 23 quadros). O app já se comporta assim: o libfm só mostra o diálogo 1 s depois de iniciar
  (`SHOW_DLG_DELAY`), e um `rename` na mesma unidade termina antes — nada a mudar no motor. O Windows também só mostra o diálogo depois de ≈ 1 s: diferença de quadros na área do diálogo após o Ctrl+V — sc10: sem diálogo em +0,73 s, com diálogo em +1,23 s; sc1: +1,12 s / +1,43 s; sc3: +0,74 s / +1,13 s (quadros a ~0,3 s) — o mesmo atraso do libfm.
* **Excluir/Lixeira:** sc21 (43 quadros) analisado na onda 6: 40 arquivos pequenos → nenhum diálogo; 20.000 arquivos → a janela de progresso da §2 (medida e replicada). O app **já usa o mesmo diálogo** para a Lixeira e para excluir (libfm `FileOperation`), agora com os textos e o gráfico em itens/s do Windows. **NÃO REPLICADO** (o motor não informa): `Descoberto N itens (S)...` durante a descoberta (o app mostra `Preparando-se para reciclar/excluir de <pasta>`).
* **Cópia entre unidades:** NÃO MEDIDO (a VM só tem C:).
* **Operações simultâneas:** o Windows empilhou janelas independentes (a segunda abriu 29,3 s depois, sc34); o app abre janelas independentes em cascata de 32 px.
* **Pausar:** o botão só aparece quando o motor expõe pausa (`ExplorerTransferController::supportsPause()`); na captura do app real com o overlay `p6-integration` ver `docs/fidelity/transfer-controls-reference.md`.
* **Animações:** NÃO MEDIDAS (≈ 4–5 quadros/s); o app usa a animação de expansão existente.
* Fonte, cantos e sombra seguem `transfer-dialog-measurements.md` e `window-corners`; nenhuma fonte, ícone ou DLL do Windows foi copiado.

## 7. Comparação lado a lado no app real (Xephyr privado, I/O limitado) × VM

Folhas em `.state/p8/copydlg-ref/review/cmp-*.png` (esquerda = VM, direita = app) e capturas do app em `app-captures/` (execução real, escuro e claro: compacto, expandido, pausado, retomado,
conflito de 1 arquivo, página “Conflito de Arquivo 1”, muitos arquivos, conflito múltiplo, duas operações simultâneas) e `app-render/` (estados renderizados pelo teste: pausando, cancelando, erro “Arquivo em Uso”).
Inspecionado a olho; **igual** na geometria (janela 449 × 287/165, barra/gráfico em y 90–169, botões, rodapé, cores de corpo/borda/área/curva/grade, amarelo de pausa, realce da opção, tooltips “Pausar a operação”/“Retomar a operação”).
Divergências conhecidas (não corrigidas, em ordem de visibilidade):

1. **Fonte:** a VM usa Segoe UI Variable; o app usa a fonte do sistema (nenhuma fonte do Windows é copiada). Largura do texto: linha da porcentagem 99 px (VM) × 88 px (app); resumo 169 × 154 px; altura de tinta igual (11 px).
2. **Barra de título:** na VM a faixa é tingida pelo Mica (avermelhada/rosada com o papel de parede da VM, neutra em outros fundos); o app usa cor neutra fixa.
3. **Linhas Nome / Tempo restante / Itens restantes:** na VM o valor vem separado do rótulo por ≈ 9 px; o app usa um espaço (≈ 4 px).
4. **Tempo restante:** fechado na onda 6 (grade medida da §2); o número vem do motor (libfm), não do estimador do Windows, então os valores intermediários (ex.: `Cerca de 50 segundos` vira `60 segundos`) seguem a grade medida.
5. **Ícone “Comparar informações…”:** a VM desenha duas setas circulares (azul/verde); o app, dois quadrados sobrepostos (azul/verde).
6. **Rodapé do conflito:** a VM mostrou “Mais detalhes” (sc4–sc6, escuro) e “Menos detalhes” (sc17–sc19, sc22, sc30) sempre esmaecido; o app mostra sempre “Menos detalhes” esmaecido.
7. **Página de comparação:** fechada na onda 6 (lista única, caixa “Ignorar N…”, cabeçalhos de três estados, `Esc` volta). Resta: a VM tem só o botão X (sem minimizar/maximizar); o app mostra os botões de janela esmaecidos do chrome compartilhado. Caixas, ícone de página, barra de rolagem fina são desenhados (nenhum recurso do Windows copiado).
8. **“Pausando”:** a VM mostra o botão de pausa desabilitado e o gráfico ainda com cores/linha de execução até a confirmação; o app não foi comparado quadro a quadro nesse instante.
9. **Pausa:** só existe para cópia de **um** arquivo regular (limite do overlay do libfm: `FileTransferJob::supportsCooperativePause`); com muitos itens o app não mostra o botão (o Windows pausa qualquer operação — NÃO REPLICADO, motor intocado).
10. **Erros:** `Arquivo em Uso` não pôde ser provocado no Linux (o libfm não devolve `G_IO_ERROR_BUSY` ao copiar um arquivo aberto) nem o erro de gravação negada (a pasta somente leitura desabilita Colar); só os estados renderizados pelo teste foram vistos.

## 8. Onda 6 — lista de conflito, excluir/Lixeira, tempo restante, persistência (comparação VM × app)

Folhas lado a lado em `.state/p8/w6c-ref/review/cmp-*.png` (VM à esquerda, app à direita), capturas do app real (Xephyr privado, escuro e claro) em `app-captures/`, estados renderizados pelo teste em `app-render/`,
quadros e logs da VM em `shots/` e `logs/` (`incident.txt`, `vm_initial_state.txt`, `vm_final_state.txt`, `throttle_*.txt`).
Inspecionado a olho: a página de lista bate com a VM em janela 528 × 525, só ✕ e título sem ícone, cabeçalho, caixas de 13 px com três estados, linhas de 104 px, negrito, rodapé, botões e barra de rolagem fina;
diferem a fonte (app mais estreita: a frase do subtítulo quebra em outro ponto), o tingimento da barra de título e a forma exata do traço de rolagem.
Execução real do app (12 arquivos com 5 idênticos, “Deixe-me decidir”, `Ignorar 5…` marcado, 03 só origem, 04 só destino, 05 as duas, Continuar): 03 substituído, 04 mantido, 05 mantido + `arq-05 (2).dat` com o conteúdo da origem,
os demais intactos — o mesmo resultado em disco que a VM. Esc na lista volta à página de três opções (visto na captura 7).
Excluir/Lixeira: mesma estrutura da VM (`Reciclando 20.000 itens de bin1`, gráfico em itens/s, `Tempo restante` na grade). Diferenças conhecidas: o Windows mostra o botão de pausa também aqui (o motor só pausa a cópia de um arquivo — NÃO REPLICADO),
a Lixeira do libfm não informa bytes (o app mostra só a contagem em `Itens restantes`, o Windows `13.335 (52,0 MB)`), e a fase `Descoberto N itens (S)...` não existe no motor.
**Incidente de medição (registrado):** para medir minutos/horas o disco do guest foi limitado com `virsh blkdeviotune windows11 sda --total-bytes-sec` (6 MiB/s → 0,5 MiB/s → 100 KiB/s → 30 KiB/s, só `--live`, valor inicial 0 restaurado). Depois de ≈ 25 min nesse regime o guest sofreu BSOD `UNEXPECTED_STORE_EXCEPTION (0x154)` e travou; foi reiniciado com `virsh reset` e voltou sem perda (fixtures removidos, Lixeira esvaziada — estava vazia, tema escuro e `EnthusiastMode = 0` como no início). Não repetir limites abaixo de alguns MiB/s por tanto tempo.
