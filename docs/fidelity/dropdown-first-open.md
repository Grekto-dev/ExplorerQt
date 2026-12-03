# Dropdown da barra cortado na primeira abertura (3ª rodada: causa provável encontrada e removida; o defeito visual em si segue sem reprodução)

Pedido do usuário: «corrija esse bug do dropdown da barra superior cortado toda vez que abro o app e clico num botão de menu da barra (fechar o dropdown e
abrir de novo faz ele voltar ao normal)». A captura anexa não existe mais.

## Estado das duas primeiras rodadas: causa NÃO encontrada, nenhuma correção feita (a 3ª rodada, abaixo, achou a configuração intermediária)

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

## Segundo ângulo: compositor de verdade, perfil e ambiente do usuário (também NÃO reproduzido)

Montagem (tudo em Xephyr PRIVADO, `+extension COMPOSITE/DAMAGE/RENDER`, barramento de sessão e HOME/XDG privados, nada do HOME real alterado):

- compositor: `muffin` 6.6.3 sozinho E o próprio shell `cinnamon` 6.6 (com painel, efeitos de janela ligados, tema Mint-Y-Dark-Aqua) como gerenciador. Prova de que
  compositava: o seletor `_NET_WM_CM_S0` tem dono (é o que `compositingAvailable()` do app lê) e um segundo `XCompositeRedirectSubwindows` manual dá `BadAccess`.
  GL de software (llvmpipe) nos dois; `-glamor` também cai em llvmpipe aqui. O GPU real do usuário não foi coberto.
- app: o Release INSTALADO `0.2.0-d84541e` (e o Debug do HEAD), com `--profile visual-preview` e cópia do `settings.conf` real (Hayden/`IconTheme=windows`,
  `Language=pt_BR`, `Theme=system`, modo miniaturas 96, janela maximizada salva), `folder-views.json`, cache de ícones Hayden e selo `windows-icons.verified`.
- ambiente do usuário (lido do processo do Cinnamon real): `QT_QPA_PLATFORMTHEME=kde` (o plugin não existe no pacote: Qt cai no `gtk3` pelo
  `XDG_CURRENT_DESKTOP=X-Cinnamon`; conferido em `/proc/<pid>/maps`: `libqgtk3.so` + `libgtk-3` carregados), `QT_ACCESSIBILITY=1` com barramento AT-SPI vivo,
  `GTK_MODULES=gail:atk-bridge`, `LANG=pt_BR.UTF-8`, `~/.config/kdeglobals` (Breeze Dark) copiado.
- o barramento privado precisa de um diretório de serviços sem `SystemdService=` (senão o monitor de volumes UDisks2 trava a partida por 25 s) e
  `GIO_USE_VOLUME_MONITOR=unix`.

Medido (1ª abertura vs 2ª abertura, pixel a pixel DENTRO do retângulo do popup, 0 px de diferença em todos; o tamanho do popup é o mesmo e idêntico entre
muffin e Cinnamon):

| variante | resultado |
|---|---|
| Novo, Classificar, Visualizar, ···, Menu avançado, chevron das migalhas, Filtro (Início), ··· de Início/Este Computador/Imagens com 1 imagem selecionada/txt selecionado | igual |
| clique 0, 100, 300, 1000 ms depois de a janela mapear (a janela ainda está com a margem de sombra de 24 px e ainda vai maximizar) | igual |
| pasta com 8000-20000 arquivos carregando; 300-400 JPEG 2400x1800 gerando miniaturas; HOME real `/home/pedro`, `Downloads` (224), `Imagens` (677), só leitura | igual |
| janela não maximizada (1400x800, margem de sombra) e maximizada; Cinnamon com painel (área útil 1920x1040) | igual |
| ociosa 65 s, outra janela focada, 1º clique direto no botão (janela inativa) | igual |
| `QT_FONT_DPI=120` e 144 | igual |
| passando o ponteiro 1,6 s antes (dica de ferramenta aparece em y=62, acima do botão) | igual, dica não cobre o popup |
| captura do popup a ~1 ms de intervalo desde o botão do mouse (`root.get_image`) | 1º quadro: fundo; depois o popup COMPLETO de uma vez (nenhum quadro parcial), na 1ª e na 2ª abertura; a 1ª é 20-140 ms mais lenta (criação da janela nativa/polish), mais lenta ainda com a pasta de 20000 itens |

