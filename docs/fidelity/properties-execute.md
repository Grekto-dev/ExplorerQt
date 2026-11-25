# Propriedades › Segurança › «Executar» (fase 8, onda 5, item A)

Pedido do usuário (2026-11-25): «na aba "segurança" das propriedades, criar uma opção chamada "Executar" e um checkbox "Permitir execução do arquivo como um programa"».

Implementação: `pcmanfm/explorerproperties.{h,cpp}` (`execStateOf`, `execApply`, `execAggregate`, `execEligibility*`, `setExecutable`, o grupo `propsExecute*` do
`PropertiesDialog`). Testes: `tests/properties/tst_explorerproperties.cpp` (`execute*`), `tests/textfit/tst_textfit.cpp` (`propertiesExecuteGroup`, DPR 1/1,5/2 × fonte
100/120/150 %, claro/escuro, Clean/Fluent).

## Semântica (uma só definição)
O Linux não tem um «atributo executável» único: há três bits `x` (dono, grupo, outros). A caixa os resume assim:

- **Quem pode ler** = as classes (dono/grupo/outros) com o bit `r`; se **ninguém** lê o arquivo, só o dono conta.
- **Marcado (permitir)** = ligar `x` para cada classe que pode ler. Os bits `r`, `w` e sticky **não mudam**; setuid/setgid só mudam como descrito abaixo.
  Ex.: `0644 → 0755`, `0640 → 0750`, `0600 → 0700`, `0444 → 0555`, `01640 → 01750`. Não se dá execução a quem não podia ler (e não depende da umask).
- **A caixa nunca arma setuid/setgid novo para uma classe que antes não podia executar** (revisão de segurança). Semântica do kernel: `S_ISUID` age para uma classe assim que **o `x` dela**
  permite executar o arquivo (`04050` roda como o dono para o grupo, mesmo sem `x` do dono); `S_ISGID` só age com o `x` do **grupo** (sem ele é um marcador legado de trava). Ligar `x` por
  um clique **ativaria** esses bits para quem não podia rodar o arquivo (`04644 → 04755`, mas também `04744 → 04755` e `04754 → 04755`: um binário que só o dono/grupo executava passaria a rodar
  como o dono para qualquer usuário; `02754 → 02755`: o setgid passaria a valer para os outros). A caixa «Permitir execução do arquivo como um programa» nunca prometeu isso.
  Regra única, sobre os bits `x` **ganhos agora** (`next & ~mode & 0111`): `S_ISUID` é **limpo** quando o grupo ou os outros ganham `x` (o dono ganhar `x` não dá privilégio a ninguém: rodar como o dono sendo o dono);
  `S_ISGID` é **limpo** quando qualquer `x` é ganho e o `x` do grupo estará presente depois (membros do grupo, o dono ou os outros passariam a rodar com o grupo do arquivo).
  Exemplos: `04644 → 0755`, `04744 → 0755`, `04754 → 0755`, `04745 → 0755`, `04054 → 0055`, `04040 → 0050`, `04004 → 0005`, `04044 → 0055`, `02644 → 0755`, `02745 → 0755`, `02754 → 0755`, `06754 → 0755`.
  Preservado quando ninguém novo passa a executar: `04755`, `02755`, `04050` (nada a ligar), `04655 → 04755` (só o dono ganha `x`; grupo e outros já rodavam).
  Custo assumido: `04054 → 0055` perde o setuid que o grupo já usava; o conjunto de bits é do arquivo inteiro e não há como preservá-lo só para «a mesma classe» sem armá-lo para a nova. Quem quer o bit ativo
  para todos usa «Editar…» (escolha explícita). Optou-se por limpar em vez de pedir confirmação: a caixa é de um clique. Proibir (`x` desligado) nunca mexe neles.
  Testes: `executeStateTable` (linhas `04644`, `02644`, `06644`, `02745`, `04755`, `04744`, `04754`, `04745`, `02754`, `06754`, `04655`, `02654`, `01644`, `04040`, `04004`, `04044`, `06040`, `04050`, `04054`),
  `executeAllowedOnAFileWithInertSetuidDoesNotArmIt` (arquivo real, inclui `04744`, `04754`, `02754`, `04655`).
