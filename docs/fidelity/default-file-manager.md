# Gerenciador de arquivos padrão (botão nas Preferências) — desenho, limites, provas

Autor: Grekto · onda 49 · ramo `phase8/w49-defaultfm` · pedido: «um botão nas preferências pra definir o explorer como app padrão do sistema ou reverter».
Convenção: **PROVADO** = há teste que roda e passa (`tests/defaultfm/tst_defaultfm.cpp`, slot entre crases) · **INFERIDO** = dedução minha.

## 1. Decisão

O instalador continua **não mexendo** em MIME (`docs/INSTALL.md`, `.deb` sem scripts de manutenção). O botão é o único caminho que grava o `mimeapps.list`, é **opt-in** (nada é gravado até o clique + confirmação, Cancelar é o padrão da caixa) e **reversível**, como o portal de arquivos (`file-dialog-portal.md`): só no nível do usuário (`~/.config`, `~/.local`), nunca `sudo`/`pkexec`, nunca `/usr` nem `/etc`.

Onde: Preferências › **Outros aplicativos**, grupo **Gerenciador de arquivos padrão**, no topo da página (`ExplorerDefaultFmBox`, `pcmanfm/explorerdefaultfmbox.*`; a lógica sem GUI está em `pcmanfm/explorerdefaultfm.*`). Age na hora, sem esperar o OK, como Idioma e o portal.

## 2. O que grava e onde

| Quem | O quê | Onde |
|---|---|---|
| `g_app_info_set_as_default_for_type` (GIO) | `inode/directory=explorerqt.desktop` em `[Default Applications]` **e** o id acrescentado em `[Added Associations]` (o GLib reescreve o arquivo inteiro: comentários se perdem) | `$XDG_CONFIG_HOME/mimeapps.list` |
| o módulo, **antes** de chamar o GIO | registro do estado anterior (`default-fm-backup.json`, modo 0600): o arquivo inteiro (base64), as linhas de `inode/directory` nos três grupos, quem era o padrão efetivo e se a entrada era explícita, o SHA-256 antes/depois | `$XDG_STATE_HOME/explorerqt/` (`~/.local/state/explorerqt/`) |

Tipos: só **`inode/directory`** (`kTypes`). O `.desktop` do ExplorerQt declara só ele; `application/x-gnome-saved-search` (busca salva) e `x-directory/normal` (nome antigo) não são atendidos pelo app, então não são tocados. O id do atalho vem de `QGuiApplication::desktopFileName()` + `.desktop` (`explorerqt.desktop`, o que o instalador grava em `~/.local/share/applications/`).

## 3. Reverter

1. Arquivo ainda **igual ao que o GLib gravou** (SHA-256 do registro): volta o arquivo antigo **byte a byte**; se não existia, o arquivo é **removido**. **PROVADO** `settingWithoutAnEntryAndRevertingRemovesWhatWasCreated`, `withoutAMimeappsListAtAllTheFileIsRemovedAgain`, `anExplicitEntryComesBackExactly`, `twoRoundTripsLeaveNoResidue` (diff da árvore inteira = vazio).
2. Arquivo **mudado depois** por outro programa: só as linhas do ExplorerQt são editadas (linha a linha, o resto fica): a entrada que criamos é **removida** (não vira «o app atual»); o id sai de `[Added Associations]` salvo se já estava lá; o registro antigo em `[Removed Associations]` volta. **PROVADO** `aFileEditedAfterwardsKeepsTheEditAndLosesOnlyOurLines` (com e sem entrada anterior), `aRecordWithoutTheAfterHashStillReverts`.
3. Aplicativo anterior **desinstalado**: a entrada é removida, não regravada. **PROVADO** `aPreviousApplicationThatIsGoneIsNotWrittenBack`.
4. **Outro programa trocou o padrão** depois (não é mais o ExplorerQt): nada é sobrescrito; mensagem diz quem é o padrão agora; o registro é descartado (nada nosso está ativo). **PROVADO** `whenAnotherProgramChangedTheDefaultNothingIsOverwritten`, `whenOurDefaultIsStillThereButTheRecordIsStaleSettingAgainStartsFresh`.
5. Registro ilegível: recusa sem adivinhar (`anUnreadableRecordIsNotGuessedAt`). Dois processos: `QLockFile`.

## 4. Recusas (nada muda, o motivo aparece numa caixa)

