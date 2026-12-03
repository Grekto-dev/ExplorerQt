# Barra de comandos por natureza de pasta e seleção (onda 34)

Pedido do usuário: «navegue, na VM, pelas pastas do painel lateral esquerdo e note como a barra superior muda suas opções conforme a natureza da pasta
acessada; implemente a mesma coisa no nosso app».

Fonte medida: `.state/p8/w32-ref/commandbar-by-folder.{md,json}` (Windows 11 26H2 b26300, pt-BR, 1440x900, 96 dpi; UIA + capturas). O JSON está copiado
byte a byte para `tests/commandbar/commandbar-by-folder.json` (sha256 `72f77dde…8de5b`, fixado no teste): **o JSON é a fonte da verdade**.

## O que a medição diz

* Não há faixa nem abas contextuais: é UMA barra. Novo, Recortar, Copiar, Colar, Renomear, Compartilhar, Excluir, Classificar e Visualizar estão sempre ali
  (esmaecidos quando não se aplicam); só o conjunto à direita de «Visualizar» muda.
* A regra mora em `pcmanfm/explorercommandbarmodel.{h,cpp}` (só QtCore): entrada = natureza (`Place`: Folder, DriveRoot, Home, Gallery, Computer, Network,
  Trash), seleção (quantidade, pasta, só imagens, um .zip, pode renomear), Lixeira vazia/cheia, área de colagem e largura; saída = botões na ordem
  (texto, seta, habilitado, divisor, largura) e o que a largura manda para o «···».

## Matriz implementada (o que o app mostra)

| Natureza | Botões à direita de Visualizar | Esmaecidos |
|---|---|---|
| Pasta comum / Imagens / Músicas / Vídeos / Downloads / Documentos / Área de Trabalho / OneDrive-like | nada | sem seleção: Recortar..Excluir; pasta ou pasta+arquivo: Compartilhar |
| Pasta com **imagens** selecionadas (todas) | Definir como fundo de tela, Girar para a esquerda (Girar para a direita só no «···») | ligados quando a ação existe (onda 37, `image-actions.md`): Definir só com UMA imagem local e um ambiente que saiba aplicá-la; Girar se ao menos uma imagem é de tipo que o app grava |
| Pasta com **um .zip** selecionado | Extrair tudo | — |
| Raiz de unidade | nada | pasta selecionada: Renomear e Compartilhar |
| **Início** | Filtro ▾ | Novo, Recortar..Excluir, Classificar |
| **Este Computador** | nada (as ações de máquina ficam no «···» no Windows) | Novo, Recortar, Colar, Compartilhar, Excluir |
| **Rede** (vazia) | nada | tudo menos Classificar/Visualizar |
| **Lixeira cheia** | Esvaziar Lixeira, Restaurar todos os itens (sempre habilitados); Restaurar os itens selecionados (só com seleção) | Novo, Copiar, Colar, Renomear; Recortar/Compartilhar/Excluir só com seleção |
| **Lixeira vazia** | os botões da Lixeira NÃO existem | tudo como numa pasta sem seleção + Novo |
| Galeria | Coleção ▾, Adicionar fotos do telefone (sem seleção); com imagens: Coleção ▾ + Definir/Girar | Novo, Colar, Renomear, Classificar |

A barra se reconfigura sem se reconstruir: `MainWindow::syncExplorerCommandBar()` mostra/esconde/habilita os mesmos botões (mesmos objetos, foco e ordem de Tab
mantidos; a ordem de Tab dos botões visíveis é a ordem na barra). Gatilhos: navegar (troca de natureza), mudar a seleção, estado da Lixeira, largura da barra.
Estado da Lixeira: **a fonte é o painel lateral** (um único monitor de `trash:///` por janela): `applyTrashState()` do painel grava a propriedade
`explorerTrashFull` na janela e a barra lê; sem o painel, a pasta da própria página.
Os estados «habilitado» do modelo se COMBINAM (E lógico) com o que o app já sabia (`updateSelectedActions`, gravável, etc.): o modelo só tira, nunca inventa
uma ação que o app não tem.

## Janela estreita (medido a 1440/900/640/480 px)

Ordem de recuo: (1) Definir/Girar (e, por analogia, Esvaziar/Restaurar/Extrair; **Ejetar**, medido na onda 35 em 925→900 px) → topo do «···»; (2) Visualizar (≤800 px) e depois Classificar (≤640 px)
viram submenus do «···» (onda 35: um de cada vez); (3) Excluir (≤560 px) e depois Compartilhar (≤480 px). Ver `docs/fidelity/eject-commandbar.md`. Detalhes e «···» nunca saem. «Girar para a direita» vive sempre no «···» (a medição o põe na barra 1 vez em ~9).
**Limiares não medidos** (só 4 larguras): derivados das larguras medidas dos botões + as margens medidas (14 px à esquerda, 18 px à direita, vãos 4/8/11 px)
com a largura REAL dos botões do app (`explorerCommandContext`). Resultado prático: com uma imagem selecionada, Definir/Girar cabem na barra a partir de ≈1200 px;
abaixo vão para o «···». A 760 px (mínimo da janela) a barra padrão cabe inteira como antes.

