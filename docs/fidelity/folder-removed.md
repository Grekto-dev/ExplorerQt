# Pasta aberta apagada por fora (depuração 4)

## O problema

QA exploratório do app instalado: com UMA aba aberta numa pasta, `rm -rf` DA PASTA por outro processo fechava a janela e **encerrava o aplicativo**
(lista de janelas de `['vanish — ExplorerQt']` para `[]`; log `folder removed` e `aboutToQuit`).

## Causa raiz (provada)

`TabPage::onFolderRemoved` (herdado do upstream) lia a opção `closeOnUnmount` de Preferências («Quando a mídia removível for desmontada: fechar a aba / ir para a
pasta pessoal»), cujo padrão é **verdadeiro** (`settings.cpp`, `CloseOnUnmount` = true), e então fazia `deleteLater()` da aba. Com uma aba só, a aba some, a janela
fecha e o app sai. A mesma opção, pensada para DESMONTAR a mídia, era aplicada também à pasta apagada (o sinal `removed` do libfm só sai com o evento `DELETED` do
monitor da própria pasta; o desmonte é outro sinal, `unmount`). Com a opção desligada o destino era a pasta pessoal, nunca o ancestral.

RED (antes da correção, `tst_folderremoved`, 4 slots): `(window gone)` com uma aba, com duas abas na mesma pasta, com uma aba numa subpasta e com a pasta-pai apagada junto.

## Windows 11 (o que o app imita)

NÃO MEDIDO nesta rodada: a VM estava sob controle de uma pessoa no console (`ControlStatus` = `user`, `CONTROL_PREEMPTED`); não se disputou a VM. Comportamento conhecido
do Explorador do Windows 11: a janela cuja pasta é apagada por outro processo **não fecha**; ela sobe para a pasta pai (e, se esta também não existe, para a próxima acima).
Quando a pasta some porque a UNIDADE foi ejetada/desconectada, o Windows fecha a janela (ver `eject-commandbar.md`). Fica a medir na VM, quando livre: criar `C:\...\pai\filha`,
abrir `filha` no Explorador, `cmd /c rmdir /s /q`, ler `Shell.Application.Windows()` (`LocationURL`) e a captura.

## O que o app faz agora

* **Pasta apagada** (`removed`): cada aba que mostra a pasta (ou uma subpasta dela) vai, sozinha, para o **ancestral existente mais próximo** (`nearestExistingAncestor`,
  `tabpage.cpp`): o pai, senão o de cima, até a raiz; a pasta pessoal só se nenhum ancestral nativo responder. Nunca fecha a aba nem a janela, com uma ou várias abas,
  seja qual for o valor de `closeOnUnmount`. A janela atualiza barra de endereços, título e ícone da aba (`folderRemovalFallbackFinished` agora chama `updateUIForCurrentPage`;
  antes a aba ia para o pai mas a barra de endereços ficava na pasta apagada: achado pelo teste).
* **Existência dos ancestrais**: `stat()` fora da thread da interface e **limitado a 400 ms** (`StartupGuard::unresponsiveNativePaths`, agora devolve também quais existem),
  em rodadas de 8 ancestrais; um ancestral que não responde (montagem de rede morta) é tratado como inexistente e a aba segue para o de cima, sem congelar a janela.
  Esquemas não nativos (sftp etc.): o pai, sem sondar.
* **Desmontar/ejetar** (`onFolderUnmount`, `MainWindow::onFolderUnmounted`, `ejectFromCommandBar`): INALTERADO. «Fechar a aba» / «ir para a pasta pessoal» seguem valendo só
  para o desmonte, e o Ejetar da barra de comandos continua levando a aba para Este Computador (`eject-commandbar.md`).

## Testes

`explorer-folder-removed` (`tests/content/tst_folderremoved.cpp`): janela real offscreen, a pasta apagada por um processo `rm -rf`, esperas por condição (QTRY):
uma aba (caminho, título e barra de endereços coerentes); duas abas na mesma pasta; uma aba numa subpasta da apagada; pasta-pai apagada junto; apagada durante a
abertura; `closeOnUnmount=false` não decide; ancestral mudo (stat de 1,5 s) pulado em < 1,4 s; desmonte continua fechando a aba. Mutações: comportamento antigo (RED:
4 falhas), sem o refresh da barra de endereços (2 falhas), ancestral sem checar a existência (3 falhas).
`explorer-content` `visualViewChoiceResyncsAfterFolderRemoval`: o destino esperado passou de «pasta pessoal» para «ancestral existente».
