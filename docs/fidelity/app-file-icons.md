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
   Fora do escopo deste pedido (anotado para o dono).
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