Eventos X do popup (monitor em `SubstructureNotify` da raiz): a 1ª abertura cria a janela nativa com o tamanho do QMenu ainda oculto (por ex. 190x30), faz
`ConfigureNotify` para o tamanho final e SÓ ENTÃO `MapNotify`; a 2ª cria já no tamanho final. Nenhuma abertura redimensiona/move depois do `MapNotify`
(inclusive ···, cujo `showEvent` chama `move()`: a posição de Qt já é a final), então o compositor sempre recebe o quadro do tamanho certo. A janela é nova a cada
abertura (Qt destrói a nativa ao esconder).

Observações que NÃO são o bug: o 1º clique logo após o mapa pode errar o botão quando o driver usa a origem da janela com a margem de sombra de 24 px
(artefato de coordenada, a janela transita 1968x1088 -> 1920x1040); a linha «Lixeira» do painel de navegação aparece depois da partida (ela é sondada de forma
assíncrona), sem relação com os menus.

### O que continua sem cobertura (por isso nenhuma correção)

- GPU real do compositor do usuário (Cogl/GL por hardware): aqui só software. Um defeito de textura da janela OR no primeiro mapa de uma janela criada
  com tamanho diferente do final só apareceria lá; o app já entrega Create -> Configure -> Map nessa ordem, sem nada depois do Map.
- vários monitores/escala de painel (Xephyr não expõe saídas RANDR reais) e o ibus real em execução.
- a captura original do usuário (não chegou).

Se o defeito voltar a acontecer: pedir a captura e `xwininfo -root -tree` com o dropdown cortado aberto (tamanho X da janela do popup vs o que está pintado)
e o resultado de `xprop -root _NET_WORKAREA`; isso separa «popup menor que o conteúdo» (nosso) de «textura do compositor» (muffin).

Os drivers (Xephyr + muffin/cinnamon + barramento privado + XTEST + captura rápida) ficam em `.state/fd2/` do worktree (não versionado): `up.py :N muffin|none`,
`drv2.py`, `one.sh`, `mon.py`.

## Terceira rodada: a foto do usuário

A foto do celular (`.state/p8/w45/dropdown-foto-celular.jpg`, dentro do repositório principal) mostra o menu «···» com **nada selecionado** (na barra só «Colar»
está aceso; Renomear, Compartilhar e Excluir estão apagados; as duas rodadas anteriores testaram exatamente este estado). O popup tem **190 x ~30 px lógicos**
(a razão popup/texto «Fixar no Acesso rápido» na foto é a mesma de 190/119 do app, não de 224/119 nem de uma linha cheia de 42 px) e mostra só a primeira
linha («Fixar no Acesso rápido»; sem seleção o «Compactar para arquivo ZIP» fica oculto). 190 x 30 é o tamanho do `QMenu` **antes de ser mostrado pela
primeira vez** (100 x 30 de widget filho, levado a 190 pela largura mínima): o popup da foto está no tamanho da janela nativa recém-criada, com a posição final
(borda direita no botão) e com o conteúdo já preenchido pelo `aboutToShow`. O menu completo desse estado mede 190 x 220.

Causa (medida; Qt 6.8.3, monitor `SubstructureNotify` da raiz, app Debug do HEAD): «···» é o único dropdown que o app mexe no `showEvent` (`move()` para
alinhar à direita do botão). Nesse instante o widget já é «visível» mas a janela nativa ainda tem o tamanho de criação; `QWidgetPrivate::setGeometry_sys`
(widget visível, só posição) chama `QWindow::setPosition`, que envia ao X a posição final **com o tamanho velho**. Sequência X da 1ª abertura:

