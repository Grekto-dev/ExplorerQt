# Ícones de arquivo conforme o aplicativo padrão (onda 47)

Pedido do usuário: «um sistema que mude os ícones por tipo de arquivo conforme o app padrão definido para abri-lo, assim como é no Explorador do Windows».
Este documento tem duas partes: **(1) a medição na VM** (o que o Explorador faz, com o mecanismo no registro) e **(2) o desenho no app** (preenchida junto
com a implementação, no fim do arquivo).

Fonte da medição: VM de referência (Windows 11 26H2, build 26300.9711, pt-BR, 1440×900, 96 dpi, escala 100 %), 2026-12-04. Capturas, tabelas e scripts em
`.state/p8/w47/vm/` (**fora do repositório**: são arte e marcas de terceiros, usadas só como referência de medição; nada disso é copiado para o código, os
recursos ou os pacotes). Notepad++ 8.9.9.1 (instalador assinado «NOTEPAD++», sha256 `ce3267f5…3152`) e VLC 3.0.24 (assinado «VideoLAN», sha256 `d711e1e1…2ff3`) foram
instalados só para o teste e **desinstalados no fim** (a associação de arquivos voltou ao estado inicial: ver «Estado final da VM»).

## O que foi medido e como

* `icondump.ps1`: para cada um dos 32 arquivos da pasta de teste (um por tipo, conteúdo real para imagem/vídeo/áudio/zip) chama `SHGetFileInfo`
  (`ICONLOCATION`, `TYPENAME`, `SYSICONINDEX`) e `SHGetImageList` (16, 32, 48, 256 px) e grava cada quadro em PNG (`icons/icons-<estado>/`, `table.json`).
* `scene.ps1`: o Explorador real (janela 1440×852 sem mexer no dpi), nas visões Detalhes, Lista, Ícones pequenos, médios (48), grandes (96), extra grandes (256) e
  Blocos, nos esquemas **claro e escuro**, antes e depois (`shots/{factory,after}-{light,dark}-<visão>-{top,end}.png`); `extras.ps1`: painel de detalhes,
  resultados de pesquisa e o diálogo Abrir (`shots/after-dark-x-*.png`).
* Os apps padrão foram definidos **pela interface** (Configurações > Aplicativos > Aplicativos padrão > tipo de arquivo; para o Notepad++, que não se registra,
  «Escolha um aplicativo no seu PC»), o que grava o hash do Windows; nada foi forjado no registro.
* Estados: **de fábrica** → **depois** (VLC padrão de `.mp4 .mkv .mp3 .avi .flac`; Notepad++ padrão de `.txt .log .ini .json .md .csv .py`) → **órfão** (os dois
  desinstalados, associações mantidas) → **restaurado** (associações desfeitas; os quadros de 128 imagens são idênticos aos de fábrica, diferença máxima de 1 no
  canal alfa por arredondamento do GDI+).

## O mecanismo (medido no registro e no Explorador)

1. **Qual aplicativo (ProgID).** O padrão por usuário do Windows 11 b26300 fica em
   `HKCU\Software\Microsoft\Windows\CurrentVersion\Explorer\FileExts\<.ext>\UserChoiceLatest\ProgId\ProgId`; o `UserChoice\ProgId` antigo continua lá com o valor
   antigo e **é ignorado** quando o `Latest` existe (`.mp4`: `UserChoice` = Media Player, `Latest` = `VLC.mp4`, o Explorador e as Configurações mostram o VLC).
   Sem escolha do usuário vale `HKCR\.<ext>` (padrão = ProgID); sem nada, o tipo **não tem aplicativo**. A escolha do usuário vence o padrão de `HKCR`: o
   instalador do VLC trocou `HKCR\.mp4` para `VLC.mp4`, e o `.mp4` continuou com o ícone do Media Player até o usuário escolher o VLC.