## Ações dos botões novos

| Botão | Ação | Estado |
|---|---|---|
| Esvaziar Lixeira | `ExplorerFilePrompts::emptyTrash` (a mesma confirmação, padrão «Não») | funcional |
| Restaurar todos os itens / os selecionados | `Fm::FileOperation::unTrashFiles` (o que o menu de contexto chama; o libfm pergunta dos conflitos) | funcional |
| Extrair tudo | o arquivador do sistema (`Fm::Archiver::extractArchivesTo`) para uma pasta NOVA ao lado do arquivo (nome do arquivo; «(n)» se já existe: nada é sobrescrito) | funcional; esmaecido com dica se não houver arquivador |
| Filtro (Início) | o popup da onda 22 | já existia |
| Definir como fundo de tela | `ExplorerWallpaper::Job` (gsettings / plasma / xfconf…, assíncrono, sem shell) | funcional (onda 37) |
| Girar para a esquerda / direita | `ExplorerImageRotate::rotateFile` (JPEG sem perda pela etiqueta EXIF; PNG/BMP por pixel; escrita atômica) em thread | funcional (onda 37) |

## Pendências / NÃO MEDIDO / decisões para o usuário

* **Definir como fundo de tela** e **Girar**: implementados na onda 37 (`docs/fidelity/image-actions.md`). Diferença medida: a matriz habilita «Definir» também para várias imagens (apresentação de slides); o app define UMA e esmaece com várias.
* **Galeria** (Coleção, Adicionar fotos do telefone): o app NÃO tem a página Galeria (`gallery://` só tem o glifo); a regra está no modelo e testada, mas
  nenhum botão correspondente existe na barra real. **Adicionar fotos do telefone** não tem funcionalidade (sem MTP/telefone no app).
* **Menu «···»**: as ações de máquina de Este Computador (Limpeza, Otimizar, Formatar, Conectar a um servidor de mídia, Adicionar um local de rede, Mapear/Desconectar
  unidade de rede) e o item «Desfazer» NÃO foram implementados (sem equivalente seguro no Linux; o app não tem desfazer). Menus Classificar/Visualizar/Novo por pasta
  (primeira opção de Classificar por modelo da pasta; Início só com Blocos/Conteúdo; Galeria sem Lista/Detalhes) **não** foram alterados: seguem os do app.
* **Colar** fica habilitado numa pasta gravável mesmo com a área de colagem vazia (comportamento anterior do app; o Windows o esmaece até haver arquivos copiados):
  `Context::pasteable` existe no modelo, o app passa «sim» sempre.
* **Rede com item selecionado**: NÃO medido (Rede vazia na VM): o modelo devolve `measured=false` e o app mantém o comportamento anterior.
* **Este Computador com unidade selecionada**: Copiar/Renomear habilitam na VM; no app ficam esmaecidos (a página não tem «copiar unidade» nem «renomear rótulo»).
  Compartilhar fica sempre esmaecido (sem alvo de compartilhamento no Linux), mesmo onde o Windows o habilita.
* Raiz de unidade: Renomear/Compartilhar esmaecidos com pasta selecionada foi medido com as pastas protegidas do `C:\` (INFERIDO que valha para «/»).
* Divisores: depois de Novo, depois de Excluir, ANTES DO GRUPO DA SELEÇÃO (só quando há um) e antes do «···» (sempre: a captura da VM o mostra em toda pasta; a
  flag `separador_depois` do JSON só marca os vãos ≥ 10 px e por isso não o registra; o último «separador_depois» do «···» é o vão até Detalhes, não um divisor).
* Mutações do modelo (todas derrubam testes): ignorar a natureza (80 linhas em RED sem o modelo; 17 com o conjunto por seleção ligado), «Restaurar os itens
  selecionados» sem seleção (2), «Esvaziar Lixeira» com a Lixeira vazia (3).

## Testes

* `commandbar-model` (`tests/commandbar/tst_commandbarmodel.cpp`): hash do fixture, uma linha por célula (79), as três regras nomeadas, Rede não medida, Colar, a ordem de
  recuo a 1440/900/640/480, Detalhes/«···» nunca saem.
* `commandbar-window`, `-dpr15`, `-dpr2` (`tst_commandbar.cpp`): barra padrão, imagem (claro e escuro), zip, pasta, Início, Este Computador, sem reconstrução + foco,
  ordem de Tab, sem sobreposição em 760/900/1104/1440 claro/escuro, o «···» estreito.
* `nav-trash-live` (`commandBarOfTheLixeiraFollowsTheBin`): Lixeira privada ao vivo (Esvaziar/Restaurar vêm e vão; Restaurar os selecionados só com seleção).
