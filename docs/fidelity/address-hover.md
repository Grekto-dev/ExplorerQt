# Barra de endereço: placas de hover/pressed, chevron final e Subir dos lugares virtuais (onda 32)

Pedido do usuário (com dois recortes do nosso app): «também precisamos corrigir o tamanho dos botões desenhados no hover na barra de endereço». Referência: medição na VM
Windows 11 26H2 (pt-BR, 96 dpi), `.state/p8/w32-ref/hover-plates.md` e `address-bar-by-folder.md` (capturas em `full/hv-*`, `full/hv2-*`, `full/ab-*`).

## 1. O defeito medido (antes) e o corrigido (depois)

Ponteiro REAL (XTEST) em Xephyr privado, janela 1120x650, fundo da linha `#1a2128` (escuro) / `#f0f5fa` (claro); `.state/w32-cap.py`, `.state/w32-shots/xephyr/`.

| | antes (base ba85c080) | depois | Windows |
|---|---|---|---|
| Voltar/Avançar/Subir/Atualizar, forma | **24 x 36**, cantos RETOS (x = botão + 12, y = linha − 2) | **32 x 32**, raio 4, centrada no glifo, 8 px abaixo do topo da linha | 32 x 32 = UIA, raio ~4 |
| cor, escuro hover | `#363636` OPACA (+28/+21/+14 sobre o fundo) | +13 sobre o fundo (branco 6 %) | +12/+13 |
| cor, escuro pressed | `#404040` opaca | +9 (branco 4 %) | +8 |
| cor, claro hover / pressed | `#e7edf0` / `#dfe6ea` opacas | −9 / −6 (preto 3,6 % / 2,4 %) | −9 / −6 |
| DPR 1,5 / 2 | idem (24 x 36) | 32 x 32 | — |

Causa: o botão é um slot de 48 x 36 (passo de 48 px) e a placa era feita com bordas laterais transparentes de 8 px mais `background-clip:padding`; o QSS pintava só o miolo
do botão (menos o padding de 5 px da folha geral) e na altura inteira do slot. Agora o botão fica com `border:0; padding:0; margin:2px 8px` e a placa é a caixa de 32 x 32
no centro do slot (`ExplorerAnimation::styleButton`), com a cor como SOBREPOSIÇÃO translúcida (`rgba(255,255,255,15|10)` / `rgba(0,0,0,9|6)`; o fundo é o Mica da linha, que muda
com o papel de parede: alfa, não hex). O botão «Menu avançado» (40 x 40, deliberado, bars-alignment.md §L) usa a mesma sobreposição.

Posição horizontal: a placa do Voltar começa em x = 12 da janela (Windows: 19 — a janela do Windows tem 7 px a mais à esquerda; o passo de 48 px, o tamanho e a centralização no glifo
são os medidos). Não alterado nesta onda (não pedido; ver `bars-alignment.md`).

## 2. Migalhas

Já tinham: placa do texto e do chevron separadas, contorno de 1 px em todo o controle quando qualquer parte tem hover, ícone do primeiro item inerte (sem hover nem pressed, cursor de
seta) e a placa de 26 x 24 do chevron que o segue. Nesta onda os valores passam a ser os medidos: hover 6 % / 3,6 %, pressed 4 % / 2,4 %, o contorno = a cor do hover (antes 6,4 / 3,8 / 5,4 %,
dentro de 2 níveis). Medido na VM (Usuários 544..639): texto 544..614 + chevron 615..638 (24 px), o contorno nas bordas do controle (+12/+13) e a metade pressionada com a cor do pressed (+7/+8)
inclusive na sua borda, a outra metade só com o contorno do hover.

**O chevron da última migalha TEM placa** (divergência com a nota do pedido). `hover-plates.md` diz «chevron final sem hover e sem placa», mas o próprio dado (`data/hv2-*-plates.json`,
`hv2-dark-fix-chev-hover.png`) mostra o contrário: a última migalha (`w32-fix`, UIA 726..813) é um SplitButton como as outras, com chevron próprio que acende (789..812); o que
NÃO acende é o `›` medido em x ≈ 822, que está além do controle (a área vazia da caixa, que entra no modo de edição). Mantido: a última migalha com subpastas tem chevron + placa + o menu de subpastas.

Não existe «Locais recentes»/histórico dentro da caixa nem em Voltar/Avançar na VM (só o `›`). No app também não existe esse botão: Voltar/Avançar só têm o menu de contexto
(clique direito) com o histórico, que continua. Nada foi removido.

