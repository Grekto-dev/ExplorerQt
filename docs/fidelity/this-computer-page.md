# Página "Este Computador" — Windows 11 × implementação

Pedido do usuário (fase 8, item 4): "a página 'este computador' é completamente diferente" (`.state/p8/user/4-this-computer.png`).
Referência: `.state/p8/ref/REPORT.md` §4 e §3.3 (cenas `pcbg`, `pc-c`, `pc-cd`, `pc-net`), quadros `.state/p8/ref/full/pc-page-{dark,light}-*.png`
(VM Windows 11 1440×900, pt-BR, 100 %, só capturas — a VM não foi usada nesta rodada).
Código: `pcmanfm/explorercomputerpage.{h,cpp}` (widget), `pcmanfm/explorercomputersource.cpp` (fonte GIO), integração mínima em
`tabpage.{h,cpp}` e `mainwindow.cpp`. Testes: `tests/computer/tst_computer.cpp` (`explorer-computer*`). Capturas: `docs/fidelity/this-computer-page/`.

## O que mudou

Antes: `computer:///` abria o `Fm::FolderView` do libfm (ícones grandes de "Sistema de arquivos", volumes, atalhos; sem grupos nem barra de uso).
Agora: `TabPage::chdir(computer:///)` não cria `Fm::Folder`; o `folderView_` fica oculto e um `ExplorerComputerPage` próprio
(`QAbstractScrollArea`, sem `QFileSystemModel`) ocupa a aba. Para o resto do app a aba continua tendo `path() == computer:///`
(barra lateral, barra de endereço, histórico, voltar/avançar, atualizar, pesquisar, abas, "nova guia/janela").

Fonte de dados: `ExplorerComputerSource` (interface substituível). Produção = `ExplorerGioComputerSource`: `GVolumeMonitor`
(volume/mount/drive added/removed/changed, debounce 150 ms), `/proc/self/mountinfo` para separar rede de disco local (mesma regra da barra
lateral), capacidade por `g_file_query_filesystem_info_async` (nunca bloqueia a GUI). **Não monta, não desmonta, não ejeta nada sozinho**:
`open()` só é chamado no duplo clique/Enter/Abrir do usuário e usa `Fm::MountOperation` (o mesmo caminho do libfm, com diálogo de senha).
Os testes usam uma fonte simulada; nenhum depende do hardware do host.

## Medidas (px físicos a 100 %, tolerância ±1) — o que o teste confere

| Elemento | Windows (quadro) | Implementação | Teste |
|---|---|---|---|
| Cabeçalho de grupo | altura 27 (y142..168), hover cobre a linha toda | `kHeaderHeight=27`, hover `(77,77,77)` / claro `(229,243,255)` | `groupsAndTilesSit…`, `hoverAndSelectionPixelsDark` |
| Chevron | 11×6 em (+6,+10) do cabeçalho, `(161,161,161)` | idem | `darkPixelsMatchTheFrames` |
| Texto do cabeçalho | x+22, 15 px, 155 px de largura ("Dispositivos e unidades"), claro `(30,50,135)` | idem (Selawik 15 px) | idem, `lightPixelsMatchTheFrames` |
| Bloco (Blocos) | **250×52** (hover x182..431, y170..221), passo X 254 (CD em x436), 1 px entre cabeçalho e bloco, 3 px do bloco ao próximo cabeçalho. **Erratum**: `.state/p8/ref/REPORT.md` §4.2 diz 248×52 (x182–429): é a tinta da seleção/da primeira medida; o preenchimento do hover vai até x431 (medido por script em `pc-page-dark-hover-c.png`: (77,77,77) contíguo de x=182 a x=431 nas linhas y=172 e y=219 = 250 px; y170..221 = 52 linhas) e é o que `kTileW=250` e os testes usam. O REPORT (fora do Git) foi corrigido com a mesma nota. | `kTileW/H`, `kPitchX` | `groupsAndTilesSit…`, `metricsAreTheMeasuredOnes` |
| Ícone | 48×48 em (+3,+2) | idem | geometria |
| Texto | origem +56; nome base 14, rótulo 29, espaço 45; só nome base 21 | `kBase*` | tinta do nome/espaço ±1 |
| Barra de uso | 189×13 em (+56,+19), borda `(188,188,188)`, trilho `(230,230,230)`, preenchimento `(0,112,203)`, sem cantos arredondados | `drawBar` | `darkPixelsMatchTheFrames` (x do 1º/último px do preenchimento, trilho, bordas), `lightPixelsMatchTheFrames`, `contentModeShowsTheBar…` |
| Hover | preenchimento `(77,77,77)` / claro `(229,243,255)`, sem borda | idem | `hoverAndSelectionPixelsDark`, `lightPixels…` |
| Seleção | preenchimento `(80,80,80)` + borda 1 px `(195,195,195)`; claro `(204,232,255)` + borda `(0,0,0)`; selecionado+hover = selecionado | idem | idem |
| Foco sem seleção | retângulo 1 px branco/preto, sem preenchimento (o foco só existe depois de um bloco ser o "atual") | idem | `focusWithoutSelectionIsAOnePixelRing` |
| Texto secundário | `(222,222,222)` escuro, `(109,109,109)` claro | idem | `darkSecondaryTextIs222`, `lightPixels…` |
| Fundo | `(25,25,25)` / `(255,255,255)` | idem | pixels |
| "N itens" | barra de status do app (`explorerStatusTotalText`) | `TabPage::updateComputerStatus` | `searchBoxFiltersTheTiles…`, `clickCtrlShift…` |

