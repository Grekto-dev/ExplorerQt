# Primeiro item da barra de endereço: o mesmo x em todas as pastas (onda 36)

Pedido do usuário: «na imagem 1, vemos o ícone de monitor e setinha mais à direita do que na imagem 2 - queremos um padrão em todas as pastas» (imagem 1 = barra da Lixeira,
imagem 2 = a de uma pasta física, `/mnt`). Referência: VM Windows 11 (`.state/p8/w32-ref/address-bar-by-folder.md`, `address-bar-start.md`): o `FirstCrumbStackPanel` é o MESMO em toda
pasta (UIA 51 px de largura = ícone 16x16 em +13 e o chevron de 5x8 de tinta na placa de 26x24 em +38); o que muda de pasta para pasta é só o glifo.

## 1. A causa (medida, não suposta)

O primeiro crumb tinha DOIS desenhos:

* **lugares** (Lixeira, Rede, Início, Este Computador; ondas 23/33): `explorerLead` = ícone em +13, caixa do chevron de 26 px em +38, nome em +74 (a geometria do Windows);
* **pasta do sistema de arquivos**: o crumb `/` era um crumb comum, só o ícone, com padding de 9 px à esquerda e a caixa de chevron de 24 px na ponta direita de um botão de **69 px**
  (`address-bar-start.md`, «LACUNA»: a raiz `/` ficou de fora da onda 23). O chevron ficava 6 px mais à direita e a migalha seguinte (`mnt`) 9 px mais à direita que o nome de um lugar;
* **host remoto** (`sftp://`, `smb://`…): ícone + o nome do host + o chevron DEPOIS do nome (o texto em +161, o chevron já longe).

Além disso o ícone dos lugares ficava em +15 (o `QToolButton` desenha o ícone 2 px dentro do padding de 13 px), não nos +13 medidos no Windows.

## 2. Antes → depois (app real, `tests/chrome/tst_firstcrumb.cpp`, tema claro; o escuro dá os mesmos números)

Tinta em px FÍSICOS a partir da borda esquerda da caixa de endereço (`#explorerAddress`); ícone = silhueta do tema Windows (`setSilhouetteInFluentOverride(true)`, a do print do usuário);
chevron = 1º chevron (o do primeiro item); texto = 1ª coluna de tinta da 1ª migalha de texto; largura = a do botão do 1º crumb (px lógicos).

### DPR 1 (100 %)

| pasta | ícone | chevron | início do texto | largura do 1º crumb |
|---|---|---|---|---|
| Lixeira (`trash:///`) | 15..30 → **13..28** | 48..52 → **48..52** | 74 → **74** | 143 → **143** |
| Rede (`network:///`) | 15..30 → **13..28** | 48..52 → **48..52** | 74 → **74** | 129 → **129** |
| Início (`home:///`) | 16..29 → **14..27** | 48..52 → **48..52** | 74 → **74** | 116 → **116** |
| Este Computador (`computer:///`) | 15..30 → **13..28** | 48..52 → **48..52** | 74 → **74** | 146 → **146** |
| pasta do usuário (`~`) | 15..28 → **14..27** | 54..58 → **48..52** | 83 → **74** | 69 → **64** |
| subpasta (`/dev/shm/…/a/b`) | 14..29 → **13..28** | 54..58 → **48..52** | 83 → **74** | 69 → **64** |
| `/mnt` | 14..29 → **13..28** | 54..58 → **48..52** | 83 → **74** | 69 → **64** |
| raiz `/` | 14..29 → **13..28** | 54..58 → **48..52** | — → **—** | 69 → **64** |
| `sftp://host.invalid/srv/dados` | 15..30 → **13..28** | 37..133 → **48..52** | 161 → **74** | 176 → **204** |
| poucas migalhas (`/usr`) | 14..29 → **13..28** | 54..58 → **48..52** | 83 → **74** | 69 → **64** |
| muitas migalhas (10 níveis) | 14..29 → **13..28** | 54..58 → **48..52** | 83 → **74** | 69 → **64** |
| caminho longo, rolado ao início (migalhas colapsadas) | 14..29 → **13..28** | 54..58 → **48..52** | 83 → **74** | 69 → **64** |

