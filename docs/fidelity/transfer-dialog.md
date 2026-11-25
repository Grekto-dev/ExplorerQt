# Diálogo de copiar / mover — gráfico de velocidade, claro e escuro, conflito e erro (Onda 5, item D)

Medido na VM Windows 11 (pt-BR, 100 % físico, uma única sessão de operador) em 2026-11-25. Evidência bruta (quadros, eventos, logs, OCR,
ferramentas de medição): `.state/p8/copydlg-ref/` (`MANIFEST.md` com SHA-256, `REPORT.md`). Esta página complementa
`transfer-dialog-measurements.md` (fase 3, escuro, geometria e fontes) e `transfer-controls-reference.md` (pausar/cancelar).
Tudo o que **não** foi observado está marcado **NÃO MEDIDO** — não há valor adivinhado por trás dessas linhas.

Código: `pcmanfm/explorertransferdialog.{h,cpp}` (janela e estados), `explorerspeedgraph.{h,cpp}` (gráfico), `explorertransferformat.{h,cpp}` (textos),
`explorerdialogchrome.{h,cpp}` (cantos, sombra, tema), `explorerconflictdialog.{h,cpp}` (conflito/erro). Testes: `tests/transferdlg/`
(`explorer-transferdlg`, e o mesmo gráfico em DPR 1,5 e 2), `tests/textfit/` (`transferDialog`), `tests/tst_explorer.cpp` (contrato escuro da fase 3).

## 1. Janela

| Item | Medido (px físicos, DPR 1) |
|---|---|
| Menos detalhes | 449 × 165 (separador do rodapé em y = 120) |
| Mais detalhes | 449 × 287 (separador em y = 242) |
| Barra / gráfico | x = 27, largura 395; barra y = 90, 15 px; gráfico y = 90, 80 px |
| Corpo | escuro `#2C2C2C`, claro `#FFFFFF`; borda de 1 px da janela (escuro `#383838`) |
| Janela | avulsa, sem moldura do sistema, cantos arredondados (raio 8), título `NN% concluído`, botões minimizar/maximizar/fechar de 46 × 30 |
| Posição inicial | canto superior esquerdo em (496, 152) numa tela de 1280 × 800; operações simultâneas abrem em cascata (+32, +32) — ver §6 |
| Preferência | o app lembra Menos/Mais detalhes entre janelas e execuções (`transfer-dialog.conf`); o padrão é Menos detalhes. **NÃO MEDIDO:** se o Windows lembra a escolha entre operações — a persistência é decisão do app (o Windows 11 abriu compacto nas capturas, a cada cópia nova) |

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

## 4. Conflito e erro (páginas de `ExplorerConflictDialog`)

* **Substituir ou Ignorar Arquivos:** `O destino já tem um arquivo chamado "x"` (um arquivo) / `O destino tem N arquivos com os mesmos nomes` (vários);
  opções de 395 × 40 em x = 27, y = 103 / 144 / 185: `Substituir o arquivo no destino`, `Ignorar este arquivo`, `Comparar informações para ambos os arquivos`
  (vários: `Substituir os arquivos no destino`, `Ignorar estes arquivos`, `Deixe-me decidir para cada arquivo`). Fechar no X ou Esc cancela a operação.
* **Comparar informações:** duas colunas (origem/destino) com tamanho e data de modificação e duas caixas; o botão de continuar mapeia
  (ambas marcadas → manter os dois com ` (2)`, só origem → substituir, só destino → ignorar, nenhuma → cancelar).
* **Arquivo em Uso** (`bloqueado.txt` aberto em outro processo) e **Permissão** (pasta com ACL negando gravação): título da janela, corpo explicativo,
  `Tentar novamente` e `Cancelar` (214, 184, 104 × 23) / (330, 184, 92 × 23); altura 268.
* **NÃO MEDIDO:** a imagem de pré-visualização do arquivo (miniatura) nas páginas de conflito em tamanho real (a VM mostrou ícones genéricos para `.bin`/`.dat`);
  o diálogo “Você precisa de permissão de administrador” para `C:\Program Files` (a captura sc24/25 caiu na cópia e foi cancelada; **o texto não foi transcrito**).

## 5. Quadros usados

dark: sc3/sc9 (grande, expandido), sc10 (arquivo grande + carga de disco, 136 quadros, OCR em `logs/ocr_sc10.json`), sc11 (pausar/retomar/cancelar), sc12/13 (muitos arquivos),
sc15/16 (60 × 2000 arquivos: “Descobrindo itens” + cancelar), sc4–8 e sc17–19 (conflito, comparar, decidir, fechar), sc20 (mover), sc21 (lixeira), sc22 (em uso), sc23 (permissão).
light: sc26–sc34 (grande + pausar/retomar, conflito, compacto, duas operações simultâneas).

## 6. Resumo do que não foi possível medir ou diverge

* **Mover na mesma unidade** (Ctrl+X/Ctrl+V entre pastas do mesmo volume): sc20 gravou 52 quadros (primeiro em +190 ms) e **não foi analisado quadro a quadro**;
  se o Windows mostra ou não o diálogo nesse caso: **NÃO MEDIDO**. O app usa o diálogo comum.
* **Excluir/Lixeira:** sc21 registrou 43 quadros, **não analisados**. O app mantém o diálogo existente; **não replicado**.
* **Operações simultâneas:** o Windows empilha janelas independentes (a segunda abriu 29,3 s depois, sc34); o app abre janelas independentes em cascata de 32 px.
* **Pausar:** o botão só aparece quando o motor expõe pausa (`ExplorerTransferController::supportsPause()`). Na captura do app real com o overlay `p6-integration`
  a cópia de uma pasta (1 arquivo grande + 3000 pequenos) não ofereceu pausa; o estado pausado foi capturado nos testes de renderização (`EXPLORER_TEST_ARTIFACTS`).
* **Animações:** abertura e barra não foram medidas quadro a quadro além dos intervalos das capturas (≈ 215 ms entre quadros); o app usa a animação de expansão existente.
* Fonte, cantos e sombra seguem `transfer-dialog-measurements.md` / `window-corners`; nenhuma fonte, ícone ou DLL do Windows foi copiado.
