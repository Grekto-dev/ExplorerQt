# Início da barra de endereço (onda 23)

Pedido (onda 22b, `.state/agents/p8-user-requests.md`): comparar `ref-barra-endereco-A.png` (Windows: botão de casa, chevron `›` com placa de hover, texto `Início`) com `ref-barra-endereco-B.png`
(app: o atualizar ao lado, uma caixa com casa + `Início` e o `›` DEPOIS do texto) e igualar. O texto do app SAÍA com acento (`Início`, conferido ampliado a 6×); a diferença era a ESTRUTURA.

## Medição (VM, `.state/p8/w23-ref/address-start/{RESUMO.md,MANIFEST.md}`, 96 dpi, claro e escuro)
Cenas: Início, A\B, Este Computador (+ Downloads/Documentos de apoio). Por elemento: retângulos (UIA e pixels), cores normal/hover/pressionado, glifos, flyout, modo de edição,
tooltip, clique no ícone. Resumo (px do convidado; caixa da barra x=209, 32 de altura):

| | Windows |
|---|---|
| ordem | `[ícone 16 px em +13] [chevron em placa 26×24 em +38] [rótulo em +64: 9 + texto + 9] [chevron 24×24 se o rótulo tem subpastas] …` |
| Início | `casa › Início`, **sem** chevron depois do nome (`Início` 52×24) |
| Este Computador | `monitor › Este Computador ›` |
| pasta comum / A\B | `monitor › Este Computador › Windows (C:) › Usuários › … › B` (o ícone raiz é sempre o mesmo e é seguido do seu próprio chevron) |
| Atualizar | **à esquerda** da caixa (x=163, 32×32), igual ao app: não era diferença |
| ícone | imagem inerte: sem placa de hover, sem estado pressionado, **clicar não navega**, sem tooltip |
| chevron (1º e dos rótulos) | placa 26×24 / 24×24, glifo `›` 5×8; hover escuro +13, claro −9; pressionado +7 / −6; **sem tooltip**; aberto: placa na cor de pressionado e glifo `v` |
| flyout do 1º chevron | lista de locais (filhos do Desktop do shell): Início, Galeria, OneDrive, Área de Trabalho, Documentos, Downloads, Imagens, Músicas, Vídeos, pedro… (10 visíveis, rola); 259 px, `#2C2C2C`, passo 32, texto a 16 px, cantos ≈ 8 |
| modo de edição | Início: o campo mostra `Início` **selecionado**; pasta/Este Computador: o caminho/nome, cursor no fim sem seleção; sublinhado 2 px `#4BC0FC`; texto a 11 px da borda |

## O que o app fazia (antes) e passou a fazer
* Antes: Início = UM botão `[casa][Início][›]` (chevron depois do nome, na placa do rótulo); Este Computador = `[monitor][Este Computador][›]`; clique no `›`: nada (sem flyout); campo de edição: `home:///`.
* Agora (`pcmanfm/explorerbreadcrumb.*`, `exploreraddressicon.cpp`, QSS em `explorerchrome.cpp`): o primeiro crumb de **Início** e **Este Computador** (propriedade `explorerLead`) é
  `[ícone 16 em +13][chevron em +38, placa 26×24, grupo próprio][nome em +64 (9 + texto + 9)]`; Início **sem** chevron depois do nome; Este Computador com o `›` depois (como o Windows).
  Zonas: `Icon` (seta, sem placa, não tinge a barra, clique = comportamento anterior do crumb: vai à própria página), `Lead` (hover/pressionado/aberto, solta dentro abre o flyout, não navega),
  `Label` (o resto, como sempre). O hover do nome contorna só o chevron do próprio item (igual a antes); o chevron inicial é independente (nada é contornado em volta dele).
* Flyout do chevron inicial (`BreadcrumbBehavior::leadPlaces`): Início, Área de Trabalho, Documentos, Downloads, Imagens, Músicas, Vídeos, a pasta do usuário, Este Computador, Rede, Lixeira.
  **INFERIDO**: o Windows lista os filhos do Desktop (só as 10 primeiras linhas foram vistas); Galeria e OneDrive não existem aqui. Mesmo estilo do flyout de subpastas (`CrumbFlyout`).
* Campo de edição em Início/Este Computador: mostra o NOME (selecionado) em vez da URI; Enter no nome intacto volta à página.
* Sem tooltip no ícone nem no chevron (o app já não tinha; guardado por teste).

## Não mudou (de propósito) / lacunas declaradas
* Crumbs de pastas comuns do app (raiz `/` com ícone-só + chevron de 24; `paintSegment` para os demais) **não mudaram** (`folderStartIsUnchanged`: 69 px). O Windows mostra `monitor › Este Computador › Windows (C:) ›`
  no começo de TODO caminho; o app mostra o caminho Linux a partir de `/`. Alinhar a raiz `/` ao 64 px do Windows (13 + 16 + 9 + 26) ficou de fora para não mexer nas larguras de
  `tst_addressbar`/`tst_bars`: **LACUNA**.
* Modo de edição em pastas: o app seleciona o caminho todo (testes existentes dependem disso); o Windows (medido) deixa o cursor no fim sem seleção. **LACUNA**.
* RTL: o crumb inicial é espelhado pelas mesmas constantes, sem medição do Windows (**INFERIDO**).
* O ícone (casa colorida no Fluent, silhueta no tema Windows) não mudou.

## Testes
`tests/chrome/tst_addressstart.cpp` (CTest `explorer-addressstart`, `-dpr-1.5`, `-dpr-2`; os de ponteiro só a DPR 1): estrutura e posições por pixel (ícone, chevron 5×8 centrado em +51, nome a +74, nada depois),
hover/pressionado/placa 26×24 em claro e escuro, ícone inerte, clique no chevron abre o flyout e escolher `Este Computador` navega, campo de edição, raiz `/` inalterada. RED desligando a propriedade
`explorerLead`: 5 de 7 falham (`.state/w23-red-addressstart.log`); GREEN depois. Capturas: `ADDRESS_START_SHOTS=<dir>`.