Texto de espaço (`StrFormatByteSize`): `0 bytes`, `1 bytes`, `1023 bytes`, `836 MB`, `10,3 GB`, 3 algarismos significativos **truncados**, vírgula decimal, sem agrupar milhar, unidades KB/MB/GB/TB
(base 1024, troca em 1024) → "10,3 GB livre(s) de 62,8 GB" (`sizeTextFollowsTheWindowsFormat`). É o **mesmo formatador** do painel de detalhes (`ExplorerDetails::formatSize`; teste
`pageAndDetailsPaneFormatSizesIdentically`): a página antiga dizia "1 byte" (a VM mediu "1 bytes"), agrupava milhar com o `QLocale` ("1.000 bytes") e trocava KB→MB em 1000. **NÃO MEDIDO**:
1000–1023 KB. A condição de capacidade é uma só (`ExplorerDriveEntry::hasCapacity()`: montado, conectado, total > 0, livre ≥ 0), também no modo Detalhes (antes `total >= 0` mostrava "0 bytes" espúrio). Unidade sem capacidade (não montada, sem dado, rede desconectada) e CD/DVD:
**sem barra**; o CD mostra nome, rótulo do disco e "0 bytes livre(s) de 836 MB" em três linhas (quadro `pc-page-dark-base`).

### Outros modos de visualização (REPORT §4.4, quadros `pc-page-dark-mode-*`)

O Windows **muda a página** em todos os modos (grupos continuam), então todos foram replicados (`ExplorerComputerPage::Mode`; menu
Visualizar do app: as seis linhas existentes + "Blocos" e "Conteúdo", que só ficam habilitadas nesta página):

| Modo | Medido no quadro | Implementado |
|---|---|---|
| Ícones extra grandes | anel 271×276 (1 linha de texto), texto centralizado embaixo, rótulo junto do nome em uma linha | célula 271 × (5+256+15·linhas), passo X 311 (corpo do ícone C:→D:) |
| Ícones grandes | anel 105×116 | 105 × (5+96+15·linhas); o rótulo do CD quebra em 3 linhas e a célula cresce |
| Ícones médios | anel 74×83 ("Windows (C:)" quebra em 2 linhas) | 74 × (5+48+15·linhas) |
| Ícones pequenos | anel 308×30, ícone 16 | idem, passo 309×31 |
| Lista | anel 252×32; os dois grupos lado a lado (2º cabeçalho +252) | idem |
| Detalhes | cabeçalho de colunas 25 px (Nome / Tipo / Tamanho Total / Espaço livre, divisórias em 159/359/487/615), linhas 24 px, passo 28, anel 598 | idem; textos "Disco Local", "Unidade de CD", "Unidade de Rede Desconectada" |
| Blocos | (modo padrão, acima) | idem |
| Conteúdo | linhas 49 px, passo 48, ícone 32, nome 15 px, barra 588×13 (preenchimento 492 px = 84 %), sistema de arquivos e espaço numa coluna em +687 | idem |

## Menus (cenas `pcbg`, `pc-c`, `pc-cd`, `pc-net`)