Windows (96 dpi, UIA/pixels): ícone 16x16 em +13 (tinta ≈ +14..28), chevron 5x8 centrado em ≈ +50, rótulo em +64 (+9 de folga = texto em +73/74). Antes: lugares 15 / 48 / 74, pastas
14 / 54 / 83 (+6 no chevron, +9 no texto), host remoto 15 / (junto do texto) / 161. Depois: **todas 13 / 48..52 / 74** (a tinta do ícone muda de largura com o desenho: a casa tem 14..27).

### DPR 1,5 e 2 (px físicos)

| DPR 1,5 | ícone | chevron | texto |
|---|---|---|---|
| Lixeira (`trash:///`) | 24..45 → **21..42** | 72..79 → **72..79** | 112 → **112** |
| Rede (`network:///`) | 23..46 → **20..43** | 72..79 → **72..79** | 112 → **112** |
| Início (`home:///`) | 24..45 → **21..42** | 72..79 → **72..79** | 112 → **112** |
| Este Computador (`computer:///`) | 24..45 → **21..42** | 72..79 → **72..79** | 111 → **111** |
| pasta do usuário (`~`) | 22..43 → **21..42** | 81..88 → **72..79** | 124 → **111** |
| subpasta (`/dev/shm/…/a/b`) | 22..43 → **21..42** | 81..88 → **72..79** | 124 → **111** |
| `/mnt` | 22..43 → **21..42** | 81..88 → **72..79** | 125 → **112** |
| raiz `/` | 22..43 → **21..42** | 81..88 → **72..79** | — → **—** |
| `sftp://host.invalid/srv/dados` | 23..46 → **20..43** | 56..200 → **72..79** | 241 → **111** |
| poucas migalhas (`/usr`) | 22..43 → **21..42** | 81..88 → **72..79** | 125 → **111** |
| muitas migalhas (10 níveis) | 22..43 → **21..42** | 81..88 → **72..79** | 124 → **111** |
| caminho longo, rolado ao início (migalhas colapsadas) | 22..43 → **21..42** | 81..88 → **72..79** | 124 → **111** |

| DPR 2 | ícone | chevron | texto |
|---|---|---|---|
| Lixeira (`trash:///`) | 31..60 → **27..56** | 96..105 → **96..105** | 150 → **150** |
| Rede (`network:///`) | 30..61 → **26..57** | 96..105 → **96..105** | 150 → **150** |
| Início (`home:///`) | 32..59 → **28..55** | 96..105 → **96..105** | 150 → **150** |
| Este Computador (`computer:///`) | 31..60 → **27..56** | 96..105 → **96..105** | 148 → **148** |
| pasta do usuário (`~`) | 30..57 → **28..55** | 108..117 → **96..105** | 166 → **148** |
| subpasta (`/dev/shm/…/a/b`) | 29..58 → **27..56** | 108..117 → **96..105** | 166 → **148** |
| `/mnt` | 29..58 → **27..56** | 108..117 → **96..105** | 167 → **149** |
| raiz `/` | 29..58 → **27..56** | 108..117 → **96..105** | — → **—** |
| `sftp://host.invalid/srv/dados` | 30..61 → **26..57** | 75..266 → **96..105** | 322 → **149** |
| poucas migalhas (`/usr`) | 29..58 → **27..56** | 108..117 → **96..105** | 167 → **149** |
| muitas migalhas (10 níveis) | 29..58 → **27..56** | 108..117 → **96..105** | 166 → **148** |
| caminho longo, rolado ao início (migalhas colapsadas) | 29..58 → **27..56** | 108..117 → **96..105** | 166 → **148** |

(A tinta do texto varia ±1 px lógico pela bearing da 1ª letra: `R`, `N`, `H`, `T`, `d`, `m`, `s`, `u`.) No tema escuro os números são iguais, exceto ±1 px físico de arredondamento a DPR 1,5 nas
linhas «antes» de pasta.

## 3. O que mudou (e o que não)

* `exploreraddressicon.cpp::apply`: TODO primeiro crumb é `explorerLead`. Lugares: como antes. Raiz do sistema de arquivos (`/`): `explorerLeadFolders` = crumb só de ícone com largura FIXA de 64 px
  (13 + 51, `kLeadWidth`), ícone na caixa de 51 px à esquerda do conteúdo. Host remoto: o lugar-like (ícone + chevron próprio + nome do host + chevron das subpastas, como Este Computador).
* `explorerbreadcrumb.cpp`: na raiz `/` o chevron do grupo inicial É o chevron de subpastas do crumb (zona `Chevron`, mesma placa 26x24 em +38, o menu de subpastas ancora sob essa placa,
  `toggleFlyout`); sem subpastas, a região vira zona de ícone (inerte). O ícone da raiz segue sem hover/pressed e continua navegando para `/` ao clicar (como o ícone dos lugares: comportamento anterior do crumb).
  O menu de lugares do chevron dos lugares e o modo de edição não mudaram.
