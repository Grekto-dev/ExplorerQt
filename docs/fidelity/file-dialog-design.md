# Diálogo comum de arquivo (Abrir / Salvar como / Selecionar pasta) — projeto técnico (w31-fd)

Autor: Grekto. Estado: **PROJETO, nada construído.** Base: `phase8/int` 769a5fca, ramo `phase8/w31-fd`. Reconhecimento feito só lendo o código, as fontes
primárias citadas e o sistema (somente leitura). Nada foi instalado nem alterado fora deste arquivo.
Convenção: **VERIFICADO** (li o código/doc/arquivo e cito onde) · **INFERIDO** (dedução minha) · **INCERTO** (não verifiquei; dito como vem de memória ou fica como pergunta).
A medição do diálogo real na VM é de OUTRO agente (`.state/p8/w31-ref/`, ainda vazia quando escrevi): este documento **não** repete medidas; as já existentes
(M-E, onda 8) estão em `.state/p8/w8-ref/M-E/RESUMO.md` e resumidas no §2.

---------------------------------------------------------------------------------------------------------------------------------------------

## 1. Inventário das chamadas a `QFileDialog` (VERIFICADO por grep em `pcmanfm tests tools scripts`)

| # | onde | forma | modo | filtros / opções | no build? |
|---|---|---|---|---|---|
| 1 | `pcmanfm/explorermenueditor.cpp:1321` (`onExport`) | `getSaveFileName(this, "Exportar menu de contexto", $HOME/menu-de-contexto.json, "Menu de contexto (*.json);;Todos os arquivos (*)")` | AnyFile / AcceptSave | 2 filtros separados por `;;`; sem `selectedFilter`, **sem `defaultSuffix`** (o nome sem `.json` volta como veio), opções padrão (nativo permitido) | sim |
| 2 | `explorermenueditor.cpp:1327` (`onImport`) | `getOpenFileName(this, "Importar menu de contexto", $HOME, mesmo filtro)` | ExistingFile | idem | sim |
| 3 | `pcmanfm/desktopentrydialog.cpp:68` (ícone do lançador) | `getOpenFileName(this, "Select an icon", iconDir, "Images (*.png *.xpm *.svg *.svgz )")` | ExistingFile | 1 filtro (note o espaço antes do `)`: o parser tem de tolerá-lo) | sim |
| 4 | `desktopentrydialog.cpp:91` (comando, tipo Aplicativo) | `getOpenFileName(this, "Select an executable file", homeDir)` | ExistingFile | sem filtro (o diálogo põe «Todos os arquivos») | sim |
| 5 | `desktopentrydialog.cpp:99` (comando, tipo Link) | `getOpenFileUrl(this, "Select a file", QUrl(homeDir.toString()))` | ExistingFile, **URL** | sem `supportedSchemes` (só `file`) | sim |
| 6 | `pcmanfm/explorerchooser.cpp:488` («Escolha um aplicativo no seu PC», dentro do seletor «Abrir com») | instância `QFileDialog picker(&dlg, "Escolher um aplicativo", "/usr/bin")`, `ExistingFile`, `DontUseNativeDialog` | ExistingFile | **filha** do `ExplorerAppChooser`, que fecha sozinho ao perder o foco: ele anda pela cadeia `parentWidget()` de `QApplication::activeWindow()` (`explorerframeddialog.cpp:118-122`) — o novo diálogo **tem de ser filho widget** dele, senão o seletor some | sim |
| 7 | `pcmanfm/desktoppreferencesdialog.cpp:276,320,346` | `Fm::FileDialog` (imagem, `ThumbnailMode`, tamanho/splitter guardados em `Settings`) e 2× `QFileDialog` `Directory`+`ShowDirsOnly` | ExistingFile / Directory | filtro montado de `QImageReader::supportedImageFormats()` | **não**: `desktoppreferencesdialog.cpp` não está em `pcmanfm/CMakeLists.txt` (modo desktop morto). Migrar só para não deixar código morto divergente; sem teste possível |
| 8 | `pcmanfm/launcher.cpp:28` | só `#include <QFileDialog>` (sem uso) | — | — | sim: apagar o include |
| 9 | testes: `tests/dialogtheme/tst_dialogtheme.cpp:132` (linha `filedialog`), `tests/dialogskin/tst_dialogskin.cpp` (228-235, 572, 640-655) | `QFileDialog` com `DontUseNativeDialog` | — | cobrem a **skin** do `QFileDialog` (706×473, folha escura, coluna de data, decisão «é nativo?») | — |

Conclusões: (i) todos os chamadores reais são **locais ao app** (Preferências/menus/lançador/seletor); nenhum usa `defaultSuffix`, `confirmOverwrite`, `labelText`, `setNameFilters` com
`HideNameFilterDetails`, múltiplos arquivos (`getOpenFileNames`) nem `getExistingDirectory` **em código compilado** — a API completa do §4 é para o futuro (b)/(c) e para o modo CLI,
não para os chamadores de hoje. (ii) Hoje a skin (`pcmanfm/explorerdialogskin.cpp`) **veste** o `QFileDialog` do Qt só quando o app usa o de widgets
(`platformMayShowNatively`, linhas ~291-309, espelha `canBeNativeDialog()`); com um tema de plataforma que tenha diálogo nativo (GTK3/Portal) o usuário vê o **nativo**, que não é tocado.
O `QFileDialog` é vestido em `Skin::applyLook` (~319-336: botões 60+26=86 px, folha escura `#191919/#333333/#383838`), `Skin::eventFilter` caso `Show` (~534: `resize(706×473 + margens)`) e
`scheduleFileColumns` (colunas da data). Ver `docs/fidelity/dialog-skin.md` §2-§4 (a barra de endereço, a barra de comandos e o painel de navegação do Windows estão marcados «NÃO reproduzido»).

**Achado importante:** o libfm-qt fixado em `.deps/src/libfm-qt/src` já traz `Fm::FileDialog` (`filedialog.cpp`, 1469 linhas, QDialog próprio sobre `FolderView`/`ProxyFolderModel`) e
`Fm::FileDialogHelper : QPlatformFileDialogHelper` com a função C `createFileDialogHelper()` (`filedialoghelper.cpp:451`), e os cabeçalhos entram no overlay
(`.state/libfm-overlay-prefix/include/libfm-qt6/{filedialog,filedialoghelper}.h`). Útil como **referência de lógica** (`parseNames` com aspas, `suffix()`, `accept()`), não como base: aparência
própria do upstream (`filedialog.ui`), aviso de sobrescrever com `QMessageBox::warning` em inglês (`tr("%1 already exists.\nDo you want to replace it?")`) e verificação por `QFileInfo::exists` seguida de aceitar
(janela de corrida, §6), `QMessageBox::critical(tr("Error"), tr("Please select a file"))`. O app só o usa no código morto da linha 7.

---------------------------------------------------------------------------------------------------------------------------------------------

## 2. O que já existe e o que falta

### 2.1 Reaproveitável (nomes reais, VERIFICADO salvo nota)

