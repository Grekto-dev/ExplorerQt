# Dropdown da barra cortado na primeira abertura (investigação, NÃO reproduzido)

Pedido do usuário: «corrija esse bug do dropdown da barra superior cortado toda vez que abro o app e clico num botão de menu da barra (fechar o dropdown e
abrir de novo faz ele voltar ao normal)». A captura anexa não existe mais.

## Estado: causa NÃO encontrada, nenhuma correção feita

Em todas as condições abaixo a 1ª abertura de cada dropdown foi IGUAL à 2ª (geometria do popup, sizeHint e pixels, diferença 0) e o popup ficou completo.
Nenhum código de produção foi alterado.

Medidas (Xephyr privado, app real Debug e também o Release instalado `0.2.0-d84541e`, partida limpa por execução, clique XTEST):

| dropdown | 1ª abertura | 2ª abertura |
|---|---|---|
| Novo | 209x74 (pt-BR 261x74) | igual |
| Classificar | 159x412 (pt-BR 273x412) | igual |
| Visualizar | 170x307 (pt-BR 193x307) | igual |
| ··· | 190x220 | igual |
| Menu avançado | 113x234 (pt-BR 120x234) | igual |
| chevron das migalhas | 85x74 | igual |
| Filtro (Início) | 224x230 | igual |

Variações testadas: tema claro/escuro/«system», DPR 1, 1,5 e 2, `Language=pt_BR`, tema de ícones `windows` (cache real copiado), clique ~1 s após a
janela aparecer, pasta com 400 imagens, Início (`home:///`), janela maximizada sob metacity, `QT_ACCESSIBILITY=1`, `QT_QPA_PLATFORMTHEME=kde|gtk3`.

## O que NÃO foi coberto (hipóteses restantes)

- Compositor real (o Cinnamon/muffin da sessão do usuário): os popups da barra não são translúcidos nem têm sombra própria; um quadro antigo da janela
  nativa do QMenu criada na 1ª abertura seria visível só com compositor. Não foi possível rodar muffin num Xephyr privado.
- Estado real do perfil do usuário (Modelos, favoritos, miniaturas lentas).
- `ExplorerMoreMenu::showEvent` faz `move()` DEPOIS de o popup estar mapeado (1ª posição = a de Qt, depois a nossa): com compositor isso pode piscar/cortar
  uma vez, pois a janela nativa só existe na 1ª abertura. Candidato mais plausível, sem evidência.

## Teste

`tests/dropdownfirst/tst_dropdownfirst.cpp` (ctest `dropdown-first-dpr1|15|2`): janela NOVA por dropdown, clique de ponteiro real no QWindow
(`QTest::mousePress(QWindow*, ...)`; o `QToolButton` abre o menu por `QMenu::exec`, então o estado é lido de um timer dentro do laço aninhado),
compara tamanho, sizeHint, linhas e pixels da 1ª com a 2ª abertura, claro/escuro. Hoje passa (nada a corrigir foi achado); fica como guarda do invariante.
`DROPDOWN_SHOTS=<dir>` grava as capturas; `DROPDOWN_SETTLE_MS=1` abre sem esperar a janela assentar.
