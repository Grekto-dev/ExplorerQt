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
Ejetar é o PRIMEIRO a sair (entre 925 e 900 px; o modelo sai em ≈910) e vira o PRIMEIRO item do «···»; depois, na ordem medida: Visualizar (≤800), Classificar (≤640), Excluir (≤560),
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