| peça | arquivo / classe | uso no diálogo | cuidado |
|---|---|---|---|
| Moldura Win11 (raio 8, faixa de 30 px, X, sombra) | `ExplorerDialogChrome` (`explorerdialogchrome.h`), vestida por `ExplorerDialogSkin` a qualquer `QDialog` com layout; `ExplorerFramedDialog` (tamanho fixo, `followApp`) | **recomendo `QDialog` comum + skin**: a skin já dá redimensionamento pelas bordas, tema vivo claro/escuro, faixa de botões e a 706×473; o `ExplorerFramedDialog` é de tamanho fixo (`setClientSize`) | a skin decide por `qobject_cast<QFileDialog*>` em 4 lugares (`applyLook`, `dress`, `Show`, `scheduleFileColumns`): trocar por uma propriedade (`explorerFileDialog=true`) é o único hunk da skin |
| Tema vivo claro/escuro | `ExplorerDialogTheme::paletteIsDark()`, `ExplorerDialogSkin::styleSheetFor/paletteFor(dark)`, `applyExplorerNavStyle`, `explorerApplyContentTheme(view, dark)` | já seguem `ApplicationPaletteChange` | lição w19: «folha antes, paleta depois», um turno depois |
| Barra de endereço / breadcrumb | `Fm::PathBar` + camada `BreadcrumbBehavior`/`CrumbFlyout` (`explorerbreadcrumb.h`), `ExplorerAddressIcon` | trilha clicável + flyouts de subpastas | hoje montada pelo `MainWindow::createPathBar` (mainwindow.cpp ~106-121); **INCERTO** se `BreadcrumbBehavior` se prende a uma `PathBar` fora da `MainWindow` sem hunk (ler a construção; é a 1ª tarefa do lote UI-b) |
| E/S segura do breadcrumb | `CrumbIO::{Listing, scan, MountTable, isRemoteMountCached, kDefaultScanLimit=100000}` | **base do autocompletar de nomes** e da proteção contra montagens remotas (`remote`, `timedOut`, `truncated`) — nada de listar em thread da GUI | já tem testes no app principal (INFERIDO: `tests/bars`, `tests/nav`) |
| Edição de caminho | `Fm::PathEdit` (libfm) | **só completa SUBPASTAS** (`pathedit.cpp:35-60`: filtra `G_FILE_TYPE_DIRECTORY`, anexa `/`) e usa `BlockingQueuedConnection` | serve para o campo de endereço editável; **não serve** para «Nome do arquivo» (precisa de arquivos + filtro) |
| Painel de navegação | `setupExplorerNav(Fm::SidePane*, QSplitter*)`, `explorerNavTree`, `kExplorerNavPaneWidth=158`, PlacesModel | árvore Acesso rápido/Este Computador/Rede | `explorerstyle_nav.cpp` tem 2 casts `Application*>(qApp)` (ok dentro do app; **proibido** para (b)); sem menu de contexto de montar/ejetar no diálogo (decisão: manter só navegação) |
| Vista de arquivos | `Fm::FolderView` + `ExplorerFolderProxy` (`explorercontent.h`) + `ExplorerContentStyle` + `explorerApplyDetailsOrder` (Nome, Data de modificação, Tipo, Tamanho) + `explorerApplyContentTheme` | detalhes/lista/ícones com as linhas de 28 px já medidas | **não** reaproveitar `PCManFM::View`/`TabPage` (menus de contexto, DnD, lançador, 8+24 casts de `Application`, abre arquivos no 2º clique): criar `ExplorerFdView : Fm::FolderView` mínimo, sem DnD de saída, sem miniaturas por padrão |
| Barra de comandos | botões/ações da `MainWindow` e `explorerchrome.*` (**INCERTO** o que de lá é reutilizável: não li) | referência de métricas; o diálogo tem só «Organizar ▾», «Nova pasta», modo de exibição, painéis | construir pequena à mão (QToolButton + `QMenu` já estilizado pelo app) |
| Ícones | `ExplorerIcons::icon(name)`, `ExplorerFileIcon` | ícones de arquivo/pasta/setas dos três temas (Fluent/redesenhado/Windows) | usar só nomes já existentes (`tests/icons` varre os papéis) |
| Datas/tamanhos/tipo | `ExplorerDateTime`, `ExplorerDetails::formatSize`, tipos em `explorercontent.cpp` (`ctr("File folder")`) | colunas | — |
| Ajuste de texto | `explorertextfit.h` (`TextFitProvider`, `kTextFitElidableRole`), `ExplorerElidedLabel` | rótulos/linhas elididas **com tooltip idêntico ao texto** (regra do audit, font 150 %) | cobertura obrigatória em `tests/textfit` |
| Texto hostil | `PCManFM::explorerSafeText` / `ExplorerSafeText::safeName` | **todo** nome exibido fora da lista (rótulos, avisos, título de sobrescrever, campo Nome ao preencher da seleção) | exibir como `Qt::PlainText`; ver §6 |
| Caixas | `ExplorerMessageBox` (não é `QMessageBox`) | «Confirmar Salvar como», «arquivo não existe», erros de nome | já tem escudo de 400 ms, foco seguro, texto plano |
| Seletor de arquivo filho | `ExplorerAppChooser` fecha-ao-perder-foco | o diálogo precisa ser descendente widget (item 6 do §1) | teste de regressão |
| i18n | `QCoreApplication::translate("Ctx","literal")` (lupdate só enxerga literais; w34e), 57 `.ts` em `pcmanfm/translations/` (os «54 idiomas» do pedido: **conferir** a contagem exata antes do lote), `tools/i18n/{ts_merge_new,fill_en,en_catalog}.py` | strings novas | receita da skill itens 31/35 |
| Persistência atômica | `ExplorerFolderViews` (arquivo no perfil, escrita atômica) | molde para lembrar tamanho/modo/colunas do diálogo | **sem** histórico de arquivos recentes |

### 2.2 O que falta construir (nada disto existe)

1. **Rodapé** «Nome do arquivo:» (combo editável) + «Tipo:» (combo de filtros) + botões Abrir/Salvar/Selecionar pasta e Cancelar (86×24, medido), Alt+mnemônicos.
2. **Resolução do que o usuário digitou** (caminho absoluto/relativo/`~`/variáveis?, pasta → navega, curinga → filtro, vários nomes entre aspas, nome inexistente → aviso, URL/GIO).
3. **Filtros**: parser de `"Texto (*.txt *.md);;Todos (*)"`, `HideNameFilterDetails`, `selectedNameFilter`, aplicação ao proxy do libfm (`Fm::ProxyFolderModelFilter`).
4. **Extensão padrão** (`defaultSuffix`) e troca ao mudar o filtro (decisão pendente da VM).
5. **Confirmação de sobrescrever** (título/botões/foco/Esc medidos: «Confirmar Salvar como», padrão **Não**, Esc não fecha — M-E §2) sem TOCTOU (§6).
6. **Organizar ▾** (Recortar/Copiar/Colar? Desfazer? Selecionar tudo, Layout, Excluir, Renomear, Propriedades — **perguntar à VM** o que existe no diálogo real), **Nova pasta** (cria + renomeia inline; ver `explorerrenameprompts.*` para o fluxo de renomear; **INCERTO** se serve fora da janela principal), modos de exibição, painel de visualização (opcional, fora da fase 1).
7. **Busca** do campo no canto superior direito («Pesquisar em X»): fase 1 = **filtra a pasta atual por substring** (como o filtro de `TabPage`), nada de busca recursiva (custo/privacidade: §6).
8. **Autocompletar** do campo Nome (arquivos + pastas da pasta atual, filtrados) com popup no estilo do app; **assíncrono** (usar `CrumbIO::scan`).
9. **Memória** de tamanho/posição/modo/larguras (por perfil) e de **última pasta por chamador** (opcional, desligável).
10. **Modo CLI** `explorerqt --file-dialog ...` (§4.1) e a API pública (§3).
11. Teste de tudo (§5).

---------------------------------------------------------------------------------------------------------------------------------------------

## 3. API proposta: `ExplorerFileDialog`

Namespace global (como as outras `Explorer*`), `pcmanfm/explorerfiledialog.{h,cpp}`. Princípio: **trocar `QFileDialog::` por `ExplorerFileDialog::` nos chamadores sem tocar nos argumentos.**
Reutiliza `QFileDialog::Options/Option/FileMode/AcceptMode/DialogLabel` (só tipos; incluir `<QFileDialog>` não cria nenhum widget do Qt).

```cpp
class ExplorerFileDialog : public QDialog {           // QDialog comum, vestido por ExplorerDialogSkin (propriedade explorerFileDialog)
    Q_OBJECT
public:
    using FileMode = QFileDialog::FileMode;          // AnyFile, ExistingFile, ExistingFiles, Directory
    using AcceptMode = QFileDialog::AcceptMode;      // AcceptOpen, AcceptSave
    using Option = QFileDialog::Option; using Options = QFileDialog::Options;
    using DialogLabel = QFileDialog::DialogLabel;    // LookIn, FileName, FileType, Accept, Reject

    explicit ExplorerFileDialog(QWidget* parent = nullptr, const QString& caption = {}, const QString& directory = {}, const QString& filter = {});
    // estado (mesmos nomes do QFileDialog)
    void setFileMode(FileMode); void setAcceptMode(AcceptMode); void setOption(Option, bool = true); void setOptions(Options);
    void setDirectory(const QString&); void setDirectory(const QUrl&); QString directoryPath() const; QUrl directoryUrl() const;
    void selectFile(const QString& nameOrPath); void selectUrl(const QUrl&);
    void setNameFilters(const QStringList&); void setNameFilter(const QString&);     // aceita ";;" em setNameFilter
    void selectNameFilter(const QString&); QString selectedNameFilter() const;
    void setDefaultSuffix(const QString&);            // sem ponto ("txt"); só no Salvar; não duplica extensão já presente
    void setLabelText(DialogLabel, const QString&);   // texto do chamador é exibido como PlainText
    void setSupportedSchemes(const QStringList&);     // "file" por padrão; "sftp","smb"... via GIO (§3.2)
    void setConfirmOverwrite(bool);                   // = !DontConfirmOverwrite
    // resultado
    QStringList selectedFiles() const; QList<QUrl> selectedUrls() const;   // só lido depois de accepted
    // estáticos: assinaturas idênticas às do QFileDialog
    static QString getOpenFileName(QWidget* parent = nullptr, const QString& caption = {}, const QString& dir = {}, const QString& filter = {}, QString* selectedFilter = nullptr, Options = {});
    static QStringList getOpenFileNames(/* idem */);
    static QString getSaveFileName(/* idem */);
    static QString getExistingDirectory(QWidget* parent = nullptr, const QString& caption = {}, const QString& dir = {}, Options = ShowDirsOnly);
    static QUrl getOpenFileUrl(...); static QList<QUrl> getOpenFileUrls(...); static QUrl getSaveFileUrl(...); static QUrl getExistingDirectoryUrl(...);
Q_SIGNALS: void fileSelected(const QString&); void filesSelected(const QStringList&); void currentChanged(const QString&); void directoryEntered(const QString&); void filterSelected(const QString&);
    // gancho de teste e do CLI: sem ele os estáticos chamam exec()
    static void setScriptForTesting(std::function<void(ExplorerFileDialog&)> script);
};
```