2. **Qual ícone.** O do `DefaultIcon` do ProgID efetivo:
   * ProgID de aplicativo empacotado (Bloco de Notas, Media Player, Fotos): `@{pacote?ms-resource://…/Assets/txtfile.png}`, o logotipo de tipo de arquivo do
     manifesto (a **arte é do próprio aplicativo**: folha com linhas, folha com engrenagem, folha com o logotipo do player, o ladrilho das Fotos);
   * ProgID com `DefaultIcon` de executável (`VLC.mp4` → `"…\vlc.exe",0`; `MSEdgeHTM` → `msedge.exe,0`; `MSEdgePDF` → `msedge.exe,11`; `batfile`,
     `dllfile` → `imageres.dll,-N`): o quadro do ícone naquele arquivo/índice;
   * ProgID **sem** `DefaultIcon` (o que o Windows cria para «Escolha um aplicativo no seu PC», `Applications\notepad++.exe`; o Notepad++ não registra nada
     nem tem `Applications\` próprio): o **primeiro ícone do próprio executável**;
   * **sem aplicativo** ou com o aplicativo removido: a **folha branca genérica**.
3. **Não existe «selo».** O ícone do aplicativo **substitui** o ícone do tipo na caixa inteira (o cone do VLC e o camaleão do Notepad++ ocupam os 96 px, sem
   folha por baixo e sem emblema). O Explorador pede o quadro do executável do tamanho da visão (16 / 32 / 48 / 256; em «grandes» (96) usa o de 256 reduzido: erro médio 2,7/255 contra 26,7 do de 48 ampliado):
   o desenho de 16 px do Notepad++ não é o de 48 reduzido.
4. **Mesmo ícone em todo lugar**: Detalhes, Lista, Blocos, Pequenos/Médios/Grandes/Extra grandes, painel de detalhes (ícone grande de 256 px no topo e o de 32 ao
   lado do nome), resultados de pesquisa, diálogo Abrir. **Claro e escuro são idênticos** (o ícone do aplicativo não tem variante por esquema).
5. **Miniaturas continuam** (imagem e vídeo: o quadro do vídeo, a própria imagem). Nos **vídeos** cuja aplicação padrão é um programa clássico (VLC) o
   Explorador desenha o **ícone do aplicativo como carimbo no canto inferior direito da miniatura**: é o quadro do ícone de **16 px** em «Médios» (48),
   de ~24 px em «Grandes» (96) e de **48 px** em «Extra grandes» (256) (casamento pixel a pixel contra o quadro 16/48 do `SHGetImageList`: erro médio 0,05/255),
   colado à borda inferior direita da miniatura (em «Médios» o carimbo passa 2 px da borda direita). **Não** aparece para o Media Player nem para as Fotos
   (aplicativos empacotados) nem numa **imagem** (`.png` com o Notepad++ padrão: miniatura limpa). Áudio e documentos não têm miniatura: levam o ícone
   do aplicativo (item 3).
6. **Coluna «Tipo»** também muda (`AVI Video File (VLC)`: o `FriendlyTypeName` do ProgID; Notepad++: `Arquivo INI`, texto genérico «Arquivo <EXT>»).
   Medido por tipo e por estado na Parte 3 (onda 49), que implementa o equivalente.
7. **Aplicativo removido, associação mantida** (estado «órfão»): volta a folha genérica (`SYSICONINDEX` 0) e o nome do tipo passa a ser o do ProgID antigo; o
   Explorador não mostra ícone «quebrado». Mesma regra que adotamos: sem aplicativo resolvível = ícone genérico atual.
8. **Quando atualiza**: ao definir o padrão pela interface, uma janela do Explorador aberta depois já mostra os ícones novos; instalar/desinstalar sem mexer
   na associação não muda nada (a escolha é do usuário).

## Tabela tipo × aplicativo × ícone (conteúdo de `shots/` e `icons/`)

`matrix-icons.png` (uma linha por tipo; colunas 16/32/48/256→64, de fábrica | depois) e `icons/sheet-*.png` mostram as imagens. Descrição:

| Tipo | De fábrica: ProgID / origem do ícone | Ícone (16 → 256) | Depois (Notepad++ / VLC) |
|---|---|---|---|
| `.txt`, `.log` | Bloco de Notas (`AppX…`, `txtfile.png`) | folha branca com linhas | **Notepad++**: ícone do `notepad++.exe` (camaleão e lápis; 16 px: bloco verde) |
| `.ini` | Bloco de Notas (`inifile.png`) | folha com engrenagem | Notepad++ (igual a `.txt`) |
| `.json .md .csv .py` | **sem aplicativo** | folha branca genérica | Notepad++ |
| `.cfg .cpp .docx` (sem Office), sem extensão, extensão desconhecida | sem aplicativo | folha branca genérica | (não mudou: sem aplicativo) |
| `.mp4 .mkv .avi .mp3 .flac` (e `.m4a .mov .webm .wav .ts`) | Media Player (`MediaPlayerFileExtension.png`) | folha com o logotipo de «reproduzir» | **VLC** (`.mp4 .mkv .avi .mp3 .flac`): **cone laranja sozinho** (`vlc.exe,0`); os outros seguem no Media Player |
| `.png`, `.jpg` | Fotos (`PhotosLogoExtensions.png`) | ladrilho verde-água (16/32: folha pequena) | (não mudou) |
| `.pdf` | Edge (`msedge.exe,11`) | folha vermelha «PDF» | (não mudou) |
| `.html`, `.xml` | Edge (`msedge.exe,0`) | logotipo do Edge, sem folha | (não mudou) |
| `.zip` | Explorador (`CompressedFolder`, `zipfldr.dll`) | pasta com zíper | (não mudou) |
| `.exe` | `exefile` (`%1`) | o ícone do próprio executável (janela azul genérica quando não tem) | (não mudou) |
| `.dll`, `.bat`, `.js` | `dllfile`/`batfile`/`JSFile` (`imageres.dll`, `WScript.exe,3`) | folha com engrenagens / janela com engrenagens / rolo | (não mudou) |

Visões (todas com os mesmos ícones): Detalhes/Lista/Pequenos 16 px; Blocos e Médios 48; Grandes 96 (caixa; o ícone do Notepad++ ocupa ~88×92); Extra grandes 256.

## Consequência para o app

O que o usuário descreveu **é** o comportamento do Explorador, com um esclarecimento: não é «folha + selo». O ícone do **aplicativo** (o do executável/ProgID)
**toma o lugar** do ícone do tipo; só os tipos sem aplicativo ficam com a folha genérica; a miniatura continua e, nos vídeos de um programa clássico, ganha o
ícone do aplicativo como carimbo no canto. Pastas, unidades, atalhos e executáveis não recebem nada (a regra do Windows para o `.exe`/`.dll` é o próprio ícone).

## Estado final da VM (restauração)

Ver `.state/p8/w47/vm/00-initial-state.txt` × `99-final-state.txt`. Ligada por este agente (estava desligada); lock `/tmp/vm-operator.lock` criado e removido; tema
inicial escuro mantido (claro só durante as capturas, restaurado); Notepad++ e VLC **desinstalados** (nenhum `VLC.*` em `HKLM\Classes`, `HKCR\.mp4` etc. de volta
ao Media Player, pasta `Program Files\VideoLAN` removida); associações do usuário desfeitas pela mesma interface (`.mp4 .mkv .mp3 .avi .flac` → Media Player,
`.txt .log .ini` → Bloco de Notas, `.png` → Fotos; `.json .md .csv .py` e um `.mdc` criado por engano sem escolha); classes/`OpenWithList` criados pelo Windows para
o Notepad++ removidos; pasta de teste, instaladores e tarefa agendada removidos. Prova: os 128 quadros 16/32/48/256 do estado restaurado são iguais aos de fábrica
(diferença máxima 1).

---

# Parte 2: o desenho no app (Linux)

## Decisão

O ícone de um arquivo passa a ser o do **aplicativo padrão do seu tipo MIME**, no lugar do ícone do tipo, como o Explorador mede (Parte 1, itens 2-3): **não** é «folha + selo».
Sem aplicativo padrão (ou aplicativo cujo ícone não se encontra), o ícone é o genérico do tema de ícones do app (Fluent, Windows/Hayden), exatamente como antes.
Não há opção nas Preferências: o Windows não tem (o ícone é consequência da associação do usuário). Textos novos: nenhum (nada em i18n).

| Item | Regra |
|---|---|
| Quem recebe | arquivos regulares cujo tipo tem aplicativo padrão (`g_app_info_get_default_for_type`, que lê `~/.config/mimeapps.list` e os `.desktop`) |
| Quem **não** recebe | pastas, unidades, atalhos (`.lnk`, links), `.desktop`, programas e scripts (`application/x-executable` e subtipos, como o `.exe`/`.bat` do Windows), tipos sem aplicativo |
| Origem do ícone | `Icon=` do `.desktop` resolvido no **tema de ícones do sistema** (o do desktop do usuário, lido antes de o app instalar o seu: `QIcon::themeName()` em `Application::init`) e nos temas dos quais ele herda, depois `hicolor` e `/usr/share/pixmaps`; `Icon=/caminho/absoluto` vale como arquivo. **Nada é copiado para o repositório nem para o pacote** |
| Tamanho | o arquivo do diretório do tema mais próximo do tamanho em **pixels de dispositivo** (regra da especificação: Fixed/Scalable/Threshold; fonte menor que o pedido custa o dobro); SVG vetorial no tamanho exato; cache por (tamanho, DPR, modo) dentro do ícone |
| Miniaturas | imagem: a miniatura, sem nada (medido: o Notepad++ como padrão do `.png` não muda a miniatura). **Vídeo**: o quadro continua e o ícone do aplicativo vira o **carimbo no canto inferior direito**: 16 px até 64 px de miniatura (Médios), 24 até 128 (Grandes), 48 acima (Extra grandes) — os quadros medidos |
| Temas do app | Fluent, Windows/Hayden e redesenho: o ícone do aplicativo é o mesmo nos três e nos dois esquemas (o do Windows também é); o **genérico** de quem não tem aplicativo segue o tema e o esquema (teste `theAppIconDoesNotDependOnTheIconTheme`) |
| Onde aparece | a mesma `ExplorerFolderProxy::data(DecorationRole)`: Detalhes/Lista/Blocos/Ícones, a Lixeira, o diálogo Abrir/Salvar (`FdProxy` herda) e o painel de detalhes (`fileIcon`) |
| Coluna «Tipo» | onda 49, Parte 3: o texto do tipo passa a ser «<tipo> (<aplicativo>)» |

## Custo (as regras de desempenho)

* **Uma resolução por tipo MIME, nunca por arquivo**: `explorerappicons.cpp` guarda um `Entry` por `Fm::MimeType*`; `forFile` é um `QHash` por ponteiro (sem alocar, sem contagem atômica: a `shared_ptr` do tipo é lida por referência). Pasta de 50 000 arquivos de 30 extensões: **27 resoluções em 3-5 lotes** (medido pelo gancho `resolutionCountForTests`, que o teste limita a 30); a 2ª e a 3ª varredura resolvem 0.
* **Nada bloqueia a GUI**: os tipos novos entram numa fila e **um lote** (`pthread` destacado, sem exceções no núcleo) resolve todos e acha os arquivos de ícone (a árvore de cada tema é lida **uma vez**: `index.theme`, diretórios `Applications`). O painter da GUI desenha o genérico até o lote voltar (sinal `Notifier::changed` → `dataChanged(DecorationRole)` só nos modelos abertos; as views repintam só as linhas visíveis). Medido: `g_app_info_get_default_for_type` custa ~65 µs por tipo (25 tipos: 1,4 ms depois do primeiro lote de 3,3 ms).
* **Atualização sozinha, sem F5, sem polling**: um conjunto único de `GFileMonitor` (o inotify compartilhado do GIO; **0 instância nova**, testado contando `anon_inode:inotify` com 3 janelas) em `mimeapps.list` do usuário, `<XDG_DATA_HOME>/applications`, `<dir>/applications` de cada `XDG_DATA_DIRS` e os `mimeapps.list` do sistema (≈ 7-9 watches); a escrita por *rename* (todo gravador) é seguida pelo nome. Eventos de `*.desktop`, `mimeinfo.cache`, `mimeapps.list`, `defaults.list` armam um temporizador de **400 ms** (rajada de 8 gravações em 240 ms = 1 lote) que re-resolve **só os tipos já vistos** e repinta só se algo mudou. Latência medida: ~430-590 ms do `rename` até o ícone novo. Remover o `.desktop` volta ao genérico; instalar de novo traz o ícone de volta.
* **Repouso**: nenhum temporizador ativo, fila vazia; teste `restStaysIdle`: 3,3 ms de CPU de processo em 2 s (= o piso do processo sem a função).

## Bench (pasta de 50 000, `bench/` do w38; binário de depuração, o MESMO binário ligando/desligando por `EXPLORER_APPICONS_OFF=1`, 2 execuções × 2 repetições, CPU de processo, núcleo fixo)

| passo | desligado (CPU s / mallocs k) | ligado (CPU s / mallocs k) |
|---|---|---|
| abrir Detalhes 50k | 3,09 / 9015 e 3,08 / 9014 | 3,05 / 9014 e 3,12 / 9014 |
| ordenar tamanho / data / nome | 0,31 / 0,30 / 0,97 | 0,30 / 0,29 / 1,02 e 0,31 / 0,30 / 0,97 |
| ícones, rolar, voltar a Detalhes, selecionar tudo | 0,10 / 0,09-0,12 / 0,06 / 0,23-0,25 | 0,09-0,11 / 0,10-0,11 / 0,06 / 0,24 |
| ocioso (10 s) | **0,00 ms/s** | **0,00 ms/s** (wakeups/s 1,3-2,1 vs 1,3-1,7: ruído do ambiente) |
| RSS depois de abrir | 276-277 MB | 279 MB (+2-3 MB: os 9 watches, a tabela de tipos e o QtSvg carregado) |

Diferença de CPU do «abrir 50k»: dentro do ruído entre execuções (−1,3 % e +1,0 %); mallocs idênticos (±1 k); o custo do ícone por linha pintada é ~110-120 ns (teste `fiftyThousandFilesResolveOncePerType`: `QHash` por tipo; a view pinta ~50 linhas, nunca 50 000). A referência de ~2,6 s/9,0 M do w38 era de binário otimizado; aqui o mesmo cenário em depuração dá 3,1 s e as mesmas 9,0 M alocações.

## Testes (`tests/appicons`, ctest `appicons`, `-dpr-1.5`, `-dpr-2`)

Árvore XDG **privada** (HOME, `XDG_CONFIG_HOME`, `XDG_DATA_HOME`, `XDG_DATA_DIRS` = só a pasta privada com `.desktop` falsos `fake-notepad`/`fake-player`/`fake-viewer`, um tema de ícones falso com herança e `mimeapps.list` privado; nada é lançado). RED→GREEN: com a função desligada (mesmo binário) o ícone de `a.txt` é o genérico; ligada, é o do aplicativo falso **pixel a pixel** em 16/24/32/48/96/256 e em DPR 1,5/2; tipo sem aplicativo = genérico; pastas/scripts/atalhos não recebem (mesmo com `inode/directory` e `x-shellscript` mapeados no `mimeapps.list`); `mimeapps.list` trocado por fora → ícone muda (3 vezes seguidas, prova do re-watch); `.desktop` removido/recriado; cache (50 mil arquivos × 30 extensões ≤ 30 resoluções; CPU do laço ≤ 5 % ou ≤ 250 ns/linha); miniatura de vídeo com carimbo 16/24/48 e imagem sem carimbo; mesmo ícone em Fluent/Windows × claro/escuro; painel de detalhes; 0 instância de inotify nova e ≤ 12 watches; ocioso. Mutações (cada uma derruba os testes citados): sem cache (9 falhas), sem watch do `mimeapps.list` (6), sem watch das aplicações (1), selo em pasta/script (`whichTypes…`, `foldersAndScripts…`), carimbo em imagem, sem coalescência (`aBurstOfChangesIsOneRefresh`).
O `explorer-large-icons*` mede o conjunto de ícones do tema (tinta a 96/106 px): com o ícone de um aplicativo real do sistema (sombra suave) a tinta mede diferente; o teste desliga a função (`setEnabledForTests(false)`) em vez de depender da máquina.

## Limites conhecidos

* O ícone do aplicativo vem do tema do **sistema** na hora em que o app inicia; trocar o tema do sistema com o app aberto não refaz os ícones até o próximo evento de associação/instalação (não há watcher do tema, de propósito).
* `Icon=` sem arquivo no tema (só nome): usa `QIcon::fromTheme` (tema do app); se também não houver, o ícone genérico.
* Sem miniatura de vídeo ainda carregada, o ícone do aplicativo aparece no lugar até o quadro chegar (como o Explorador).

---

# Parte 3: a coluna «Tipo» segue o aplicativo (onda 49)

Pedido do usuário: «Coluna "Tipo" seguindo o aplicativo». Continuação da Parte 2: o mesmo aplicativo padrão que troca o ícone troca o texto do Tipo.

## O que a VM mediu (já registrado em `.state/p8/w47/vm/icons/icons-*/table.json`, campo `type`, e nas capturas `shots/after-dark-x-*.png`; a VM não foi religada nesta onda)

| Arquivo | de fábrica | VLC padrão (`.mp4 .mkv .mp3 .avi .flac`) | Notepad++ padrão (`.txt .log .ini .json .md .csv .py`) | órfão / restaurado |
|---|---|---|---|---|
| `.avi` | `Arquivo AVI` | **`AVI Video File (VLC)`** | — | `Arquivo AVI` |
| `.mkv` `.mp3` `.mp4` `.flac` | `Arquivo MKV` … | **`MKV Video File (VLC)`**, `MP3 Audio File (VLC)`, `MP4 Video File (VLC)`, `FLAC Audio File (VLC)` | — | `Arquivo <EXT>` |
| `.txt` | `Documento de Texto` | — | **`Arquivo TXT`** | `Documento de Texto` |
| `.log` | `Documento de Texto` | — | **`Arquivo LOG`** | `Documento de Texto` |
| `.ini` | `Parâmetros de configuração` | — | **`Arquivo INI`** | `Parâmetros de configuração` |
| `.json .md .csv .py` (sem aplicativo) | `Arquivo JSON` … | — | `Arquivo JSON` … (igual) | igual |
| `.wav .mov .webm .m4a .ts` (VLC não é o padrão) | `Arquivo <EXT>` | igual | — | igual |
| `.zip` `.pdf` `.html` `.png` `.jpg` `.exe` `.dll` `.bat` `.js`, pasta | próprios | igual | igual | igual |

Leitura (o mecanismo é o texto `FriendlyTypeName` do ProgID efetivo, o mesmo da Parte 1, item 2):

1. **Aplicativo que registra uma descrição para o tipo (VLC)**: o texto é a descrição dele seguida do nome curto do aplicativo entre parênteses, «`<descrição> (<aplicativo>)`». O texto vem do instalador do VLC (em inglês; o Windows não traduz).
2. **Aplicativo escolhido por «Escolha um aplicativo no seu PC» (Notepad++)**: o ProgID criado pelo Windows não tem descrição; o tipo cai no texto genérico «Arquivo <EXT>» e **perde** a descrição específica do app anterior (`Documento de Texto`, `Parâmetros de configuração`).
3. **Só os tipos cujo padrão mudou** mudam; o resto da pasta fica igual. Voltar à associação anterior (órfão, restaurado) devolve o texto de antes.
4. **Mesmo texto em todo lugar**: coluna Tipo (Detalhes), painel de detalhes (`Tipo   MP4 Video File (VLC)`), diálogo Abrir (`AVI Video File (VLC)` na coluna Tipo). A coluna corta com reticências quando estreita (`FLAC Audio File (...`).
5. Ordenar por Tipo compara o texto exibido (o app já faz isso desde a depuração 6).

## O que o app faz (Linux)

Formato: **`<texto atual do tipo> (<Name= do .desktop do aplicativo padrão>)`**, ex. `Documento de Texto (Editor de Texto)`, `Arquivo MP4 (VLC media player)`.

| Decisão | Por quê |
|---|---|
| Segue o caso do VLC (item 1), não o do Notepad++ (item 2) | todo aplicativo com `.desktop` está «registrado»; o caso «sem descrição» do Windows equivale, aqui, a **tipo sem aplicativo**, que já fica como hoje |
| O texto do tipo continua o atual (`Arquivo AVI`, `Documento de Texto`, `Pasta compactada`, por extensão, traduzido nos 53 idiomas) e o aplicativo vem depois | o Windows usa a descrição que o aplicativo trouxe; o Linux não tem esse texto por tipo (`.desktop` não o traz), então o rótulo existente faz esse papel e nada se perde nem muda de grupo ao ordenar |
| Nome do aplicativo = `Name=` do `.desktop` (`g_app_info_get_name`: traduzido pelo sistema pelo GLib) | é o nome que o usuário vê no resto do desktop (o VLC mostra «VLC», aqui «VLC media player») |
| Mesma elegibilidade do ícone (`ExplorerAppIcons`): arquivos regulares com aplicativo padrão; **não** pastas, atalhos, `.desktop`, programas e scripts, nem tipos sem aplicativo | medido: nada disso muda no Windows |
| Aplicativo sem ícone no tema: o nome aparece mesmo assim (ícone genérico) | o texto vem do `.desktop`, não do ícone |
| **Nenhum texto novo**: o padrão `%1 (%2)` já existe e está traduzido (contexto `QObject`, o do «nome (n itens)»), `explorerTypeTextWithApp` o reutiliza | em RTL os parênteses se espelham pelo bidi; sem `.ts`/lote novo |

Onde: `explorerTypeTextOfInfo` (coluna, `ExplorerFolderProxy::data`), cache de ordenação `typeTextOfInfo`/`lessThan` (chave: tipo MIME + sufixo), dica (`explorerInfoTipText`), painel de detalhes (`describe`), e por herança a pesquisa, a Lixeira («Tipo de item») e o diálogo Abrir/Salvar (`FdProxy`), que usam o mesmo `data()`.

### Custo e atualização

* **Nada por arquivo**: o nome vem do mesmo `Entry` por tipo MIME que o ícone (`appNameFor` → `QHash` por ponteiro; uma resolução por tipo, 27 para 30 extensões em 50 000 arquivos, a mesma batida da Parte 2). A ordenação monta o texto **uma vez por (tipo, sufixo)**: 30 textos em 50 000 linhas (`explorerTypeTextBuildsForTests`), nunca por comparação; duas linhas do mesmo (tipo, sufixo) compartilham a mesma `QString` e nem passam pelo `QCollator`.
* **Sem F5**: quando a resolução de um tipo muda de nome (primeira resposta, `mimeapps.list` trocado, `.desktop` removido/instalado), `Notifier::namesChanged` faz cada proxy emitir `dataChanged` da coluna Tipo, esquecer o cache e, se estiver ordenado por Tipo, `invalidate()`: o texto e a ordem seguem. Uma reescrita que não muda nenhum nome (rajada de gravações do mesmo `mimeapps.list`) **não** emite nada. O painel de detalhes já se atualiza pelo `dataChanged` do modelo.
* Ao abrir uma pasta ordenada por Tipo, a primeira ordenação usa o texto sem aplicativo (os tipos ainda não foram resolvidos) e uma segunda ordenação acontece quando o lote volta (~poucos ms, uma vez por tipo novo e por mudança de padrão).

### Medição (50 000 arquivos, 30 extensões; `tst_apptype`, binário de depuração, o MESMO binário com a função ligada/desligada, CPU da thread, melhor de 3)

| | desligado | ligado |
|---|---|---|
| ordenar por Tipo (ms) | 694-730 | 700-712 (razão 0,98-1,02) |
| resoluções de aplicativo | 0 | 27 (≤ 30) |
| textos montados na ordenação | 30 | 30 |

Limite do teste: ligado ≤ 1,05 × desligado + 5 ms. O atalho «mesma `QString` = mesmo texto» faz o ligado e o desligado ficarem **abaixo** do código anterior em pastas com poucos tipos.

### Testes

`tests/appicons/tst_apptype.cpp` (ctest `appicons-type`, só com `EXPLORER_TEST_HOOKS`; XDG privado, aplicativos falsos, nada executado): texto de `a.txt`, `.mp4`, `.mp3`, `.png`, aplicativo sem ícone; tipo sem aplicativo / pasta / script iguais aos de hoje (mesmo com `inode/directory` e `x-shellscript` no `mimeapps.list`); dica e painel de detalhes; troca do `mimeapps.list` por fora muda o texto **e a ordem** (dois arquivos sem extensão, mesmo rótulo «Arquivo», tipos diferentes: o aplicativo decide), três vezes seguidas; `.desktop` removido/recriado; reescrita sem efeito; 50 000 arquivos (resoluções, textos montados, CPU). Mutações (cada uma derruba): texto antigo (RED: 7 testes), sem cache da ordenação (`builds`), texto em pasta (`theTypeColumn…`), sem re-ordenar (`changingTheChoice…`), sem descartar o cache ao mudar nomes, `namesChanged` sempre (`aRewrite…`), sem cache por tipo (4 testes).

### O que não pôde ser conferido na VM (desligada nesta onda)

* A ordem real da coluna Tipo com o texto do VLC (assume-se, como na depuração 6, que o Windows compara o texto exibido).
* O Tipo do Windows na Lixeira e na dica (`infotip`) com o VLC como padrão (não houve captura: o app usa o mesmo texto da coluna).
* Nomes de aplicativo longos: a coluna do Windows corta com reticências (visto em `FLAC Audio File (…`); o app já corta o texto da coluna do mesmo jeito.
* Aplicativos «empacotados» (Bloco de Notas, Media Player, Fotos) **não** acrescentam o nome no Windows (de fábrica: `Documento de Texto`, `Arquivo AVI`); no Linux não há essa distinção (todo padrão é um `.desktop`), então todo aplicativo padrão aparece.
* Caixa de confirmação de exclusão e «Propriedades» (`Tipo de arquivo: … (.ext)`, que no Windows mostra «Abre com» à parte) ficam como estavam.

### Limites conhecidos

* O nome vem do `Name=` na língua do **sistema** (GLib), não da língua escolhida no app.
* Mudar só o `Name=` de um `.desktop` instalado passa pelo mesmo watcher (evento de `*.desktop`) e re-resolve o tipo (por construção; o teste cobre remover/recriar o arquivo, não editar o `Name=`).
* Os testes que comparam o texto do Tipo de um arquivo real (`explorer-hover`, `explorer-details`) aceitam o « (aplicativo)» que a máquina do teste tem como padrão; `filedialog-look` (largura das colunas do diálogo) desliga a função (gancho) porque nenhuma fixture conhece o aplicativo da máquina. Na prática, um texto longo (`Documento de Texto (Editor de Texto)`) corta no meio no diálogo Abrir/Salvar com o texto inteiro na dica, como o Windows corta `FLAC Audio File (…`; a coluna do diálogo não foi alargada por causa do aplicativo.
