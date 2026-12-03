# Ejetar na barra de comandos (onda 35)

Pedido do usuário: «o caso do hd externo é uma mídia ejetável e não apareceu o botão "ejetar" na barra superior de ferramentas como no Windows».

Fonte medida: `.state/p8/w33-ref/eject-commandbar.{md,json}` (Windows 11 26H2 b26300, pt-BR, 1440x900, 96 dpi; UIA + capturas; USB virtual de 128 MB, unidade de CD com e sem disco,
C:, unidade de rede). O JSON está copiado byte a byte para `tests/commandbar/eject-commandbar.json` (sha256 fixado em `tst_commandbarmodel.cpp`): **o JSON é a fonte da verdade**.

## A regra implementada (`pcmanfm/explorercommandbarmodel.cpp`)

«Ejetar» fica na barra, entre «Visualizar» e «···» (79 px, habilitado sempre, sem seta), só em dois casos:

* **Este Computador com EXATAMENTE UMA unidade ejetável selecionada** (USB/cartão/HD externo ou CD);
* **na RAIZ de uma unidade ejetável, SEM nenhum item selecionado**.

Nunca: Este Computador sem seleção, C:/disco do sistema/disco fixo, unidade de rede (a ação dela é «Desconectar unidade de rede», no «···»), duas ou mais unidades
(mesmo ambas ejetáveis), item selecionado na raiz, qualquer subpasta, Início/Rede/Lixeira. Escuro = claro.

Divisores: depois de «Visualizar» e depois de «Ejetar» (o divisor antes de «···» sem Ejetar já existia). Tooltip do Windows: «Ejetar ou remover a unidade ou dispositivo selecionado.»
Ícone: triângulo contornado sobre uma barra (azul de destaque); em Clean/Windows o `eject` medido (`icons/clean/svg/eject.svg`), em Fluent o desenho próprio `CommandGlyph::Eject`.

### Janela estreita
Ejetar é o PRIMEIRO a sair (entre 925 e 900 px; o modelo sai em ≈910; com o padding pedido pelo usuário, ver «Pedido do usuário: padding esquerdo», sai em 923 de janela / 926 de barra) e vira o PRIMEIRO item do «···»; depois, na ordem medida: Visualizar (≤800), Classificar (≤640), Excluir (≤560),
Compartilhar (≤480) — o modelo agora recua um de cada vez (antes: Classificar+Visualizar juntos, Compartilhar+Excluir juntos). A janela do app tem mínimo de 760 px.

### Menu «···»
Para um disco removível (USB/HD externo, não CD) selecionado em Este Computador OU na raiz dele sem seleção: «Otimizar» e «Formatar», **esmaecidos** («… (indisponível nesta versão)»):
formatar é destrutivo e otimizar (TRIM) exige ferramenta privilegiada. NÃO implementados: «Limpeza»/«Otimizar»/«Formatar» para C: e «Otimizar» para unidade de rede, «Desfazer» (o app não tem).

## De onde vem «ejetável» (Linux)

`ExplorerComputerSource` (GVolumeMonitor): `canEject = g_volume_can_eject`, **ou** (disco removível E montado E `g_mount_can_unmount`). O HD externo do usuário é `is_removable=1` mas
`can_eject=0`/`can_stop=0` (caixa USB sem desligar a energia): só o GIO `can_unmount`. Sem a segunda cláusula ele nunca teria «Ejetar» (nem no menu de Este Computador, nem no painel). A ação,
nesse caso, é desmontar (o `eject` da fonte e o menu do painel já caíam em `unmount`). Rede: `canDisconnect`, nunca `canEject`.
A pasta atual → unidade: `explorerejecttarget.{h,cpp}` (a raiz montada mais profunda que contém a pasta; o volume do sistema, os não montados e os discos fixos nunca são alvo).
Este Computador → a(s) unidade(s) selecionada(s) da página.