Semântica (referência: docs do Qt 6 `QFileDialog`, lidos em doc.qt.io/qt-6/qfiledialog.html; VERIFICADO o que cito):
- `Options`: `ShowDirsOnly`, `DontResolveSymlinks` (**padrão do Qt no Unix: resolver** — «if /usr/tmp is a symlink to /var/tmp, the dialog changes to /var/tmp after entering /usr/tmp»; decisão: manter o padrão do Qt para a **pasta corrente** e **nunca** resolver o último componente do arquivo escolhido; resolução em thread de fundo com prazo), `DontConfirmOverwrite`, `DontUseNativeDialog` (aceito e **ignorado**: este diálogo nunca é nativo; documentar que o `AA_DontUseNativeDialogs` também é irrelevante), `ReadOnly` (sem «Nova pasta», sem renomear/excluir), `HideNameFilterDetails` (mostrar «Texto» em vez de «Texto (*.txt *.md)»), `DontUseCustomDirectoryIcons` (sempre ícone padrão de pasta).
- `FileMode`: `ExistingFile` (1 arquivo existente), `ExistingFiles` (≥1), `AnyFile` (Salvar, ou Abrir de nome ainda inexistente), `Directory` (+`ShowDirsOnly` mostra só pastas; `getExistingDirectory` usa `ShowDirsOnly` por padrão).
- Filtros: `"Texto (*.txt *.md)"`: rótulo + padrões entre o **último** par de parênteses; padrões separados por espaço (e por `;`? INCERTO: o Qt aceita só espaço; a VM/Windows usa `;` — aceitar os dois), comparação **sem diferenciar maiúsculas** (como o Qt em arquivos), tolera espaço antes de `)` (item 3 do §1), `*` sozinho = tudo, filtro vazio = «Todos os arquivos (*)». `selectedFilter` (ponteiro) recebe o rótulo **completo original** do filtro escolhido.
- Retorno em cancelamento: `QString()` / lista vazia / `QUrl()` (igual ao Qt).
- **URLs não locais via GIO**: `getOpenFileUrl(..., supportedSchemes)` — só aceita esquemas listados; navegação em `sftp://`, `smb://` etc. pela infraestrutura do libfm (`Fm::FilePath`/`Fm::Folder`, já usada pela janela principal); `selectedFiles()` com esquema não local devolve o **caminho FUSE do gvfs** quando existe (`/run/user/<uid>/gvfs/...`, INFERIDO) e vazio caso contrário; o chamador de `QString` nunca recebe URI crua. **Decisão a confirmar pelo usuário**: fase 1 suporta só `file`; remotos entram na fase 2 (a listagem remota na thread da GUI é o risco do §6).
- **Modal/dono**: `exec()` modal de aplicação ao `parent`; sem `parent` usa `activeWindow()`; transiente ao dono (X11: `WM_TRANSIENT_FOR`); nenhum arquivo é tocado até `accept()`.

### 3.1 Núcleo lógico sem GUI — `ExplorerFd::` (`pcmanfm/explorerfdcore.{h,cpp}`, só QtCore)

Tudo que decide fica aqui, testável sem display, com **costura de sistema de arquivos** (`ExplorerFd::Fs` com `stat/lstat/listar`) para simular pasta que trava, link, nome hostil, permissões:

```cpp
namespace ExplorerFd {
struct NameFilter { QString label /*completo*/, display /*sem detalhes*/; QStringList patterns; };
QList<NameFilter> parseNameFilters(const QStringList& filters /*aceita ";;"*/, bool hideDetails);
bool matches(const NameFilter&, const QString& fileName);               // case-insensitive, só o nome (nunca o caminho)
QStringList splitTypedNames(const QString& text, bool* ok);             // "a b.txt" "c.txt" ; uma palavra sem aspas = 1 nome (espaços incluídos); aspas desbalanceadas -> ok=false
enum class Typed { Empty, File, ExistingFolder, MissingFile, MissingFolder, Wildcard, InvalidName, TooLong, NotAllowedHere, Remote };
struct Resolved { Typed kind; QString path /*absoluto, sem resolver o último componente*/; QString filterToApply; QString reason; };
Resolved resolveTyped(const QString& typed, const QString& currentDir, FileMode, AcceptMode, const Fs&, const Policy&);   // ~ e $VARS só se Policy permitir
QString withDefaultSuffix(const QString& name, const QString& defaultSuffix, const NameFilter* current);   // não duplica "x.txt"+txt; nome terminado em '.' ?
enum class Overwrite { No, AskUser, Refuse /*pasta/dispositivo/FIFO*/ };
Overwrite overwritePolicy(const FileFacts& existing, bool confirmEnabled);   // decide por lstat; a decisão final é de ExplorerFd::commit()
Result commit(...);   // reconfere identidade (dev, ino, mtime ns, tipo) logo antes de devolver; se mudou desde a pergunta, repergunta (§6)
bool validComponent(const QString& name, QString* why);                 // sem '/', NUL, "." ".." ; ≤255 BYTES UTF-8; sem controle/bidi (explorerSafeText)
QStringList orderForReturn(...);                                        // ordem estável da seleção
}
```
Regras que a VM tem de confirmar (§7) ficam em `Policy` (um struct de decisões nomeadas), para o lote de lógica não esperar a medição: valor padrão = comportamento do `QFileDialog`/Windows medido em M-E; trocar depois é uma linha.

### 3.2 Unidades da UI (arquivos novos, prefixo `explorerfd`)

`explorerfiledialog.{h,cpp}` (classe + estáticos + máquina de estados do botão padrão) · `explorerfdparts.{h,cpp}` (barra de endereço + painel + barra de comandos + `ExplorerFdView`) ·
`explorerfdfooter.{h,cpp}` (Nome + Tipo + botões + autocompletar + caixas) · `explorerfdcli.{h,cpp}` (§4.1). Sem `Application*>(qApp)` em nenhum deles (a fase (b) depende disto): configuração entra por um
`ExplorerFd::Environment` (ponteiros para o armazenamento, tema, ícones) que o app preenche uma vez.

### 3.3 L0 (feito): API congelada nos cabeçalhos e diferenças em relação ao texto acima

Os cabeçalhos `pcmanfm/explorerfd{core,parts,footer,cli}.h` e `explorerfiledialog.h` (ramo `phase8/w31-fd`, commits `chore(w31-L0)`) são **a** fonte da API; onde divergem do §3/§3.1 vale o cabeçalho:
- **Tipos que o §3.1 usava sem declarar** foram declarados em `explorerfdcore.h`: `FileMode`/`AcceptMode` (enums próprios do núcleo, `enum class`, valores numéricos = os do `QFileDialog`, porque o núcleo é só QtCore; `AcceptMode::AcceptOpen/AcceptSave`),
  `Fs` (classe com `lstat`/`stat`/`list` virtuais + `Fs::real()`), `FileFacts` (+ `FileType`, `sameIdentity`), `Listing`, `Policy` (campos nomeados com os valores padrão), `Confirmation`, `Result{Status,paths,toConfirm,reason}`, `Environment` (+ `setEnvironment/environment`).