## 3. Chevron final por lugar (address-bar-by-folder.md)

`[ícone] › Lixeira`, `[ícone] › Rede`, `[ícone] › Início`, `[ícone] › Galeria`: SEM chevron depois do nome; Este Computador, Imagens, Downloads, Documentos, Área de Trabalho,
Músicas, Vídeos e as pastas físicas: COM. O app abria a Lixeira e a Rede com o `›` (o agente anterior copiou o de Este Computador); agora o nome da Lixeira e da Rede fica sem chevron
quando é a ÚLTIMA migalha (`explorerNoChevron` em `ExplorerAddressIcon::apply`, lido por `BreadcrumbBehavior::refresh` só para a última), como já era o Início. Dentro da Lixeira
(`trash:///pasta`) o nome tem seguinte e mantém o chevron (é ele que o separa da pasta). A Galeria não existe como lugar do app.

## 4. Subir (Alt + Seta para Cima)

UIA (`ab-dark-cheia.json`): em Este Computador, Rede, Início, Galeria e Lixeira o botão se chama `Até "Área de Trabalho" (Alt + Seta para Cima)` e está habilitado; em Imagens, Downloads,
Documentos, Músicas e Vídeos também («Área de Trabalho»: lá as pastas conhecidas são filhas virtuais da área de trabalho); na própria Área de Trabalho é `Até um nível (...)`, DESABILITADO.
Em pasta física comum o nome é o da pasta-pai (`Até "Público"`, `Até "Este Computador"` para `C:\`).

No app (antes): Subir ficava DESABILITADO em Início, Este Computador, Lixeira e Rede (o pai de `trash:///`, `network:///`, `computer:///`, `home:///` não existe). Agora, nesses quatro lugares
(raiz do lugar, não uma pasta dentro da Lixeira), Subir vai à Área de Trabalho do usuário (`QStandardPaths::DesktopLocation`, só se existir e for local) e o tooltip e o nome acessível dizem
`Até "<nome da pasta>" (Alt + Seta para Cima)`; sem Área de Trabalho utilizável, fica como antes. Pastas físicas: nada mudou (o pai do sistema de arquivos, tooltip «Uma pasta acima»);
a regra «pastas conhecidas sobem para a Área de Trabalho» do Windows NÃO foi copiada (no Linux `~/Imagens` é filha de `~`). O tooltip dinâmico com o nome do pai para pastas físicas
(`Até "Público"`) NÃO foi feito (nomes de raiz/pai no Linux não foram medidos). Não medido: Galeria (não existe no app), Subir com o histórico do Windows.

Cadeia nova (contexto `PCManFM::MainWindow`): `Até "%1" (Alt + Seta para Cima)` = «Up to "%1" (Alt + Up Arrow)» (en/en_GB regenerados; lote `todo7.json` em `.state/i18n-todo`).

## 5. Testes

`tests/chrome/tst_navhover.cpp` (`explorer-navhover`, `-dpr-1.5`, `-dpr-2`; ponteiro real: `QTest::mouseMove/mousePress` na QWindow, não os overloads de widget):

* `buttonPlatesAre32x32WithRadiusAndTheMeasuredOverlay`: bbox da placa 32 x 32 (±1 px físico), topo 8 px abaixo do topo da linha, centro = centro da tinta do glifo (±1,5), cor = o fundo
  + 6 % branco / −3,6 % preto (±2), raio (canto vazio, linha 0 recuada ~2 px, borda preenchida 4 px adiante), pressed 4 % / 2,4 % com a mesma caixa; claro e escuro.
* `aDisabledButtonLightsNothing`; `crumbPartsLightSeparatelyAndTheControlIsOutlined` (texto e chevron separados, contorno de todo o controle, encontro das placas 24 px antes do fim, pressed 4 %;
  migalha do meio e a última); `theFirstItemIconHasNoPlateButItsChevronHas` (ícone inerte em 4 posições, hover e pressed; chevron 26 x 24 em +38); `theFinalChevronFollowsTheMeasuredTable`;
  `upFromAVirtualPlaceGoesToTheDesktop` (habilitado, tooltip e nome acessível, destino).
* RED na base (DPR 1): placa 24 x 36 (`plate 24 x 36, want 32 x 32`), Subir desabilitado nos quatro lugares, chevron presente em Lixeira e Rede. GREEN depois (22/22 nos três DPR).
* Mutações que derrubam: placa 28 x 28; botão sem raio; hover no ícone do primeiro item (a zona do ícone vira a do chevron); chevron final sempre pintado (6 linhas).