## A ação
O botão chama `ExplorerComputerSource::eject(id)`, a MESMA chamada do menu de contexto de Este Computador: imediata, sem confirmação (como o Windows), assíncrona (GIO; a interface não trava).
Falha (unidade em uso etc.): a caixa «Problema ao Ejetar…» que o app já usa (`ExplorerNetErrors`, pelo apresentador da aba) — o texto vem do erro do GIO/libfm.
Sucesso: o Windows FECHA a janela que estava dentro da unidade; aqui a aba atual vai para Este Computador (fechar a última janela encerraria o app).
O app mantém uma fonte por janela (GIO sem consultas de capacidade), criada na primeira pasta; nada monta/desmonta/ejeta sozinho.

## Não medido / não feito
* **CD vazio** (sem GVolume): o Windows mostra Ejetar; a fonte GIO ainda não ejeta uma `GDrive` sem mídia (o botão não aparece para ela).
* Escuro/outras escalas do limiar de largura; o clique de Ejetar do CD; «Continuar»/«Tentar novamente» do diálogo «em uso» (o app mostra a caixa de erro e o «Tentar novamente»).
* Uma USB real pode ser Fixed/Removable no Windows conforme o dispositivo (ressalva do JSON); aqui o critério é GIO.
* O painel de navegação: ver abaixo.

## Painel de navegação
O menu de contexto do painel já tem «Ejetar» para unidade óptica e removível (`explorernavmenu.cpp`: tabelas `kOptical`; USB = tabela local + Ejetar depois de Formatar, que é a posição medida) e agora também
para o HD externo cujo GIO diz `can_eject=0` (a mesma regra `explorerVolumeEjectable`). O Windows lista a USB DUAS vezes no painel (filha de Este Computador e item de topo das mídias removíveis); o painel do app
lista as unidades só como filhas de Este Computador. Documentado, não alterado.

## Testes
* `commandbar-model` (`tst_commandbarmodel.cpp`): hash do JSON, 21 células de situação (ordem, larguras, divisores, habilitado, Ejetar sim/não), Otimizar/Formatar do «···», a janela estreita (8 larguras x 3 casos) e a regra nomeada.
* `commandbar-eject` (`tst_commandbareject.cpp`, só FONTES FALSAS): o resolvedor, a regra do volume (GIO), a janela real (raiz sem seleção, com item, subpasta, disco fixo, rede, CD, Este Computador com 1/2/todas as unidades),
  posição/divisores, clique = uma chamada `eject(id)` sem travar, falha = caixa da aba, «···» estreito/largo, aba dentro da unidade vai para Este Computador.
* Mutações: sem a regra (Ejetar nunca), sem `ejectable` (aparece para o disco do sistema/rede), sem «uma unidade», sem «raiz», sem «nada selecionado», sempre desabilitado, resolvedor aceitando rede, regra do volume sem o USB.

## Pedido do usuário: padding esquerdo do botão (+14 px)

Pedido: «em anexo, como está hoje e como quero que fique» (duas capturas 251x65, tema escuro, do trecho `Visualizar ⌄ | Ejetar | ···`). Medidas das capturas (colunas de tinta, px):

| | divisor 1 | ícone | texto | divisor 2 | pontos |
|---|---|---|---|---|---|
| Hoje | 71 | 82-96 | 102-131 | 155 | 169-184 |
| Quero | 71 | 96-110 | 116-145 | 169 | 183-198 |

Ou seja: o ícone passa de 11 para 25 px depois do divisor 1, o texto termina 24 px antes do divisor 2 (hoje 24: igual) e os pontos ficam a 14 px do divisor 2 (hoje 14: igual). Só o botão Ejetar ganha ~14 px à ESQUERDA; Visualizar,
o chevron e os pontos não se mexem; altura, cor e ícone iguais. (Observação: o Windows da VM tem o botão com 79 px e o ícone a 13 px da borda do botão, ou seja ~20 px depois do divisor; o desejado pelo usuário, 25 px, é
deliberadamente um pouco mais folgado que a VM. É a ÚNICA diferença do Ejetar em relação ao JSON medido.)

