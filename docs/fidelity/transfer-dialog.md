# Diálogo de copiar / mover — gráfico de velocidade, claro e escuro, conflito e erro (Onda 5, item D)

Medido na VM Windows 11 (pt-BR, 100 % físico, uma única sessão de operador) em 2026-11-25. Evidência bruta (quadros, eventos, logs, OCR,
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
| Preferência | o Windows **lembra** Menos/Mais detalhes entre operações da mesma sessão (sc10 e sc11 abriram já expandidos, sem clique, depois de sc9). Entre logons: **NÃO MEDIDO**. O app guarda a escolha em `transfer-dialog.conf` (entre execuções também — decisão do app); o padrão é Menos detalhes (as primeiras cópias do Windows abriram compactas) |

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
* Tempo restante: **observados** apenas `Calculando…`, `Cerca de 15 segundos` e `Cerca de 5 segundos` (sc10). A regra do app
  (`explorertransferformat::remaining`) arredonda para cima em passos de 5 s até 2 min (`N segundos`, `1 minuto e N segundos`), depois em minutos e, a partir de 1 h,
  `N hora(s) e M minuto(s)`. **NÃO MEDIDO:** tudo acima de 15 s — essa extensão é uma suposição da implementação, não uma captura.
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
  opções de 395 × 40 em x = 27, y = 103 / 144 / 185, a primeira com foco no Windows (realce azul; **o app abre com o foco em `Ignorar`**, ver §8): `Substituir o arquivo no destino` (✓), `Ignorar este arquivo` (↶), `Comparar informações para ambos os arquivos` (⇄).
  Vários: `Copiando 40 itens de small para dst1`, `O destino tem 40 arquivos com os mesmos nomes`, `Substituir os arquivos no destino`, `Ignorar estes arquivos`, `Deixe-me decidir para cada arquivo`.
  Rodapé cinza “Mais detalhes”/“Menos detalhes”: **inerte** nas capturas (sc5: o clique não mudou nada). Fechar no X ou Cancelar cancela a operação inteira (sc7, sc8, sc19).
* **Conflito de Arquivo 1** (comparar): `Quais arquivos você deseja manter?`, `Se você selecionar as duas versões, um número será adicionado ao nome do arquivo copiado.`, caixas `Arquivos de src` / `Arquivos já em dst1`,
  nome do arquivo, duas caixas, miniatura, data `25/11/2026 11:14` e tamanho `2,50 GB`; rodapé `Ignorar 1 arquivos com mesma data e tamanho` + `Continuar` / `Cancelar`.
  O app implementa a página de **um** arquivo; o botão Continuar mapeia (duas versões → manter as duas com ` (2)`, só a de origem → substituir, só a de destino → ignorar, nenhuma → cancelar). **Lacuna:** para “Deixe-me decidir” o Windows mostra
  **uma única lista rolável** (`40 Conflitos de arquivo no Total`) e o app mostra **uma página por arquivo**; a caixa “Ignorar N arquivos com mesma data e tamanho” **não foi implementada**.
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
* **Excluir/Lixeira:** sc21 gravou 43 quadros **não analisados** (NÃO MEDIDO); o app mantém o diálogo existente.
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
4. **Tempo restante:** o app mostra passos que o Windows não mostrou nas capturas (`Cerca de 10 segundos`, `Cerca de 50 segundos`): extrapolação, NÃO MEDIDO.
5. **Ícone “Comparar informações…”:** a VM desenha duas setas circulares (azul/verde); o app, dois quadrados sobrepostos (azul/verde).
6. **Rodapé do conflito:** a VM mostrou “Mais detalhes” (sc4–sc6, escuro) e “Menos detalhes” (sc17–sc19, sc22, sc30) sempre esmaecido; o app mostra sempre “Menos detalhes” esmaecido.
7. **Página de comparação:** a VM tem só o botão X (sem minimizar/maximizar), lista rolável única para “Deixe-me decidir” e a caixa “Ignorar N arquivos com mesma data e tamanho”; o app tem os botões de janela esmaecidos, uma página por arquivo e **não tem** essa caixa. As caixas de seleção e o ícone de página do app são desenhados (um QCheckBox estilizado ficava invisível no escuro — corrigido com um desenho próprio).
8. **“Pausando”:** a VM mostra o botão de pausa desabilitado e o gráfico ainda com cores/linha de execução até a confirmação; o app não foi comparado quadro a quadro nesse instante.
9. **Pausa:** só existe para cópia de **um** arquivo regular (limite do overlay do libfm: `FileTransferJob::supportsCooperativePause`); com muitos itens o app não mostra o botão (o Windows pausa qualquer operação — NÃO REPLICADO, motor intocado).
10. **Erros:** `Arquivo em Uso` não pôde ser provocado no Linux (o libfm não devolve `G_IO_ERROR_BUSY` ao copiar um arquivo aberto) nem o erro de gravação negada (a pasta somente leitura desabilita Colar); só os estados renderizados pelo teste foram vistos.

## 8. Correções da revisão independente (copydlg-review)

**Teclado no conflito (B-1, S-1).** Foco e realce são a MESMA coisa: a linha desenhada em azul é `window()->focusWidget()`; Tab/Shift+Tab, ↑/↓ (com volta) e o movimento real do mouse
movem esse único foco; Enter e Espaço acionam exatamente a linha focada (nunca um “índice realçado” separado); Enter repetido (tecla segurada) é ignorado; Esc e o X fecham como **Cancelar**
(nunca substituem). **Divergência declarada:** o Windows abre com `Substituir` focado (§4); o diálogo abre sozinho ≈ 1 s depois do Ctrl+V, então um Enter/Espaço já digitado sobrescreveria — o app abre com o foco em
`Ignorar este arquivo` / `Ignorar estes arquivos` (escolha não destrutiva). Um ponteiro já parado sobre uma linha quando a página abre não move o foco (só movimento real). A contagem anunciada em
“O destino tem N arquivos com os mesmos nomes” agora inclui os arquivos dentro de pastas que existem dos dois lados (é isso que “Substituir os arquivos” sobrescreve), com limite de 20 000 entradas visitadas (acima disso o N é um mínimo).
Testes: `keyboardNeverReplacesWithoutAnExplicitChoice` (34 sequências de Tab/Shift+Tab/↑/↓ + Enter, vários e um), `spaceActsOnTheFocusedRowLikeEnter`, `pointerMovement…`, `aPointerResting…`, `aHeldEnter…`,
`engineGetsSkipFromABareEnter…` (valor devolvido ao motor), `theAnnouncedCountIncludesTheFilesInsideCollidingFolders`.

**Erros (B-2).** `error()` segue a política do diálogo original: severidade abaixo de MODERATE (o que a soma de tamanhos / pasta ilegível reporta) = `CONTINUE` sem página; MODERATE/SEVERE = página com
`Tentar novamente` (RETRY) / `Ignorar` (CONTINUE: pula o item e a cópia segue) / `Cancelar`, X e Esc (ABORT: o usuário desiste da operação inteira, rótulo explícito); CRITICAL = só `OK` (o motor já cancelou o job).
`Ignorar` não foi medido no Windows. Mensagem do sistema passa por `safeName`. **Divergência conhecida:** `G_IO_ERROR_BUSY` continua com o texto “aberto em outro programa” (o GIO também usa EBUSY para ponto de montagem/executável em uso; o libfm não informa a causa).
Testes: `errorsBelowModerateAreSwallowedWithoutAPage`, `moderateErrorOffersRetryIgnoreAndCancel…` (6 ações × 2 severidades), `criticalErrorOnlyAcknowledges`, `errorMessageFromTheSystemIsSanitised…`.

**Gráfico e tempo (L-3, L-4, L-7).** O filtro de amostras é 800 ms (o libfm chama `setDataTransferred` a cada 2 ticks de um QTimer de 500 ms, com jitter): `liveFeedJitterDoesNotDropSamples` (975–1025 ms). Depois da 1ª estimativa,
`setRemainingTime(0)` mostra `Cerca de 5 segundos` (o Windows ficou nisso até o fim) em vez de voltar a “Calculando…”; `remaining()` faz a conta em 64 bits. **Divergência:** “Calculando…” dura só até a 1ª estimativa do libfm (no Windows
durou até ≈ 24–26 %). A atualização a ~10 Hz do controller não reaplica a folha de estilo da barra nem reconstrói o gráfico sem amostra nova, e o valor de acessibilidade só é anunciado quando muda
(`refreshingTenTimesASecondDoesNotFloodTheScreenReader`).

**“Manter ambos” (L-5).** O nome numerado trabalha sobre os bytes do nome real do destino (nome não UTF-8 preservado), trata arquivo oculto (`.bashrc` → `.bashrc (2)`), pasta (`relatório.2026` → `relatório.2026 (2)`) e `.tar.xx`
(`a.tar.gz` → `a (2).tar.gz`); a existência de cada candidato é verificada também em destino não nativo (`g_file_query_exists`) e um link quebrado ocupa o nome. **Não testado:** destino remoto real (sem GVfs no ambiente de teste).

**Janela mínima (S-3).** Se a janela de transferência está minimizada, é restaurada antes da página modal; se ela for destruída durante a página, o resultado é CANCEL e a página é liberada uma vez só.

**Lacunas que continuam abertas / corrigidas no texto:** (a) “Mover na mesma unidade sem diálogo” é inferência do código (`TotalSizeJob` roda antes de mover): **NÃO VERIFICADO** em árvores grandes;
(b) excluir/lixeira passam a usar esta janela (a fábrica serve a todas as operações do libfm); o conteúdo de “Mais detalhes” nelas **não foi verificado**; (c) “Itens restantes” em cópia por tamanho fica no número de itens de topo (o libfm só chama
`setDataTransferred`): divergência declarada; (d) com a parada de bytes nenhuma amostra é gravada e o gráfico mantém a última velocidade; o buffer do gráfico tem capacidade 1024 e o diálogo funde em 512; ao fundir, o eixo pode encolher (não medido);
(e) pasta com pasta usa o texto de arquivo (“arquivo chamado”) embora o libfm mescle (FO-05 não feito).

**Captura por teclado (Xephyr privado, só XTEST; escuro e claro, inspecionada a olho).** Pasta `a/conf.txt` (“NOVO”) colada sobre `b/conf.txt` (“ANTIGO”); a página abre com a linha `Ignorar este arquivo` realçada
(o anel de foco e o realce são a mesma moldura branca + preenchimento azul). Sequências e conteúdo de `b/conf.txt` depois: Enter sozinho → ANTIGO; Tab, Shift+Tab, Enter → ANTIGO (cada Tab/Shift+Tab move o realce junto:
Ignorar → Comparar → Ignorar); Tab ×3 + Esc → ANTIGO (o foco percorre Comparar → Substituir → Ignorar, só as três linhas); Tab ×3 + Enter (cai em Ignorar) → ANTIGO; ↑ (realce em `Substituir`) + Enter → NOVO
(escolha explícita, controle positivo). Script e saídas: `.state/w5f-cap/` (`w5f-steps.py`, `out-dark/`, `out-light/`, `run-*.log`). Overlay do libfm de `p6-integration`: `diff -r` do fonte reconstruído (pin 4294f29 + 3 patches) = idêntico,
`fm-qt6_export.h` igual, nenhum fonte mais novo que `libfm-qt6.so.17.0.0`.