- **Desmarcado (proibir)** = desligar `x` de dono, grupo e outros (`0755 → 0644`). Os demais bits continuam.
- **Estado exibido**: *Desmarcado* quando não há nenhum bit `x`; *Marcado* quando toda classe que pode ler tem `x` (o que «Marcado» produz);
  **Parcial (tri-state)** em qualquer outro caso (ex.: `0744`, só o dono executa mas o grupo lê). Parcial não muda nada por si só: o botão Aplicar
  só habilita quando o usuário escolhe Marcado ou Desmarcado.
- É idempotente: marcar e ler de volta dá Marcado; desmarcar e ler dá Desmarcado.

## Comportamento na janela
- Reflete o estado **real** do arquivo (relido do disco ao abrir, depois de Aplicar/OK, depois de «Editar…» e depois de renomear).
- Entra no mecanismo existente: **Aplicar/OK** (nada é gravado ao clicar na caixa); Cancelar descarta. Erros de `chmod` são mostrados com o caminho
  (`prompts().error`), o diálogo **não fecha** no OK e a caixa passa a mostrar o que realmente está no disco (após falha parcial em vários itens: Parcial).
- **Não segue symlink**: o arquivo é aberto com `O_PATH|O_NOFOLLOW`, verificado como arquivo comum e alterado pelo descritor; um link trocado depois da
  verificação não redireciona a mudança. Um link simbólico mostra a caixa **desabilitada** («Um link simbólico não tem permissões próprias…»).
- **Desabilitada, com o motivo na dica (tooltip)**: pasta («Pastas não são executadas como programa…»), link simbólico, arquivo especial (FIFO, soquete…),
  sistema de arquivos somente leitura, arquivo de outro dono sem ser administrador («Somente o dono ou o administrador pode alterar permissões.»).
- **Arquivo somente leitura** (sem bit de escrita): o dono ainda pode dar execução; nenhum bit de escrita aparece (`0444 → 0555`).
- **Seleção múltipla**: a aba Segurança passa a existir também para vários itens locais, só com este grupo (o editor por classe é de um item de cada vez).
  O estado é o agregado dos itens aplicáveis (todos iguais → Marcado/Desmarcado; diferentes → tri-state). Pastas, links e itens de outro dono **são
  ignorados** e a dica diz quantos («2 de 3 itens não serão alterados (…)»). Sem nenhum item aplicável a caixa fica desabilitada.
- Uma escolha ainda não aplicada é descartada quando «Editar…» grava as permissões (a caixa passa a mostrar o novo estado real).

## Layout
Legenda «Executar» + linha fina + caixa com a legenda quebrando em mais de uma linha quando precisa (`ClassicCheck::setWrapWidth`; a caixa de 13 px fica na
primeira linha). Nada é cortado em nenhum DPR/escala de fonte (auditoria `tests/textfit` + `propertiesExecuteGroup`); a página rola quando a janela está
limitada à tela.

## Falhas explicadas (revisão de segurança)
- **Sem `/proc`**: a mudança é feita pelo descritor (`/proc/self/fd/N`, para não seguir um link trocado). Num sistema sem `/proc` montado o erro do `chmod` era
  «No such file or directory» (enganoso: o arquivo existe). Agora: «não foi possível alterar a permissão: o /proc não está montado (ele é necessário para alterar o arquivo
  sem seguir links simbólicos)». Teste `executeWithoutProcExplainsItInsteadOfSayingNoSuchFile` (gancho `setProcFdDirForTest`).
- **`chmod` aceito e sem efeito** (vfat, ntfs, alguns FUSE, que têm um modo fixo): depois do `chmod` o modo é relido e os bits `x` comparados; se não mudaram, o erro
  «o sistema de arquivos aceitou a mudança mas não aplicou a permissão de execução (comum em vfat, ntfs e alguns sistemas FUSE…)» aparece (o diálogo continua aberto e a caixa
  mostra o que está no disco). Teste `executeWarnsWhenTheFilesystemAcceptsChmodButKeepsTheMode` (gancho `setChmodForTest`).
