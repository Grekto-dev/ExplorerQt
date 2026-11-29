# Larguras persistentes (onda 26)

Pedido do usuário (2026-11-29): «a mudança na largura da barra lateral esquerda e nas colunas deve ser persistente».

## Barra lateral (painel de navegação)

- Uma largura para o app inteiro, como o painel do Windows: `settings.conf` → `[Window] NavPaneWidth`, em **px lógicos** (0 = nunca arrastada → 158 px, o
  padrão medido). Em DPR 1,5 / 2 a mesma largura lógica vale a mesma aparência.
- Gravada 300 ms depois do último passo do arrasto (`MainWindow::kNavPaneSaveDelayMs`) e na hora em que o mouse é solto / a janela fecha: o app pode ser
  morto a qualquer momento. Só o arrasto do usuário grava (`QSplitter::splitterMoved`); redimensionar a janela não é uma escolha e não grava.
- Limites: mínimo 100 px (**não medido** no Windows: as medições da VM não têm o painel arrastado até o fim), máximo = metade da janela. Um valor salvo
  fora disso (arquivo editado, outra tela) é trazido para dentro; valor negativo/absurdo volta ao padrão.
- Redimensionar a janela mantém a largura do painel (só a área de arquivos estica). Ocultar e mostrar o painel devolve a largura escolhida.
- Várias janelas: a última mudança vence; uma janela nova abre com a largura gravada. Janelas abertas não se mexem sozinhas.
- Duplo clique no divisor: **não implementado** (não confirmado nas medições do Windows).

## Colunas (modo Detalhes)

`<perfil>/folder-views.json` (o store do w22), versão 2. A versão 1 continua lida. Chaves: caminho/URI do `FilePath` (nenhum `stat`, nada de rede).

```json
{"version":2,
 "folders":{"/home/x/A":{"mode":"details","col":0,"ord":0,"t":1.7e12,
                         "cw":{"0":300,"2":95},"co":[0,3,1,2,4,5,6,7],"ch":[6,7]}},
 "defaults":{"details":{...},"computer":{...},"home":{...}}}
```

- `cw` largura por coluna **lógica** (id do `Fm::FolderModel::ColumnId`) em px lógicos; `co` ordem visual; `ch` colunas ocultas (lista vazia = «mostrar
  todas» escolhido). `defaults` = o último ajuste feito em qualquer pasta, para as pastas sem escolha (como o modo de exibição). Com «Lembrar as
  configurações de exibição de cada pasta» desligado só o padrão é gravado.
- Este Computador (Detalhes) e Início (lista Recentes) usam as chaves `computer:///` e `home:///` e os padrões `computer` e `home`. Início: 0 = Nome (do
  cabeçalho até onde a data começa), 1 = Data de acesso; Atividade fica com o resto. Os divisores dessas duas páginas (que desenham as próprias colunas)
  agora arrastam, têm cursor de divisor e duplo clique = ajustar ao conteúdo.
- Gravação: arrasto → 300 ms depois (debounce), `flush()` ao fechar a janela e em `aboutToQuit`; escolha de modo/ordenação continua na hora. Atômica
  (`QSaveFile`), 0600. Limites: 4000 pastas (as mais antigas saem), 8 MiB lidos, larguras 20..4000, 64 colunas, chaves ≤ 4096 caracteres.
- Arquivo de versão futura ou ilegível: ignorado, e movido para `folder-views.json.bak` antes da primeira gravação (nunca sobrescrito às cegas).
- «Redefinir Pastas» (Opções de Pasta) esvazia o store inteiro (modos, ordenações, colunas, padrões), volta `CustomColumnWidths` à lista de fábrica e
  reaplica nas janelas abertas.
- O libfm-qt guarda larguras por posição VISUAL e esconde pela posição visual no menu do cabeçalho; aqui tudo é por id lógico: arrastar um cabeçalho
  leva a largura junto, e o menu esconde a coluna certa (a ordem do Windows Nome/Data/Tipo/Tamanho não coincide com os ids).
- Auto-ajuste (duplo clique no divisor do cabeçalho do Qt) passa pelo mesmo sinal do arrasto e persiste. A opção «Auto-resize columns» do libfm não é
  gravada (lacuna).

## Testes

`tests/content/tst_widthspersist.cpp` (CTest `explorer-widths-persist`, `-dpr-1.5`, `-dpr-2`): mouse real (QMouseEvent no handle do QSplitter e no
cabeçalho), «reiniciar» = janelas destruídas + store e Settings relidos do arquivo. `W26W_MUTATE_NOWRITE=1` liga a mutação (sem gravação): 15 dos 22
slots falham. `W26W_SHOTS=<dir>` grava as capturas antes/depois do reinício (claro/escuro, DPR 1/2) e exige 0 pixels de diferença.