| Caso | Código | Por quê é recusado |
|---|---|---|
| `mimeapps.list` somente leitura | `mimeapps-readonly` | medido: o GLib o **substitui por rename** (vira 0600) apesar do `chmod a-w`; o `a-w` é um «não mexa» do usuário. **PROVADO** `aReadOnlyMimeappsListIsRefusedWithItsReason` |
| `mimeapps.list` é link simbólico (dotfiles) | `mimeapps-symlink` | medido: o GLib troca o link por arquivo comum. **PROVADO** `aSymlinkedMimeappsListIsNotReplacedByAFile` |
| pasta sem permissão de escrita / não é arquivo comum / grande demais | `config-dir-unwritable`, `mimeapps-not-file`, `mimeapps-too-large` | `aFolderWithoutWritePermissionIsRefused` |
| `<desktop>-mimeapps.list` com `inode/directory` (prioridade maior que o `mimeapps.list`) | `overridden` | medido: a escolha não valeria; o módulo confere o padrão **efetivo** depois de gravar e desfaz a tentativa. **PROVADO** `aHigherPriorityFileUndoesTheAttempt` |
| sem atalho do ExplorerQt, ou o programa dele não existe (cópia rodando do build / portátil) | `not-installed` | botão **desabilitado** com a dica. **PROVADO** `aCopyWithoutALauncherCannotBeSetAsTheDefault`, `aLauncherWhoseProgramIsGoneCannotBeSetEither`, `withoutALauncherTheButtonIsDisabledWithAHint` |

Falha do GIO: `gio-failed` (mensagem do GLib), a tentativa é desfeita. Falha ao guardar o registro: `backup-failed`, e **nada** é mudado.

## 5. O estado vem do sistema

O botão lê `g_app_info_get_default_for_type("inode/directory")` (o que os outros programas veem), não um setting: ao abrir a página, depois de cada ação e quando o `mimeapps.list` ou os `.desktop` mudam. A observação reaproveita o **watcher único** de `ExplorerAppIcons` (GFileMonitor sobre `mimeapps.list` e `applications/`, janela de 400 ms): ganhou o sinal `Notifier::associationsChanged()`; **nenhuma instância de inotify nova** (`theBoxAddsNoInotifyInstance`). Mudança externa aparece em ~0,4 s (`anExternalChangeShowsWithinOneSecond`, medido 404 ms no gate).

Estados do botão: sem atalho → desabilitado + dica · outro app é o padrão → «Definir como gerenciador de arquivos padrão» · padrão definido por este botão → «Reverter ao gerenciador anterior» e a linha «Antes deste botão:» com o nome lido do `.desktop` do anterior (ou «escolha automática do sistema», «não está mais instalado», «Nenhum») · ExplorerQt é padrão mas sem registro nosso → «Reverter…» desabilitado com a explicação.

## 6. O que ficou fora

- **`org.freedesktop.FileManager1`**: o app **não** o implementa (`docs/ARCHITECTURE.md`: «does not register or queue for FileManager1»). Então o botão **não** faz o «Mostrar na pasta» de navegadores e outros apps abrir o ExplorerQt, e a caixa de confirmação diz isso. Implementar o serviço (e o `~/.local/share/dbus-1/services/org.freedesktop.FileManager1.service`) é uma rodada própria: ver `pcmanfm/org.freedesktop.FileManager1.xml` (só o esqueleto da interface).
- Nada em `/etc/xdg`, `/usr/share/applications` nem `defaults.list`.
- O diálogo Abrir/Salvar não tem Preferências: não tem este botão.

## 7. Testes

`tests/defaultfm` (HOME/XDG privados criados por `main()` antes da primeira chamada do GLib, `.desktop` falsos cujo `Exec` só grava um marcador — a cada slot se confere que ninguém foi executado —, o teste **recusa rodar** se a pasta de configuração do GLib não estiver dentro da árvore privada): `defaultfm-dpr-1` (todos os slots acima, incl. a caixa pela página) e `defaultfm-textfit-dpr{1,1.5,2}-font{1,1.2,1.5}` (a caixa na página em 6 estados, claro/escuro, **em todos os idiomas dos catálogos** e espelhada). Sem gancho de teste: as entradas também compilam na configuração Release.

Mutações (um interruptor por vez no código de produção; cada uma reconstrói só `tst_defaultfm` e roda `defaultfm-dpr-1`; `.state/mut.py`, fora do repositório): reverter grava o app «atual» em vez de remover a entrada → morto por `aFileEditedAfterwards…`, `aPreviousApplicationThatIsGone…` · caminho do arquivo inteiro desligado → morto por `settingWithoutAnEntry…`, `anExplicitEntryComesBackExactly`, `twoRoundTripsLeaveNoResidue` · registro sem o estado anterior → morto por `aFileEditedAfterwards…`, `aRecordWithoutTheAfterHash…` e outros · reverter sobrescreve o padrão de outro programa → `whenAnotherProgramChanged…` · somente leitura ignorado → 3 slots · link simbólico aceito → `aSymlinkedMimeappsList…` · prioridade de `<desktop>-mimeapps.list` não conferida → `aHigherPriorityFile…` · anterior desinstalado regravado → `aPreviousApplicationThatIsGone…` · `[Added Associations]` não limpo → 2 slots · estado vindo do registro em vez do GIO → `anExternalChange…`, `anUnreadableRecord…`, `theBoxShows…` · sem atualização ao vivo → `anExternalChangeShowsWithinOneSecond`. Um sobrevivente **equivalente**: gravar o registro só *depois* da chamada ao GIO (e não antes) dá o mesmo resultado observável, porque a falha ao gravar o registro desfaz o arquivo; a ordem «registro primeiro» é defesa contra queda do processo no meio e não é observável sem matar o processo.