Textos e ordem do Windows; o estilo é o do app (`ExplorerContextMenu::applyClassicStyle` quando o menu clássico está ativo nas opções, senão `ExplorerAnimation::styleMenu`).

* **Fundo**: Exibir ▸ (as oito linhas do Visualizar), Classificar por ▸, Agrupar por ▸, Atualizar | Colar (desabilitado, como no Windows) | Adicionar um local de rede (abre o diálogo "Conectar ao servidor" existente).
* **Bloco**: **Abrir** (negrito), Abrir em nova guia, Abrir em nova janela, Fixar no Acesso rápido / Desafixar (só unidade montada com caminho local), Ejetar (CD/removível) ou Desconectar-se (rede) | Propriedades (só unidade local montada: abre o diálogo existente `showExplorerProperties` sobre a raiz).
* **Omitidos (o app não pode fazer no Linux)**: Ligar BitLocker, Verificar com o Microsoft Defender, Conceder acesso a ▸, Restaurar versões anteriores, Fixar em Iniciar, Formatar…, Copiar (a unidade não é um arquivo copiável), Criar atalho, Renomear (renomear rótulo exige udisks/privilégio), Propriedades do fundo (propriedades do sistema). "Fixar no Acesso rápido" não aparece para unidade não montada/rede (não há caminho a fixar).
* Mouse: clique seleciona, Ctrl/Shift estendem, clique em área vazia limpa a seleção (o foco fica), duplo clique/Enter abre, botão do meio e Ctrl+Enter abrem em nova guia, botões Voltar/Avançar do mouse navegam, botão direito dentro da seleção a mantém.
* Teclado: setas (também entre grupos), Home/End, PgUp/PgDn, Ctrl+A, Ctrl+Espaço, Esc, Enter, Menu/Shift+F10, digitação (type-ahead). F2 (renomear) e Del **não se aplicam** (renomear/excluir unidade não é feito aqui).

## Revisão (fase 8, onda 3): montagem, navegação e vazamentos

* **Um só diálogo**: `Fm::MountOperation(true)` já abre o diálogo de erro do libfm (e nada quando a senha é cancelada: o libfm zera o erro). A fonte GIO devolve `done(uri, "")` em toda falha; **erro vazio =
  "já mostrado/cancelado"**: a página não emite `errorOccurred` e não guarda `lastOpenError()`. Só mensagem não vazia (ex.: "A unidade não está mais disponível.", sem diálogo do libfm) vira aviso.
* **Navegação sequestrada**: `ExplorerComputerPage::setActive(false)` (chamado por `TabPage::leaveComputer()`) incrementa uma geração; o retorno assíncrono de `open()` de uma geração antiga não emite
  `openRequested` nem erro (a montagem que o usuário pediu continua e o ponto de montagem aparece quando ele voltar). `enterComputer()` chama `setActive(true)`.
* **Fonte GIO só escuta na página**: `setActive(false)` bloqueia os 9 handlers do `GVolumeMonitor`, para o debounce e não reporta resultados de capacidade que cheguem depois; `setActive(true)` desbloqueia e
  rescaneia (as capacidades em cache não são consultadas de novo). Teste `theGioSourcePausesItsListenersAndDeduplicatesCapacityQueries` (usa `g_signal_handler_find(... UNBLOCKED)`, sem depender dos volumes do host).
* **Vazamentos**: a referência do `GVolume` está num `shared_ptr` capturado pelo lambda (some com a conexão se a fonte morre durante a montagem); `Fm::MountOperation` ganha a fonte como pai (`QObject::setParent`; o
  `setParent` próprio da classe só aceita `QWidget*`) e o destrutor dela cancela a operação GIO.
* **Consultas de capacidade**: uma por (entrada, URI, geração) em andamento (`inFlight`); repetir o scan não repete a pergunta. Teste com 5 `rescan()` seguidos.
* **Ids**: UUID pode se repetir (subvolumes btrfs, discos clonados): `explorerDedupeIds` gera `k`, `k#2`, `k#3` sem cair numa chave real; `scan()`, `open()` e `eject()` usam a mesma função (`VolumeIds`), e todos os ids
  da lista (inclusive `drv:`/`mnt:`) são únicos. O desempate depende da ordem do monitor; não coberto por teste com volumes reais (**NÃO TESTADO** no host: depende do hardware).