| abertura | eventos X da janela do popup |
|---|---|
| ··· antes da correção, 1ª | `Create 190x30` -> `Configure 488,138 190x30` (tamanho VELHO) -> `Configure 488,138 190x220` -> `Map` |
| ··· 2ª | `Create 488,138 190x220` -> `Map` |
| Novo / Classificar / Visualizar, 1ª | `Create 100x30` -> `Configure final` -> `Map` (uma só configuração) |
| ··· depois da correção, 1ª | `Create 190x30` -> `Configure 488,138 190x220` -> `Map` |

Ou seja, só a 1ª abertura de «···» entregava ao compositor/Qt uma geometria intermediária de 190 x 30, que é exatamente o que aparece na foto. O Qt tem
compressão de `ConfigureNotify` consecutivos (`QXcbConnection::compressEvent`) e `processGeometryChangeEvent` aplica o último evento lido; um compositor/GPU
mais lento que o Xephyr deste ambiente pode ler a geometria velha isolada (corrida de leitura), por isso nenhuma das reproduções locais (metacity, muffin,
Cinnamon, software GL) mostrou o corte. **Não foi reproduzido o corte visual**; o que foi provado é a configuração intermediária errada e que ela some.

Correção: `ExplorerMoreMenu::place()` roda em `setVisible(true)`, com o widget ainda escondido (o `QWidget::move` só marca a posição pendente e o `show_sys`
envia UMA configuração com a geometria final). Mesma posição e mesmo tamanho de antes (largura, margens, estilo e alinhamento à direita do botão não mudam).

Teste: `moreMenuFirstOpeningShowsEveryRow` (em `dropdown-first-dpr1|15|2`): «···» sem seleção, com pasta, arquivo, pasta+arquivo e imagem (extras da barra no menu) em
1104 e 760 px, claro e escuro. Exige todas as linhas esperadas, tamanho == `sizeHint`, nenhuma linha fora do popup e nenhuma sem tinta, 1ª == 2ª abertura (linhas,
geometria, pixels), posição medida (borda direita no botão, 2 px abaixo da barra) e que o popup **não receba `Move`/`Resize` depois de ficar visível** (esta
última é o que fica vermelha no código antigo; as demais passavam, porque offscreen o corte não aparece).

Se o corte ainda aparecer depois desta correção, pedir ao usuário, de um terminal, com o dropdown aberto: `sleep 5; xwininfo -root -tree` e
`xprop -root _NET_WORKAREA`, e o resultado de `xdpyinfo | grep -i composite` (o tamanho X da janela do popup vs o que está pintado separa «nosso» de «textura do compositor»).

## Teste

`tests/dropdownfirst/tst_dropdownfirst.cpp` (ctest `dropdown-first-dpr1|15|2`): janela NOVA por dropdown, clique de ponteiro real no QWindow
(`QTest::mousePress(QWindow*, ...)`; o `QToolButton` abre o menu por `QMenu::exec`, então o estado é lido de um timer dentro do laço aninhado),
compara tamanho, sizeHint, linhas e pixels da 1ª com a 2ª abertura, claro/escuro. Hoje passa (nada a corrigir foi achado); fica como guarda do invariante.
`DROPDOWN_SHOTS=<dir>` grava as capturas; `DROPDOWN_SETTLE_MS=1` abre sem esperar a janela assentar.

Nota do teste: as três entradas `dropdown-first-dpr*` agora rodam com a tela offscreen de `tests/textfit/offscreen-dpr<N>.json` (como as outras suítes de DPR).
Com a tela offscreen padrão (800x600 dispositivo) o `dropdown-first-dpr2` falhava em «Classificar»: «size 400x380 hint 540x380», isto é, o popup era
limitado pela tela de 400 px lógicos, não por um defeito do menu (com a tela de 1920x1080 o popup é 273x412 no DPR 1 e no DPR 2, 1ª = 2ª).