- `commit(const QStringList& finalPaths, const QList<Confirmation>& confirmed, FileMode, AcceptMode, bool confirmOverwrite, const Fs&) -> Result` (o `...` do §3.1); `orderForReturn(typedOrder, viewSelection)`; `matches`, `validComponent`, `withDefaultSuffix`, `overwritePolicy`, `splitTypedNames`, `parseNameFilters`, `resolveTyped` como no §3.1.
- `Environment` (QtCore): `homeDir`, `storageDir`, `darkTheme()`, `safeText()`, `isRemoteMount()`, `rememberLastFolderPerCaller` (padrão **falso**, decisão 3 do §9). Ícones/tema vivo ficam com as unidades de UI (`ExplorerIcons`, `ExplorerDialogTheme`): não entram no núcleo.
- `ExplorerFileDialog` (§3) **acrescenta** só getters (`fileMode`, `acceptMode`, `options`, `testOption`, `nameFilters`, `defaultSuffix`, `labelText`, `supportedSchemes`, `confirmOverwrite`) e um destrutor/`exec()` explícitos; o estado interno é um `Private` (pimpl): os lotes não mudam o cabeçalho para acrescentar membros. Os estáticos de URL levam `supportedSchemes` como no `QFileDialog`.
- `ExplorerFdParts`/`ExplorerFdFooter` (§3.2/§5.1) têm a interface listada nos cabeçalhos (sinais `activated`, `currentPathEdited`, `directoryChanged`, `selectionChanged`; `acceptRequested(QStringList)`, `rejectRequested`, `directoryChanged`, `filterChanged`, `typedTextChanged`). O rodapé e as partes usam os enums do núcleo, não os do `QFileDialog`.
- **Ponto de entrada do CLI (muda o §4.1/§5.3):** o gancho **não** fica em `application.cpp`: fica em `pcmanfm/pcmanfm.cpp` `main()`, antes de `PCManFM::Application app(argc, argv)` (`ExplorerFdCli::wantsFileDialog(argc, argv)` → `runFileDialogCli(argc, argv)`), que é anterior ao registro D-Bus e ao `parseCommandLineArgs()`. `application.cpp` não precisa de hunk; o FD-5 só edita `explorerfdcli.*` (o `runFileDialogCli(argc, argv)` cria o próprio `QApplication` com o visual do app).
- Testes: `tests/filedialog/CMakeLists.txt` (`fd_add_test`): `fd-core`, `filedialog-api`, `fd-parts`, `fd-footer`, `filedialog-look`, todos `TIMEOUT 600`.

---------------------------------------------------------------------------------------------------------------------------------------------

## 4. Formas de integração

### 4.1 Fase 1 (recomendada): (a) só dentro do ExplorerQt + CLI de teste

- Troca de `QFileDialog` por `ExplorerFileDialog` nos 6 pontos compilados do §1 (itens 1-6) e remoção do `#include` morto; o código morto do item 7 migra junto (só compila-se por sintaxe).
- **`explorerqt --file-dialog open|open-multiple|save|folder [--title T] [--dir D] [--name N] [--filter "Texto (*.txt *.md);;Todos (*)"] [--selected-filter F] [--default-suffix txt] [--no-confirm-overwrite] [--hide-filter-details] [--accept-label L] [--parent-xid N] [--print0|--json]`**:
  imprime um caminho por linha (`--print0`: separado por NUL; `--json`: `{"accepted":true,"files":[...],"filter":"..."}`), **código de saída 0 = aceito, 1 = cancelado, 2 = erro de uso**. Roda **sem encaminhar à instância primária** (hoje `Application` registra o serviço
  D-Bus `org.grekto.ExplorerQt` e a 2ª instância repassa a linha de comando: o modo tem de sair **antes** desse ponto; `application.cpp` ~linhas 255-420 montam o `QCommandLineParser`;
  teste de fronteira em `tests/test_cli.py` (`cli-boundary`)). Argumentos sempre por argv (nunca por shell), tamanho limitado, saída sem interpretação.
  Este CLI é **o contrato único** que as fases (b)/(c) usam: os dois adaptadores só convertem o pedido deles em argv e leem a saída — nenhum precisa carregar a UI dentro de um processo alheio.
- Muda para o usuário: o app passa a mostrar **sempre** o diálogo Win11 próprio, também em sessões com GTK/Portal (hoje seria o nativo). Anunciar no CHANGELOG.
- Esforço: o maior (lotes do §5). Risco: baixo para o sistema (nada fora do app).
- Ponto aberto: manter o caminho `QFileDialog` + skin como **retorno** (`EXPLORER_FILE_DIALOG=qt`) por 1 versão (os testes `dialogskin`/`dialogtheme` atuais continuam válidos) — recomendo manter e só apagar depois.

### 4.2 (b) Plugin `QPlatformTheme` / `QPlatformFileDialogHelper` — fase OPCIONAL