## Integração

* Pesquisa: `Pesquisar em Este Computador` filtra os blocos por nome/rótulo (sem acento/caixa); a barra de status mostra "N itens" do filtro.
* Atualizar/F5: `ExplorerComputerSource::refresh()` (rele volumes; não monta). Histórico guarda a rolagem. Aba usa o ícone do computador.
* Ao vivo: `GVolumeMonitor` → `changed()` → a página refaz lista, seleção e barras (teste `theListFollowsVolumeChanges…`).
* Estado vazio: "Esta pasta está vazia." / "Nenhum item corresponde à sua pesquisa." (textos **não medidos**).
* Elisão: nomes longos terminam em "…" dentro do bloco (5 px de folga à direita, +2 px de folga de métrica) e o bloco mostra tooltip com nome, rótulo e espaço; blocos que cabem não têm tooltip (o Windows não mostrou nenhum em 3,4 s). Em DPR 1,5/2 a elisão usa a métrica do dispositivo (`explorer-computer-dpr15/dpr2`).

## Ícones (sem arte nova)

Nomes do tema clean: `drive-system` (Sistema de arquivos), `drive` (disco), `optical-drive`, `drive-network`, `drive-network-disconnected`, `computer` (aba).
Sem arte clean: removível (`usb` no mapeamento tem arquivo vazio) → cai no Fluent; no Fluent puro a rede desconectada cai no globo (sem o "X") e o
removível usa o ícone Fluent. Logotipo do Windows sobre o disco C: foi **omitido** (marca).

## Evidência

Xephyr privado `:93`, `computer_shot` (janela real do app com volumes simulados), claro/escuro, clean e Fluent: `docs/fidelity/this-computer-page/`
(`cmp-tiles-*.png` = Windows à esquerda × nosso à direita; `cmp-mode-*.png`; `ours-*-{hover,selected,context-*}.png`; `ours-*-linux.png` com volumes tipo Linux, barra vermelha ≥ 90 %).
Resultado visual: posições de cabeçalho, chevron, nome, barra, texto de espaço e ícone dentro de ±1 px do quadro (offset de 8 px = largura da barra lateral do app, 160 × 168).

## NÃO MEDIDO / limites

* Cor da barra "quase cheia" (≥ 90 %): o Windows usa vermelho, não capturado; usei `(218,38,38)` (**suposição**).
* Chevron recolhido, espaçamento de grupo recolhido, texto de estado vazio, submenus Classificar/Agrupar (rótulos "Crescente/Decrescente/(Nenhum)"), ações de clique no texto do cabeçalho (seleciona o grupo) e duplo clique no cabeçalho.
* Passo vertical entre linhas de blocos/ícones (o quadro tem uma linha por grupo; usei 56 do fixture A09 e 277/132/84 como piso nos modos de ícone), larguras das colunas de Detalhes ao redimensionar, ordenar por clique no cabeçalho de coluna.
* Fonte: Selawik no lugar da Segoe UI Variable → o texto fica ~2 % mais largo (ex.: "Unidade de CD (D:) virtio-win-0.1.302" elide em Lista onde o Windows cabe).
* A arte clean do CD e do disco tem alturas internas diferentes (o corpo do CD fica mais baixo no modo extra grande) — arte fora do escopo.
* Barra de endereço mostra `computer:///` com ícone de disco (a barra de endereço pertence a outro item; o Windows mostra "Este Computador").
* Larguras de coluna/ordenação por "Espaço livre" no menu da barra de ferramentas (não existe a linha; só no menu de contexto da página).
* Rede de unidades mapeadas "desconectadas" do Windows (Z:) não existe no Linux; mostra-se só o que o GIO lista (montagens `smb://`, `sftp://`, CIFS/NFS montado) — a variante "desconectada" é exercida pelos testes e pelas capturas com a fonte simulada.
* Janela real com volumes do host não foi capturada (evita expor discos do usuário); a fonte GIO é exercida por compilação/uso no app, não por teste de unidade (monitor depende do host).
* Escrita dos testes: foram escritos junto com a implementação (um RED real observado: `iconModesHaveTheMeasuredCellSizes` falhou com 68 em vez de 83 antes do ajuste de quebra; os demais ajustes vieram de falhas de teste durante o desenvolvimento).