**Causa.** Um `QToolButton` com ícone ao lado do texto empacota o conteúdo a partir do padding esquerdo; a largura mínima (`setMinimumWidth(measuredWidth)` = 79 px, a largura da VM) só cria folga à DIREITA
(sizeHint 73 → 6 px de sobra, mais os 5 px de padding direito e a folga do texto: 21 px entre o fim do texto e a borda do botão, 9 px entre a borda e o ícone). Os botões com medida própria da barra ganharam um `padding-left`
por objeto na folha de estilo (Novo 7, Classificar 11, Visualizar 12, Detalhes 7); o Ejetar nunca teve o seu e herdava os 5 px do `QToolBar#explorerCommands QToolButton`. A causa é, portanto, DESTE botão (a regra
genérica de 5 px é a mesma dos demais; os outros botões contextuais — Esvaziar Lixeira, Restaurar, Girar, Definir como fundo, Extrair tudo — não foram medidos contra a VM quanto ao padding e NÃO foram tocados).

**Correção** (`pcmanfm/explorerchrome.cpp`, regra `QToolButton#explorerEject { padding-left:… }` e o token `@ejectPaddingLeft@` = 5 + 14 = 19 px; `pcmanfm/explorercommandbarmodel.{h,cpp}`): a constante
`kEjectPaddingLeftAskedByUser = 14` («padding esquerdo pedido pelo usuário») e `measuredWidth(Eject) = kEjectMeasuredWidth (79, do JSON) + 14 = 93`. O JSON da VM (sha256 fixado) não mudou: `tst_commandbarmodel` compara as
larguras do JSON e soma a constante apenas ao Ejetar.

Antes/depois (px lógicos; coluna da tinta do `grab()` da barra a 1440 px, DPR 1; os números a DPR 1,5/2 em px de dispositivo estão na saída do teste):

| | divisor 1 | ícone | fim do texto | divisor 2 | pontos | largura do botão |
|---|---|---|---|---|---|---|
| antes | 635 | 646 (+11) | 695 (d2 − 24) | 719 | 733 (d2 + 14) | 79 |
| depois | 635 | 660 (+25) | 709 (d2 − 24) | 733 | 747 (d2 + 14) | 93 |

**Janela estreita.** A largura do botão sobe 14 px, então o limiar sobe 14 px: o modelo (largura da barra) tira o Ejetar abaixo de 927 (antes 913); na janela real o Ejetar fica na barra até 924 px de janela e sai em 923
(antes ≈910). A VM mantém o Ejetar em 925 e o tira em 900 (limiar exato não medido, entre os dois): o app continua com o Ejetar ainda na barra no ponto de 925 da VM por 1 px de janela; a ordem de saída (Ejetar primeiro, depois Visualizar ≤800…) não muda.

Testes: `commandbar-eject-padding-dpr{1,15,2}` (slot `ejetarHasTheLeftPaddingTheUserAskedFor`, varredura de pixels do `grab()` claro e escuro, em Este Computador e na raiz da unidade: ícone = divisor 1 + 25, divisor 2 = fim do texto + 24, pontos = divisor 2 + 14,
tolerância ceil(DPR) px, largura 93, mesma altura de Visualizar); `commandbar-model` (largura do JSON + constante; presente em 927, ausente em 926/913/900). Mutações: sem o `padding-left` (ícone volta a +11: vermelho nos 3 DPR) e sem
os +14 na largura mínima (divisor 2 a 18 px do texto; model: 7 falhas). Os 29 `grab()` do `commandbar-window` (imagem, zip, pasta, Início, Este Computador, 760-1440 px, claro/escuro) ficam idênticos byte a byte antes/depois.