Fontes lidas: Qt Platform Abstraction (https://doc.qt.io/qt-6/qpa.html: «There are no source or binary compatibility guarantees for the QPA classes… API changes will however only be made in minor releases»);
código do Qt (`src/gui/kernel/qguiapplication.cpp`, `qplatformthemefactory.cpp`, ramo `dev`, baixados de raw.githubusercontent.com/qt/qtbase): o tema vem de
`QT_QPA_PLATFORMTHEME` / `-platformtheme`, depois de `xdgdesktopportal` (só se for Flatpak/Snap) e dos nomes que a plataforma sugere; o carregador procura a pasta `platformthemes/` nos
caminhos de plugin (`QFactoryLoader(..., "/platformthemes")`); sem tema → `new QPlatformTheme` nulo. `QFileDialog` só vira nativo se `usePlatformNativeDialog(FileDialog)` do tema for verdadeiro
(doc `QFileDialog`: «By default, a native file dialog is shown unless you use a subclass … that contains the Q_OBJECT macro, … AA_DontUseNativeDialogs … or the platform does not have a native dialog»).

- **Cobre:** apps **Qt** (QFileDialog estático e instância sem `DontUseNativeDialog`) da **mesma versão menor do Qt** em que o plugin foi compilado. Não cobre GTK/Electron/Flatpak.
- **Estrutura:** `libqexplorerqt.so` em `platformthemes/` com um `QPlatformThemePlugin` cuja `create("explorerqt")` devolve um tema que **delega tudo** ao tema anterior (GTK3/gnome/…) exceto
  `usePlatformNativeDialog(FileDialog)=true` e `createPlatformDialogHelper(FileDialog)`. O helper (`QPlatformFileDialogHelper`) **lança `explorerqt --file-dialog ... --json`** e lê a saída (dialog fora de processo: sem ABI do Qt, sem GIO/libfm-qt dentro do app alheio). Referência de padrão: `Fm::FileDialogHelper` + `createFileDialogHelper()` do libfm-qt (que carrega a lib por `dlopen`).
- **Riscos:** (1) ABI QPA por **versão menor**: este PC tem Qt **6.4.2** do sistema (`libqt6gui6t64 6.4.2`), Qt **5.15.13** (`libqt5gui5t64`, com `qtbase5-dev` instalado) e o SDK privado **6.8.3** do repo (`.deps/Qt/6.8.3`, tem `qplatformdialoghelper.h`); **não há `qt6-base-private-dev`** no sistema, então um plugin para os apps Qt6 do sistema (6.4.2) **não pode ser compilado sem instalar pacotes (root)**; para o Qt5 do sistema pode (headers presentes, INCERTO se os privados `qpa/*` estão). Um plugin 6.8.3 só serve apps que usam esse Qt. (2) Um só `QT_QPA_PLATFORMTHEME`: o usuário perde o tema dele (ex.: o `qgtk3` que existe em `platformthemes/` do sistema) se não houver delegação — por isso o desenho com delegação. (3) Modalidade/foco/pai entre processos (`--parent-xid`, transiente por `XSetTransientForHint`; Wayland sem equivalente simples: INCERTO). (4) `QFileDialog::setOption`s e sinais `currentChanged` em tempo real não existem fora de processo (degradam).
- **Instalar sem root:** sim, em teoria — `~/.local/lib/explorerqt/plugins/platformthemes/libqexplorerqt.so` + `QT_PLUGIN_PATH=~/.local/lib/explorerqt/plugins` e `QT_QPA_PLATFORMTHEME=explorerqt` **por app** (script de lançamento) ou global em `~/.config/environment.d/90-explorerqt.conf` (efeito só após novo login; INCERTO — `environment.d` do systemd, de memória, não li a doc aqui).
- **Reverter:** apagar o `.so` e o `.conf` (ou `unset` nas duas variáveis); nenhum dado do usuário muda. **Teste seguro:** `env QT_PLUGIN_PATH=... QT_QPA_PLATFORMTHEME=explorerqt <app Qt> ` num único processo, sem tocar no ambiente da sessão.
- **Esforço (INCERTO):** 4-7 dias de um agente (plugin + delegação + build por versão + testes com um app Qt de teste `QFileDialog::getOpenFileName`); a parte difícil é a matriz de versões do Qt, não o código.

### 4.3 (c) Backend de portal `org.freedesktop.impl.portal.FileChooser` — fase OPCIONAL

Fontes **lidas** (flatpak.github.io/xdg-desktop-portal, baixadas e lidas por inteiro as páginas citadas):
- `docs/doc-org.freedesktop.impl.portal.FileChooser.html`: métodos `OpenFile(handle o, app_id s, parent_window s, title s, options a{sv}) → (response u, results a{sv})`, `SaveFile(...)`, `SaveFiles(...)`. Opções de `OpenFile`: `accept_label`, `modal`, `multiple`, `directory`, `filters a(sa(us))`, `current_filter`, `choices a(ssa(ss)s)`, `current_folder ay`; `SaveFile`: + `current_name`, `current_file`; `SaveFiles`: `files aay`, `current_folder`. Resultado: `uris as` (**todas `file://`**; «URIs that cannot be normalized should be discarded»), `choices`, `current_filter`, `writable`.
- `docs/doc-org.freedesktop.portal.FileChooser.html` (interface do app, versão 4 da interface): filtros = nome + lista de `(0, glob)` ou `(1, mime)`, **«Patterns are case-sensitive»** (`*.[iI][cC][oO]`), «filters are purely there to aid the user… applications must be prepared to handle» arquivo fora do filtro; `choices` com combos e caixas de seleção («empty array = boolean choice»); `current_folder` é `ay` terminado em NUL.
- `docs/writing-a-new-backend.html`: o backend é um executável **ativável por D-Bus**, com um arquivo `foo.portal` (`[portal] DBusName=… Interfaces=…;org.freedesktop.impl.portal.FileChooser;… UseIn=…`) em `{DATADIR}/xdg-desktop-portal/portals` e um arquivo de configuração que o escolha.
- `docs/portals.conf.html`: `portals.conf` (ini) com `[preferred] default=… ` e `org.freedesktop.impl.portal.<Interface>=<lista separada por ;>`, procurada em ordem: `$XDG_CONFIG_HOME/xdg-desktop-portal/{DESKTOP-}portals.conf` (maior precedência), `$XDG_CONFIG_DIRS`, `/etc`, `$XDG_DATA_HOME`, `$XDG_DATA_DIRS`, `/usr/share`; a lista é percorrida em ordem («the first implementation found»); valores especiais `none` e `*`.
- **Código** (`desktop-portal/xdp-portal-config.c`, ramo `main`, VERIFICADO linhas 340-362): os `.portal` são lidos de `$XDG_DESKTOP_PORTAL_DIR` (só para testes; ignora o resto), senão de **`$XDG_DATA_HOME/xdg-desktop-portal/portals`**, depois `$XDG_DATA_DIRS/.../portals`, depois `${datadir}/.../portals`. **INCERTO** que o 1.20.0 do Ubuntu instalado aqui (`xdg-desktop-portal 1.20.0+ds-2ubuntu1`) tenha o mesmo comportamento do `main`: confirmar num ambiente privado antes de prometer.
- Não li a página «Window Identifiers» (como interpretar `parent_window`: `x11:<XID>` / `wayland:<handle>`, de memória): **INCERTO**.

**Estado deste PC (somente leitura):** `XDG_CURRENT_DESKTOP=X-Cinnamon`; `/usr/share/xdg-desktop-portal/x-cinnamon-portals.conf` = `[preferred] default=xapp;gtk; org.freedesktop.impl.portal.Secret=gnome-keyring;`; backends: `gtk.portal`
(declara `FileChooser`, `AppChooser`, `Print`, … `UseIn=gnome`) e `xapp.portal` (sem FileChooser); serviços ativos `xdg-desktop-portal 1.20`, `-gtk`, `-xapp` (`busctl --user list`); **não existe** `~/.config/xdg-desktop-portal` nem `~/.local/share/dbus-1/services`.
Ou seja, hoje o FileChooser de qualquer app via portal é o do **GTK**.

- **Cobre:** apps GTK com portal (`GTK_USE_PORTAL=1`/sandbox: INCERTO, de memória), Flatpak/Snap (sempre portal), Firefox (preferência `widget.use-xdg-desktop-portal.file-picker`: INCERTO, de memória), Electron/Chromium recentes (INCERTO por versão) e Qt com o tema `xdgdesktopportal` (o Qt o adiciona sozinho em Flatpak/Snap — VERIFICADO no `qguiapplication.cpp`; no 6.4.2 do sistema o plugin **não** consta em `platformthemes/`, só `libqgtk3.so`).
- **Estrutura:** um executável (`explorerqt --portal-backend`, serviço D-Bus de longa vida) que exporta `org.freedesktop.impl.portal.FileChooser` e `org.freedesktop.impl.portal.Request` (para `Close`), converte `filters/choices/current_*` em argv do CLI da fase 1 e devolve `uris` **só `file://`** (nomes hostis: percent-encoding correto; `choices` e `writable`). Um diálogo por vez por `handle`; `modal`/`parent_window` → `--parent-xid`.
- **Riscos:** (1) é um **serviço residente** — se travar ou der erro, **todos** os apps que dependem do portal ficam sem diálogo de arquivo (mitigação: lista `explorerqt;gtk` no `portals.conf` — **INCERTO** que o xdg-desktop-portal caia para o `gtk` quando o 1º está presente mas falha/trava; testar com o serviço morto e com o serviço pendurado); (2) a partir do portal, o **app não sandboxed e o sandboxed** passam pelo mesmo diálogo, que enxerga o disco inteiro do usuário: nada de histórico/recentes/miniaturas pesadas; (3) `SaveFiles` (pasta + nomes) e `choices` exigem UI extra (fase 3); (4) o diálogo é da sessão do usuário: nada de root.
- **Instalar sem root (planejado, NÃO feito):** três arquivos, todos do usuário —
  1. `~/.local/share/xdg-desktop-portal/portals/explorerqt.portal` (`DBusName=org.freedesktop.impl.portal.desktop.explorerqt`, `Interfaces=org.freedesktop.impl.portal.FileChooser;`) — o `main` lê esse diretório (acima);
  2. `~/.local/share/dbus-1/services/org.freedesktop.impl.portal.desktop.explorerqt.service` (`[D-BUS Service] Name=…` `Exec=<caminho absoluto>/explorerqt --portal-backend`; o barramento de sessão procura serviços também em `$XDG_DATA_HOME/dbus-1/services` — **de memória da spec, não li aqui**; o `.service` do gtk neste PC tem `SystemdService=` e `Exec=/usr/libexec/xdg-desktop-portal-gtk`, o nosso pode omitir `SystemdService`);
  3. `~/.config/xdg-desktop-portal/portals.conf` com `[preferred]` **repetindo as chaves do `x-cinnamon-portals.conf` do sistema** (`default=xapp;gtk;` e `Secret=gnome-keyring;`) **mais** `org.freedesktop.impl.portal.FileChooser=explorerqt;gtk;` (um arquivo no usuário vence o do sistema pela ordem acima; se o arquivo do usuário **substitui** ou **mescla** com o do sistema não está dito na página: **INCERTO**, por isso copiar as chaves).
  O xdg-desktop-portal lê a configuração ao iniciar: `systemctl --user restart xdg-desktop-portal` (reinício do serviço **do usuário**, sem root) depois de instalar e depois de reverter. **Antes de qualquer instalação real**, validar em sessão **privada**: `dbus-run-session` com `XDG_DATA_HOME/XDG_CONFIG_HOME/XDG_DESKTOP_PORTAL_DIR` em scratch (as `.portal` do sistema não são vistas) e `gdbus call … org.freedesktop.portal.FileChooser.OpenFile`.
- **Reverter com segurança:** apagar os 3 arquivos (guardar antes cópia de `~/.config/xdg-desktop-portal/` se já existir — hoje não existe), `systemctl --user restart xdg-desktop-portal`; conferir com `busctl --user introspect org.freedesktop.portal.Desktop /org/freedesktop/portal/desktop` e abrindo um diálogo de um app GTK. Um **interruptor sem apagar**: `org.freedesktop.impl.portal.FileChooser=gtk;` no mesmo `portals.conf`.
- **Esforço (INCERTO):** 3-6 dias de um agente (serviço `QDBus` + conversões + testes com `dbus-run-session` e cliente `gdbus`, sem tocar na sessão real) **depois** que o CLI/diálogo da fase 1 estiver pronto. É a forma com **mais alcance** (cobre apps que não são Qt) e a de **maior responsabilidade** (serviço residente).

### 4.4 Recomendação

**Fase 1 = (a) + CLI** (lotes do §5). **Fases (b) e (c) ficam como decisão do usuário** depois de a fase 1 estar medida e fiel; ambas reaproveitam o CLI e não exigem mudar o diálogo.
Se só uma: (c) alcança mais apps neste PC (Cinnamon usa o portal GTK hoje), (b) só alcança os Qt da versão exata e este PC não tem os cabeçalhos do Qt6 do sistema.

---------------------------------------------------------------------------------------------------------------------------------------------

## 5. Arquitetura e lotes paralelos

### 5.0 Pré-requisito (coordenador, ~30 min): **L0 andaime** — evita os conflitos mais prováveis
Um commit só, antes de abrir os lotes: stubs vazios (cabeçalho com SPDX + corpo mínimo que compila) de `explorerfdcore.{h,cpp}`, `explorerfiledialog.{h,cpp}`, `explorerfdparts.{h,cpp}`, `explorerfdfooter.{h,cpp}`, `explorerfdcli.{h,cpp}`
**já listados em `pcmanfm/CMakeLists.txt`** (a lista de fontes do `pcmanfm-core` é a primeira causa de conflito), `tests/filedialog/CMakeLists.txt` + `add_subdirectory(filedialog)` em `tests/CMakeLists.txt`, os cabeçalhos com a **API do §3 congelada** (assinaturas, não corpos) e `ExplorerFd::Environment`. Cada lote preenche os **seus** `.cpp`.

### 5.1 Lotes (cada um: arquivos próprios · interface · pronto quando · testes RED→GREEN)

**FD-1 Núcleo lógico** — `explorerfdcore.{h,cpp}`, `tests/filedialog/tst_fdcore.cpp` (QtTest sem GUI, `-fexceptions` não necessário).
Interface: §3.1 (nada de `QWidget`, nada de `Application`). Pronto: parser de filtros (inclui `;;`, `HideNameFilterDetails`, espaço antes de `)`, padrões com `;`), `splitTypedNames` (aspas, aspa dentro, nomes com espaço, vazio), `resolveTyped` (tabela de ~40 casos: abs/relativo/`~`/`..`/pasta/curinga/inexistente/nome ≥256 bytes/NUL/controle/bidi/link/FIFO/dispositivo), `withDefaultSuffix`, `overwritePolicy`, `commit` com reverificação de identidade.
RED: o teste existe antes do corpo (stubs devolvem `Empty`/falso) e falha pelo motivo certo; GREEN: tabela inteira; mais **mutação** (desligar a reconferência de identidade → o teste de troca por link falha; técnica do item 34(b)/44(b) da skill). Estimativa: **4-6 h** de um agente (lógica pura, rápido de testar).

**FD-2a Casca do diálogo** — `explorerfiledialog.{h,cpp}`, `tests/filedialog/tst_filedialog.cpp` (parte API/estados).
Interface: usa FD-1, aceita `FD-2b` e `FD-2c` como widgets filhos por interface pequena (`ExplorerFdParts::`, `ExplorerFdFooter::` com sinais `acceptRequested(QStringList)`, `directoryChanged`, `filterChanged`). Pronto: a API do §3 (estáticos + sinais + `setScriptForTesting`), modos e botão padrão/desabilitado, foco inicial (Nome em Salvar; lista/Nome em Abrir — **conforme a VM**), Esc/X/Alt+F4, modal e transiente, o `parentWidget()` correto no item 6 do §1, propriedade `explorerFileDialog`. RED: slots que chamam a API antes de existir. Estimativa: **8-12 h**.

**FD-2b Barra de endereço + painel + vista + barra de comandos** — `explorerfdparts.{h,cpp}`, `tests/filedialog/tst_fdparts.cpp`.
Interface: `ExplorerFdParts` expõe `setDirectory/directory`, `selection`, `setNameFilter(NameFilter)`, `setShowOnlyDirs`, `activated(path,isDir)` (duplo clique/Enter), `currentPathEdited`. Pronto: `Fm::PathBar` (+ breadcrumb) e `PathEdit`; árvore `setupExplorerNav`; `ExplorerFdView`; Organizar/Nova pasta/modo de exibição; busca por substring; 50 000 itens sem travar (§6); sem DnD; sem menu de contexto do app. **1ª tarefa**: provar que `BreadcrumbBehavior` funciona fora da `MainWindow` (INCERTO); se exigir hunk em `explorerbreadcrumb.*`, esse hunk é deste lote (arquivo próprio do lote para esse caso). Testes: pixels de linha/cabeçalho (28 px), colunas, tema vivo, 50 000 arquivos < N ms de CPU da thread (medir `CLOCK_THREAD_CPUTIME_ID`, item 44(c)), pasta que trava (hook de `g_file_query_info`, item 37(a)). Estimativa: **12-18 h** (o maior; pode dividir em 2b-1 barra/painel e 2b-2 vista/comandos).

**FD-2c Rodapé, autocompletar, avisos** — `explorerfdfooter.{h,cpp}`, `tests/filedialog/tst_fdfooter.cpp`.
Interface: recebe `Resolved` do FD-1; mostra `ExplorerMessageBox` (sobrescrever, não existe, nome inválido, sem permissão); `QCompleter` sobre modelo alimentado por `CrumbIO::scan` (assíncrono, limitado). Pronto: combo Nome (texto pré-selecionado conforme VM; vários nomes entre aspas ao selecionar vários), combo Tipo (filtros), botões 86×24, mnemônicos, popup do autocompletar com Tab/Esc coerentes, «Confirmar Salvar como» com **Não** como padrão e Esc que **não** fecha (M-E §2). Estimativa: **8-12 h**.

**FD-3 Integração** — `pcmanfm/desktopentrydialog.cpp`, `explorermenueditor.cpp`, `explorerchooser.cpp`, `desktoppreferencesdialog.cpp` (só sintaxe), `launcher.cpp` (include), `explorerdialogskin.cpp` (hunks: propriedade em vez de `qobject_cast<QFileDialog*>` nos 4 pontos; 706×473; folha escura), `tests/dialogtheme/tst_dialogtheme.cpp` (+linha), `tests/dialogskin/tst_dialogskin.cpp` (+casos), `application.cpp` (nada: o gancho do CLI está em `pcmanfm.cpp`, §3.3), `tests/dialogs` se preciso.
Interface: só a API do §3. Pronto: 6 chamadas trocadas; `EXPLORER_FILE_DIALOG=qt` mantém o retorno; testes existentes verdes; teste do item 6 (seletor «Abrir com» não fecha). RED: teste que exige `ExplorerFileDialog` em cada chamador (via `setScriptForTesting`) e que o seletor sobrevive. Estimativa: **3-4 h** (depende de FD-2a ter a API).

**FD-4 Testes de fidelidade/robustez** — `tests/filedialog/tst_fdlook.cpp` (pixel, foco/Tab, textfit), linhas novas em `tests/textfit`, `tests/dialogtheme`.
Pronto: DPR 1/1,5/2 × fonte 100/120/150 % (entradas CTest `filedialog-dpr-*` e `filedialog-textfit-dpr*-font*` como `dialogskin`), claro e escuro, foco visível (varredura do w19), ordem de Tab = a medida, texto hostil (`<b>x&amp;`, U+202E, `\n`), nomes de 255 bytes, elisão **declarada**. TIMEOUT 600 nas entradas (item 37(h)). Começa quando FD-2a/b/c têm primeira versão; roda pelos dois sabores do build (`fluent`/`clean`). Estimativa: **6-9 h** (+ ajustes depois da medição da VM).

**FD-5 CLI** — `explorerfdcli.{h,cpp}` (o hunk de `pcmanfm.cpp` antes do `Application` já existe, §3.3), `tests/test_cli.py` (+casos), `explorerqt.1.in` (man). Pronto: contrato do §4.1, códigos de saída, `--json`/`--print0`, nada de efeitos colaterais (não abre janela principal, não grava histórico, não consulta a instância primária). Testes: Python via `dbus-run-session`, diálogo dirigido por `setScriptForTesting` + variável de ambiente só em build de teste; abuso de argv (aspas, `--`, nomes com `\n`). Estimativa: **3-5 h**.

**FD-6 i18n** — `pcmanfm/translations/*.ts` (57 arquivos), `tools/i18n/en_catalog.py`. **Só depois do congelamento de strings** (fim de FD-2/FD-3). Todas as strings em `QCoreApplication::translate("ExplorerFileDialog", "...")` com literal (lupdate não vê variável de contexto, item 34(e)); um arquivo `explorerfdstrings.h` não ajuda (lupdate); fazer `lupdate` → `ts_merge_new.py` → `fill_en.py` com os dois caminhos `.ts` e varredura em tempo de execução em `en_US` (item 18). Os demais idiomas ficam com a fonte (pt-BR) até tradução real: dizer isso ao usuário. Estimativa: **2-3 h** + 1 h de revisão do en/en_GB.

**FD-7 Documentação** — `docs/fidelity/file-dialog.md` (medidas × implementado, no padrão MEDIDO/INFERIDO), `docs/fidelity/dialog-skin.md` (§2/§4 atualizados), `CHANGELOG.md`, `docs/ORIGIN.md` não. Estimativa: **2 h** (no fim; recebe a medição da VM).

### 5.2 Ordem e caminho crítico
`L0` → { `FD-1` ‖ `FD-2a` ‖ `FD-2b` ‖ `FD-2c` ‖ `FD-5` (parte CLI sem UI usa o stub)} → `FD-3` → `FD-4` ‖ `FD-6` → `FD-7` → porta final (gate de 2 sabores, ~15 min por sabor com `nice`, itens 32 da skill).
Com 4-5 agentes em paralelo e a máquina compartilhada: **~2-3 dias corridos** até a fase 1 completa e verde (INCERTO: depende da carga — a skill registra builds de 10+ min e testes de UI que estouram o tempo sob carga 10). Soma do esforço dos lotes: **~50-75 h-agente**.
Sem a medição da VM, FD-1/FD-2a/FD-5 já podem andar com `Policy` padrão; **FD-2b/FD-2c/FD-4 só fecham a fidelidade depois da medição**.

### 5.3 Pontos de conflito de arquivo (resolver antes)
| arquivo | quem toca | como evitar |
|---|---|---|
| `pcmanfm/CMakeLists.txt`, `tests/CMakeLists.txt` | todos os lotes que criam arquivo | **L0** lista tudo de uma vez |
| `pcmanfm/pcmanfm.cpp` (`application.cpp` não) | FD-5 (CLI) | o hunk já existe desde o L0 (§3.3); só FD-5 mexe no corpo em `explorerfdcli.*` |
| `pcmanfm/explorerdialogskin.cpp` | FD-3 (propriedade/tamanho) | só FD-3; FD-2a só define a propriedade |
| `pcmanfm/explorerbreadcrumb.*`, `explorerstyle_nav.*` | FD-2b, se precisar de hunk | só FD-2b; mudança mínima e com teste do app principal (`bars`, `nav-ui`) |
| `pcmanfm/translations/*.ts`, `tools/i18n/en_catalog.py` | FD-6 (e qualquer lote que acrescente `tr`) | os outros lotes **não** regeneram `.ts`; FD-6 roda no fim (`--ours` + lupdate, item 35) |
| `tests/dialogtheme`, `tests/dialogskin`, `tests/textfit/*` | FD-3 e FD-4 | FD-3 = só o necessário para não quebrar; FD-4 acrescenta depois |
| `tests/test_cli.py` | FD-5 | só FD-5 |
| `docs/fidelity/dialog-skin.md` | FD-3 (nota) e FD-7 | FD-7 consolida |

---------------------------------------------------------------------------------------------------------------------------------------------

## 6. Segurança e privacidade

1. **Nomes hostis**: toda cadeia derivada de nome de arquivo fora da célula da lista passa por `explorerSafeText` e vai a `Qt::PlainText` (título/linha do aviso de sobrescrever, rótulo «Nome», tooltips, popup do autocompletar, resultado do CLI em `--json` com escape correto). O **valor devolvido** ao chamador é o nome **real** (nunca o sanitizado): só a exibição é limpa. Teste: `<b>x&amp;`, U+202E, U+2066, `\n`, nome com `"` (quebra a lista entre aspas), ≥255 bytes, bytes não-UTF-8 (`CrumbIO::Entry::raw`).
2. **TOCTOU no sobrescrever**: o aviso «já existe» baseado em `exists()` seguido de aceitar (como em `Fm::FileDialog::accept`, `filedialog.cpp:624-684`) tem janela de corrida. Projeto: decidir por `statx(AT_SYMLINK_NOFOLLOW)`, guardar identidade `(dev, ino, mtime ns, tipo)`, e `ExplorerFd::commit()` **reverifica logo antes de devolver**; se mudou desde a pergunta, pergunta de novo; pasta/dispositivo/FIFO/socket = recusa («Refuse»). O diálogo **não abre nem cria** o arquivo (quem grava é o chamador; a corrida entre o diálogo e a gravação não é do diálogo — documentar, e o `getSaveFileName` do app deve criar com `O_EXCL`/rename atômico onde confirmou «não existe»).
3. **Symlinks**: ver §3 (`DontResolveSymlinks`); não seguir o último componente na decisão de sobrescrever; link para pasta aparece como pasta (como o `View` do app, `isDir()` do libfm segue o link: usar `lstat` quando a decisão importa — item 31 da skill).
4. **Histórico «recentes»**: **não** gravar em `recently-used.xbel`, nem `Fm::Bookmarks`, nem `QSettings` do Qt (o `QFileDialog` grava `history`/`lastVisited`); só o que o §2.2 item 9 declara (tamanho/modo/larguras e, opcional e desligável, última pasta **por chamador**). Nada de lista de nomes digitados. Teste: `HOME` privado, abrir/aceitar, comparar a árvore de arquivos.
5. **Rede/gvfs/FUSE travados na GUI**: nada de `QFile::exists`/`stat`/`opendir` na thread da GUI em caminho remoto (o problema do `gvfsd-trash`: skill itens 37 w19, 30-GUI file probes). Usar `CrumbIO::isRemoteMountCached`, `scan` com prazo e `timedOut`, `statx` em `pthread` com espera limitada (item 20/37(a); `-fno-exceptions`: sem `std::thread`). Resolução de caminho digitado remoto devolve `Typed::Remote` («verificando…», assíncrono). Teste com FIFO e com o stub de `g_file_query_info` (3,5 s de vigia).
6. **Modal e foco**: escudo de entrada de 400 ms ao abrir (como as caixas do app, item 16), Enter só aciona o botão com foco, nada de roubo de foco por autocompletar; transiente do dono; Esc nunca aceita; diálogo não cria atalho global; Alt+F4 espontâneo = rejeitar. **No (c)**: um app malicioso/lento não pode empilhar diálogos — um por `handle`, com limite e `Request.Close`.
7. **50 000 itens**: sem miniaturas, sem `QFileIconProvider`/MIME por arquivo (usar o que o `FolderModel` do libfm já cacheia; o patch `0006-foldermodel-hash-index` já cobre o índice), `uniformRowHeights` (cuidado do item 45(b): a altura da 1ª linha), proxy de filtro **O(n)** sem reordenar a cada tecla (debounce), autocompletar limitado (`kDefaultScanLimit`, `truncated`). Meta de teste: abrir pasta de 50 000 e digitar no filtro sem bloquear a thread da GUI > 100 ms (medir tempo de CPU da thread; INCERTO o limite até medir).
8. **Caminho digitado**: sem expansão de `$VAR`/`%VAR%`/`~user` fora de `Policy` explícita (fase 1: só `~/`); sem executar nada; URL `file://` com `localhost`/UNC tratada como o item 38(d); `//host/x` não vira acesso de rede silencioso.
9. **CLI / portal**: argumentos por argv, saída validada pelo adaptador, `uris` do portal só `file://` (a doc exige), tamanho máximo de lista/nome, nenhum shell, nenhum arquivo temporário previsível.
10. **Código morto de `Fm::FileDialog`** do libfm: não usar; quando migrar o item 7 do §1, remover a dependência.

---------------------------------------------------------------------------------------------------------------------------------------------

## 7. Perguntas objetivas para o agente de medição (além da lista já pedida a ele)

A lista já pedida (não repetir): layout Abrir/Salvar/Pasta; foco/Tab/autocompletar/caminho digitado/curinga/erro de nome inexistente/confirmar sobrescrever/extensão padrão/múltipla seleção/duplo clique/atalhos/menus Organizar e visão/Nova pasta/redimensionar e memória/tema escuro/DPI.
**Acrescentar** (cada uma com captura + UIA se possível):
1. **Selecionar pasta**: é o seletor moderno (`IFileOpenDialog` com `PICKFOLDERS`: título «Selecionar Pasta», campo «Pasta:», botão «Selecionar pasta») ou a árvore antiga «Procurar Pasta» 320×320 (M-E §5)? Qual cada aplicativo comum usa? Medir os dois se os dois existirem.
2. **Painel de navegação do diálogo**: itens e ordem (Início? Galeria? Acesso rápido, OneDrive, Este Computador, Rede, Bibliotecas?), largura em px, ícones (16 px), se mostra pastas fixadas do Acesso rápido, se é redimensionável por divisor.
3. **Barra de endereço do diálogo**: botões Voltar/Avançar/Histórico/Subir existem? Campo «Pesquisar em <pasta>» (largura, texto, ícone, atalho Ctrl+E/F3); o que acontece ao digitar nele (filtra a pasta atual ou busca recursiva? aparece barra verde de progresso?); clique em área vazia/Alt+D/F4 → edição; Esc na edição.
4. **Campo «Nome do arquivo»**: o dropdown lista o quê (nomes recentes digitados? arquivos da pasta?); autocompletar mostra arquivos ou só pastas, quando abre (a cada tecla? Tab?), selecionar do popup preenche e aceita ou só preenche; histórico persiste entre aberturas/aplicativos?
5. **Digitar caminho**: pasta existente + Enter (navega e mantém o campo?), arquivo em outra pasta (`C:\x\y.txt`), caminho relativo, `..`, `%USERPROFILE%`/`~`, UNC `\\srv\x`, URL `https://`, `shell:Downloads`, nome com `<>:"/\|?*` (texto e **título** da mensagem), nome só com espaços/pontos, nome reservado (`CON`), nome > 255, caminho > 260; texto exato de cada aviso (para pt-BR) e o botão/foco padrão.
6. **Salvar**: sobrescrever (a) arquivo somente-leitura, (b) arquivo em uso por outro processo, (c) pasta sem permissão, (d) nome só difere em maiúsculas, (e) nome igual a uma **pasta** existente; o que muda com «Todos os arquivos» (extensão não é acrescentada?); trocar o filtro «Salvar como tipo» **troca a extensão** já digitada?
7. **Abrir**: arquivo inexistente digitado (texto/título exatos); pasta digitada em modo `ExistingFile`; vários nomes `"a" "b"`; selecionar vários e o texto que o campo mostra (aspas? só o último? «N arquivos»?); botão «Abrir» com campo vazio (desabilitado? abre a seleção?); menu do botão Abrir (seta ▾: «Abrir como somente leitura»?).
8. **Filtro / curinga**: digitar `*.txt` + Enter muda o combo «Tipo» (para quê?) ou só filtra; o filtro digitado persiste ao navegar; combo «Tipo» lista rótulos exatos (`Documentos de texto (*.txt)`) e o que mostra sem detalhes.
9. **Barra de comandos**: itens exatos de **Organizar ▾** neste diálogo (Recortar, Copiar, Colar, Desfazer, Refazer, Selecionar tudo, Layout ▸ (Painel de detalhes/visualização/navegação), Opções de pasta e pesquisa, Excluir, Renomear, Remover propriedades, Fechar); **Exibir/«Modos de exibição»** (ícones/lista/detalhes… quais), painel de visualização/detalhes (o que mostram), `?` de ajuda (abre o quê); estado desabilitado de cada item em Salvar × Abrir × Pasta.
10. **Lista**: menu de contexto (itens e ordem; Excluir existe? vai para a Lixeira? Renomear inline? «Novo ▸»?), arrastar um arquivo **para fora** do diálogo (permitido?), cabeçalho: clique ordena, menu de colunas, colunas padrão e larguras, agrupamento; mensagem de pasta vazia («Esta pasta está vazia.»), de pasta sem permissão, de pesquisa sem resultado; seleção e foco da primeira linha ao abrir; digitar letra na lista pula para o item ou vai para o campo Nome?
11. **Teclado**: ordem de Tab completa (Nome → Tipo → Abrir → Cancelar → lista → painel → endereço?), Alt+mnemônicos (`N` Nome, `T` Tipo, `S` Salvar / `A` Abrir), F4 / Alt+D / Ctrl+L / F6 / Ctrl+F / F5 / F2 / Delete / Backspace / Alt+← / Alt+↑ / Ctrl+Shift+N dentro do diálogo; Enter na lista sobre pasta; Enter com campo Nome com texto e item de lista selecionado (qual vence); Esc quando o popup de autocompletar está aberto.
12. **Estado inicial**: pasta inicial quando o app não passa nenhuma (última pasta usada **por aplicativo**? global?), onde fica o foco, o que vem pré-selecionado no Nome, quando o app passa um nome sugerido; o que a janela mostra enquanto uma pasta grande/rede **carrega** (animação? tempo?).
13. **Janela**: tamanho mínimo, comportamento de redimensionar (quais colunas crescem), posição lembrada, **memória de tamanho/modo/colunas entre aberturas**, janela dona escurecida/inativa, entrada na barra de tarefas, botões da faixa (só X, medido: confirmar nos três modos), Alt+Espaço.
14. **Desempenho (opcional, mas útil)**: abrir uma pasta com 50 000 arquivos (tempo até a 1ª linha, se a lista aparece antes de terminar, o que acontece ao digitar no campo Nome/Pesquisa).
15. **Escuro e DPI** além do M-E: hover/pressed/desabilitado dos botões e dos itens da lista **neste** diálogo, cor de foco/seleção da lista com e sem foco, 125 % / 150 % / 200 % (tamanho do quadro e fonte).
16. **Rede**: caminho de rede inexistente/lento digitado no campo Nome ou endereço: o que a janela faz (congela? mostra aviso? quanto tempo?) e o texto do erro.

---------------------------------------------------------------------------------------------------------------------------------------------

## 8. Estimativa honesta (não prometer o que não medi)

| lote | horas-agente | observação |
|---|---|---|
| L0 andaime | 0,5 | coordenador |
| FD-1 núcleo | 4-6 | previsível |
| FD-2a casca | 8-12 | depende da medição para foco/estados |
| FD-2b partes (endereço/painel/vista/comandos) | 12-18 | **INCERTO**: reuso do `BreadcrumbBehavior` fora da `MainWindow` |
| FD-2c rodapé/autocompletar/avisos | 8-12 | |
| FD-3 integração | 3-4 | |
| FD-4 testes de fidelidade | 6-9 | + retrabalho pós-medição |
| FD-5 CLI | 3-5 | |
| FD-6 i18n | 2-3 | só com strings congeladas |
| FD-7 docs | 2 | |
| **Total fase 1** | **~50-75 h-agente** | **~2-3 dias corridos** com 4-5 agentes (INCERTO: carga da máquina, builds de 10+ min, gate de 2 sabores) |
| (b) plugin QPlatformTheme | 4-7 dias | INCERTO; matriz de versões do Qt; sem cabeçalhos do Qt6 do sistema |
| (c) backend de portal | 3-6 dias | INCERTO; serviço residente; testes em sessão privada |

Não medi: tempo de build do diálogo, custo de memória, comportamento real em Wayland, nem o comportamento do xdg-desktop-portal 1.20 instalado (só li a doc/código do ramo `main`).

---------------------------------------------------------------------------------------------------------------------------------------------

## 9. Decisões para o usuário (antes de abrir os lotes)

1. Confirmar **fase 1 = (a) + CLI**; (b)/(c) depois, separados.
2. O app deve **sempre** mostrar o diálogo Win11 próprio (inclusive sob GTK/Portal)? (recomendo sim; `EXPLORER_FILE_DIALOG=qt` de retorno por uma versão.)
3. Memória de **última pasta por chamador**: ligada ou desligada por padrão? (recomendo desligada até a VM mostrar o que o Windows faz; sem lista de recentes de qualquer modo.)
4. Remotos (`sftp://`, `smb://`) já na fase 1 ou na fase 2? (recomendo 2.)
5. Seletor de pasta: moderno (como `IFileOpenDialog`) ou árvore antiga? (depende da pergunta 1 do §7.)
6. i18n: aceitar pt-BR + en/en_GB reais e os demais idiomas caindo para a fonte até haver tradução?

## Fontes lidas nesta tarefa
- Código do repositório (worktree `p8-w31-fd`, base 769a5fca) e `.deps/src/libfm-qt/src/{filedialog,filedialoghelper,pathedit}.*`.
- `https://flatpak.github.io/xdg-desktop-portal/docs/` : `doc-org.freedesktop.portal.FileChooser.html`, `doc-org.freedesktop.impl.portal.FileChooser.html`, `portals.conf.html`, `writing-a-new-backend.html`.
- `https://raw.githubusercontent.com/flatpak/xdg-desktop-portal/main/desktop-portal/xdp-portal-config.c` (descoberta de `.portal`, ramo `main`).
- `https://doc.qt.io/qt-6/qfiledialog.html`, `https://doc.qt.io/qt-6/qpa.html`, e `src/gui/kernel/{qguiapplication,qplatformthemefactory}.cpp` do ramo `dev` do qtbase (via raw.githubusercontent.com).
- Sistema (somente leitura): `/usr/share/xdg-desktop-portal/{x-cinnamon-portals.conf,portals/*.portal}`, `/usr/share/dbus-1/services/org.freedesktop.impl.portal.desktop.gtk.service`, `dpkg -l`, `busctl --user list`.