* `explorerchrome.cpp` (QSS): o lead com texto passa de `padding-left:13px` + caixa 57 para `11px` + caixa 59 (o ícone em +13, o texto em +74 como antes); `explorerLeadFolders` = `padding:0 0 0 13px`;
  a migalha logo depois da raiz `/` (`explorerAfterLead`) tem 4 px a menos de padding à esquerda (a placa dela começa onde acaba o grupo de 64 px, o texto 9 px depois, como o rótulo do Windows);
  RTL espelhado (INFERIDO, sem medição do Windows).
* Não tocados: placas de hover/pressed (`address-hover.md`), a janela de 32x32 de Voltar/Avançar/Subir/Atualizar, o modo de edição, a navegação por clique das migalhas, o botão «…» do estado
  de overflow (aparece à esquerda do primeiro item quando o caminho não cabe: 28 px; o primeiro item fica 28 px à direita, com a mesma geometria interna; sem medição do Windows).

## 4. Testes

`tests/chrome/tst_firstcrumb.cpp` (`explorer-firstcrumb`, `-dpr-1.5`, `-dpr-2`; claro e escuro): abre 12 naturezas de pasta (Lixeira, Rede, Início, Este Computador, `~`, subpasta, `/mnt`, `/`, `sftp://`,
poucas e muitas migalhas, caminho longo rolado ao início) e mede a tinta (ícone, chevron, texto) no grab; exige: tinta do chevron IGUAL à da Lixeira (tolerância 0 px físico a DPR 1; 1 px a 1,5/2), mesma
tinta do ícone entre pastas com o mesmo glifo, o ícone dentro da célula de 16 px em +13 e centrado, o chevron de 5x8 centrado em +50,5, o texto em +74 (±1 px lógico por bearing); o crumb `/` tem só ícone + chevron.
`FIRSTCRUMB_TABLE=<arquivo>` grava a tabela deste doc, `FIRSTCRUMB_SHOTS=<dir>` as capturas. `tst_addressstart::folderStartIsTheSameGroupAsThePlaces` (antes `folderStartIsUnchanged`, que fixava os 69 px
antigos) e a âncora do menu de subpastas em `tst_addressbar` (placa de 26 px) acompanham o novo padrão.

* RED na base (HEAD 597cf1ee + só o teste): falha nos 3 DPR, claro e escuro (chevron em +54 em vez de +48, texto em +83, host remoto em +161, ícone dos lugares em +15).
* Mutações que derrubam (DPR 1): lugares com +3 px de padding à esquerda (ícone em +16, texto em +77); caixa do chevron dos lugares +3 px; sem os 4 px a menos na migalha depois da raiz (texto em +78).
* GREEN: 4/4 nos 3 DPR; `explorer-addressstart*`, `explorer-navhover*`, `explorer-addressbar*` seguem verdes.

## 5. Capturas (`docs/fidelity/address-first-crumb/`)

* `real-pt_BR-light.png`, `real-pt_BR-dark.png`: o app real (pt_BR, Xephyr privado, DPR 1, ícone Fluent colorido) em Lixeira, `/mnt`, Este Computador, `~`, `/usr`, empilhados, 3x, com guias
  vermelha (ícone, +13), verde (chevron, +48) e azul (texto, +74) na mesma coluna.
* `test-silhouette-light.png`, `test-silhouette-dark.png`: as 12 naturezas do teste com a silhueta do tema Windows (a do print do usuário); locale do teste = inglês (`Recycle Bin`, `This PC`).

## 6. Incertezas

* As duas capturas do usuário são recortes sem origem; os números dele (/mnt: chevron +3..4 px e texto +3 px mais à direita que a Lixeira) batem na direção com os medidos aqui (+6 e +9 antes da correção
  no HEAD); a diferença de tamanho pode vir de um build instalado mais antigo.
* O glifo do tema Windows com os ícones baixados (camada Hayden) não foi capturado (sem cache local); a silhueta e o ícone Fluent usam o mesmo motor de ícone e a mesma caixa.
* Estado de overflow (`…`), RTL e o host remoto como «lugar» (chevron inicial lista os lugares, sem medição do Windows para Rede › host) não foram medidos no Windows.
