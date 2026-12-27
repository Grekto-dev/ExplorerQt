<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# Windows/Microsoft branding in the interface text (batch w41)

ExplorerQt runs on Linux. A text such as «O Windows não pode acessar…» (Windows cannot access…) tells the user that their system is something else, and «Pesquisar com Cortana e OneDrive» (Search with Cortana and OneDrive) offers products that the program does not have. This batch replaces such texts, **case by case**, with a natural equivalent that cites neither the system nor Microsoft products, keeping the meaning and approximate length (the `textfit-*` tests measure). Where the mention is a fact or an attribution that the law or the license requires, the name stays, in an explicit allow list commented in the `brand-text` test.

## Criterion

1. **Replace** when the text calls the user's system «Windows», cites a Microsoft application/service as if it were part of the program, or explains the program by the brand. The substitute says what the thing is («o sistema» (the system), «o gerenciador de arquivos» (the file manager), «nuvem» (cloud), «assistente virtual» (virtual assistant)).
2. **Keep** when the mention is (i) the notice of the «Windows» icon theme that the icons are Microsoft's property and come from a third-party repository; (ii) license attribution and trademark notice (About); (iii) the name of a format or filesystem that actually exists (NTFS, vfat); (iv) the name of the «Windows» theme itself (owner's decision, see below); (v) text that no user sees.
3. **Do not touch** configuration keys, `IconTheme=windows`, ids/objectName, class names, comments, file names, tests and fidelity docs (internal and persisted identifiers).

## 1. Replaced texts (25 messages)

Context = translation context (`.ts`). «Antes»/«Depois» (Before/After) = pt-BR msgid (the source language of the code). The EN column is the new English text (`en`, `en_GB`).

| # | File:line | Context | Before (msgid) | After (msgid) | EN | Reason |
|---|---|---|---|---|---|---|
| 1 | `exploreraboutdialog.cpp:195` | `ExplorerAboutDialog` | Gerenciador de arquivos nativo para Linux com a interface do Explorador de Arquivos do Windows 11, construído em Qt Widgets. | Gerenciador de arquivos nativo para Linux, com interface moderna, construído em Qt Widgets. | A native file manager for Linux with a modern interface, built with Qt Widgets. | product description in About: it cites Windows 11 and the 'Explorador de Arquivos' as if they were the program's identity. The same page already carries the trademark notice (kept) saying which look the program imitates; the description becomes neutral. |
| 2 | `explorerfolderoptions.cpp:222` | `ExplorerFolderOptions` | Abrir Explorador de Arquivos para: | Abrir o gerenciador de arquivos em: | Open the file manager at: | 'Explorador de Arquivos' is the name of the Windows program; here it is the application itself. |
| 3 | `explorerfolderoptions.cpp:224` | `ExplorerFolderOptions` | Abrir Explorador de Arquivos para | Abrir o gerenciador de arquivos em | Open the file manager at | accessible name of the same box (without the colon). |
| 4 | `explorerfolderoptions.cpp:226` | `ExplorerFolderOptions` | As páginas Início e Meu Computador do Windows não são opções de inicialização deste aplicativo. | As páginas Início e Este Computador não são opções de inicialização deste aplicativo. | The Home and This PC pages are not startup options in this application. | 'Meu Computador do Windows' -> the name the application itself gives the page (Este Computador). |
| 5 | `explorerfolderoptions.cpp:249` | `ExplorerFolderOptions` | OneDrive e recomendações da conta Microsoft não estão disponíveis. | Recomendações de nuvem e de conta online não estão disponíveis. | Cloud and online account recommendations are not available. | OneDrive and 'conta Microsoft' -> 'nuvem' and 'conta online' (the meaning: there are no online-service recommendations). |
| 6 | `explorerfolderoptions.cpp:382` | `ExplorerFolderOptions` | Usar menus de contexto clássicos↵(estilo Windows 10) | Usar menus de contexto clássicos↵(sem a barra de ações) | Use classic context menus↵(without the action bar) | 'estilo Windows 10' described the list-style menu; the visible difference is the absence of the action bar at the top of the new menu. |
| 7 | `explorerfolderoptions.cpp:394` | `ExplorerFolderOptions` | Abre direto o menu clássico ao clicar com o botão direito, em vez do menu do Windows 11. Vale para todas as janelas abertas. | Abre direto o menu clássico ao clicar com o botão direito, em vez do menu com a barra de ações. Vale para todas as janelas abertas. | Opens the classic menu directly on right-click, instead of the menu with the action bar. Applies to all open windows. | same: 'menu do Windows 11' -> 'menu com a barra de ações'. |
| 8 | `explorerfolderoptions.cpp:445` | `ExplorerFolderOptions` | A opção depende da integração com NTFS do Windows. | A opção depende de recursos do NTFS que este aplicativo não integra. | The option depends on NTFS features that this application does not integrate. | NTFS is the name of the filesystem (a fact, kept); 'do Windows' goes away. |
| 9 | `explorerfolderoptions.cpp:447` | `ExplorerFolderOptions` | OneDrive e outros provedores de nuvem do Windows não estão integrados. | Provedores de armazenamento em nuvem não estão integrados. | Cloud storage providers are not integrated. | OneDrive was only the example: the sentence holds for any provider. |
| 10 | `explorerfolderoptions.cpp:449` | `ExplorerFolderOptions` | A proteção de arquivos do sistema Windows não é configurada aqui. | A proteção de arquivos do sistema não é configurada aqui. | System file protection is not configured here. | 'sistema Windows' -> 'sistema' (it is the user's system). |
| 11 | `explorerfolderoptions.cpp:464` | `ExplorerFolderOptions` | Mostrar bibliotecas do Windows | Mostrar bibliotecas | Show libraries | 'bibliotecas' is a folder feature; without the brand the label stays clear. |
| 12 | `explorerfolderoptions.cpp:464` | `ExplorerFolderOptions` | As bibliotecas do Windows não estão disponíveis. | As bibliotecas não estão disponíveis. | Libraries are not available. | same. |
| 13 | `explorerfolderoptions.cpp:485` | `ExplorerFolderOptions` | Usar o índice do Windows Search | Usar o índice de pesquisa do sistema | Use the system search index | Windows Search is a Microsoft product; the generic equivalent is the system search index. |
| 14 | `explorerfolderoptions.cpp:486` | `ExplorerFolderOptions` | O aplicativo não usa Windows Search nem o indexador do Windows. | O aplicativo não usa um indexador de pesquisa do sistema. | The application does not use a system search indexer. | same. |
| 15 | `explorerfolderoptions.cpp:493` | `ExplorerFolderOptions` | Pesquisar com Cortana e OneDrive | Pesquisar com assistente virtual e nuvem | Search with a virtual assistant and the cloud | Cortana and OneDrive -> what they are (virtual assistant, cloud). |
| 16 | `explorerfolderoptions.cpp:494` | `ExplorerFolderOptions` | A busca não usa Cortana, OneDrive ou serviços de conta na nuvem. | A busca não usa assistentes virtuais nem serviços de conta na nuvem. | Search does not use virtual assistants or cloud account services. | same. |
| 17 | `explorerhomepage.cpp:307` | `PCManFM::ExplorerHomePage` | Explorador de Arquivos precisa de permissão para mostrar seus arquivos usados recentemente aqui. | O gerenciador de arquivos precisa de permissão para mostrar seus arquivos usados recentemente aqui. | The file manager needs permission to show your recently used files here. | the Windows program -> the file manager (the application itself). |
| 18 | `explorerneterrors.cpp:92` | `PCManFM::ExplorerNetErrors` | Explorador de Arquivos | Gerenciador de Arquivos | File Manager | title of the network/path error boxes. |
| 19 | `explorerneterrors.cpp:143` | `PCManFM::ExplorerNetErrors` | O Windows não pode localizar '%1'. Verifique a ortografia e tente novamente. | O sistema não pode localizar '%1'. Verifique a ortografia e tente novamente. | The system can't find '%1'. Check the spelling and try again. | the example given by the owner. |
| 20 | `explorerneterrors.cpp:167` | `PCManFM::ExplorerNetErrors` | O Windows não pode acessar %1 | O sistema não pode acessar %1 | The system can't access %1 | same. |
| 21 | `explorerneterrors.cpp:222` | `PCManFM::ExplorerNetErrors` | O Windows não pode acessar '%1'. | O sistema não pode acessar '%1'. | The system can't access '%1'. | same. |
| 22 | `preferencesdialog.cpp:393` | `PCManFM::PreferencesDialog` | Desligado (padrão seguro): o foco inicial e a tecla Enter ficam em "Não". Ligado: ficam em "Sim", como no Windows. Esc, o X e Alt+F4 sempre respondem "Não". | Desligado (padrão seguro): o foco inicial e a tecla Enter ficam em "Não". Ligado: ficam em "Sim". Esc, o X e Alt+F4 sempre respondem "Não". | Off (the safe default): the initial focus and the Enter key are on "No". On: they are on "Yes". Esc, the X and Alt+F4 always answer "No". | the comparison 'como no Windows' tells the user nothing; it goes away. |
| 23 | `explorerhomefilter.cpp:23` | `PCManFM::ExplorerHomeFilter` | Word | Documentos | Documents | Word is a Microsoft product; the filter lists text files (doc, docx, odt...). |
| 24 | `explorerhomefilter.cpp:24` | `PCManFM::ExplorerHomeFilter` | Excel | Planilhas | Spreadsheets | same (xls, xlsx, ods...). |
| 25 | `explorerhomefilter.cpp:25` | `PCManFM::ExplorerHomeFilter` | PowerPoint | Apresentações | Presentations | same (ppt, pptx, odp...). |

Effects beyond the text: the Home page filter (`explorerhomefilter.cpp`) now also accepts `odt/ott`, `ods/ots` and `odp/otp`, because «Documentos», «Planilhas» and «Apresentações» (Documents, Spreadsheets, Presentations) would be misleading if they listed only the Office formats (owner's decision whether to keep only doc/xls/ppt).

## 2. Kept texts (allow list of the `brand-text` test)

| Context | Start of msgid | Why the name stays |
|---|---|---|
| `ExplorerAboutDialog` | O ExplorerQt é um projeto independente | non-affiliation notice: names Microsoft, Windows and Explorer as the marks the look refers to |
| `ExplorerAboutDialog` | Windows, Explorer, Segoe e Fluent são marcas | trademark notice of the Licenses page: the owner must be named |
| `ExplorerAboutDialog` | Qt 6 (LGPL-3.0) é a base da interface | credit line of the MIT / OFL components (Fluent System Icons, Selawik): 'Copyright Microsoft' is the copyright holder |
| `ExplorerAboutDialog` | Ícones do Windows | About heading for the optional downloaded icon theme named Windows |
| `ExplorerAboutDialog` | Os ícones do Windows não fazem parte | About text of that theme: says they are not part of ExplorerQt (what they are is the name of the theme) |
| `PCManFM::Application` | Os ícones do Windows baixados não passaram | notice about the downloaded icons of the theme named Windows |
| `PCManFM::Application` | Usar ícones do Windows | title of the box of the theme named Windows |
| `PCManFM::ExplorerIconTheme` | Usar ícones do Windows | title of the download window / consent box of the theme named Windows |
| `PCManFM::ExplorerIconTheme` | Os ícones do Windows serão baixados | consent box of the theme named Windows |
| `PCManFM::ExplorerIconTheme` | • Os ícones são propriedade da Microsoft | the disclaimer: the icons are Microsoft's property, from a third-party repository (must stay) |
| `PCManFM::ExplorerIconTheme` | Os ícones do Windows são baixados após | tooltip of the theme named Windows |
| `PCManFM::ExplorerIconTheme` | No tema Windows, usa os ícones baixados | tooltip of 'Preferir os ícones baixados': says which theme the box is about (the theme named Windows) |
| `PCManFM::ExplorerIconTheme` | Windows | label of the icon theme combo: the name of the theme (owner's decision, see docs/fidelity/brand-text.md) |
| `ExplorerFolderOptions` | Volta ao tema Fluent e apaga os ícones do Windows | tooltip of 'Remover ícones baixados' (the theme named Windows) |
| `PCManFM::PreferencesDialog` | Como no Windows (padrão) | choice of the mouse wheel (`wheel-scroll.md`): the scrolling measured on Windows, against the user's own numbers (owner's wording) |
| `PCManFM::ExplorerNavMenu` | Abrir janela do Power&Shell aqui | label of a row of the measured reference table that the app omits (omitted() is used by tests only): never shown |
| `PCManFM::ExplorerNavMenu` | Verificar com o Microsoft Defender | same: omitted row of the reference table, never shown |
| `PCManFM::ExplorerNavMenu` | Ligar BitLoc&ker | same: omitted row of the reference table, never shown |
| `DesktopEntryDialog` | Semicolon separated categories | 'Office' is a category of the freedesktop.org Desktop Entry specification |

All the other interface texts, in pt-BR (source), en, en_GB and in the 53 remaining catalogs, do **not** contain Windows, Microsoft, OneDrive, Cortana, Office, BitLocker, Defender, PowerShell, Word/Excel/PowerPoint, «File Explorer», «Explorador de Arquivos» or «Meu Computador».

### Owner's decision (proposals, NONE of this was applied)

- **Name of the «Windows» icon theme** (combo in Preferences and in Folder Options; «Usar ícones do Windows» (Use Windows icons), «Os ícones do Windows baixados…» (The downloaded Windows icons…), the notice title, the About heading): stays because it is the name of what is downloaded (Microsoft icons from a third-party repository) and the notice has to say whose they are. Alternatives, if wanted: «Ícones externos (estilo Windows)» (External icons (Windows style)), «Ícones de terceiros» (Third-party icons) or «Ícones clássicos» (Classic icons); the saved value `IconTheme=windows` would not change.
- **«Fluent (padrão)»** (Fluent (default)): name of a third-party design system with attribution (About/NOTICE). Not renamed. Alternative: «Padrão» (Default).
- **About description**: now neutral. The first About page still says that the «Windows» and «Explorer» marks are cited «só para dizer qual aparência o programa imita» (only to say which look the program imitates) (non-affiliation notice, kept).
- **Navigation menu rows that the app omits** (PowerShell, Microsoft Defender, BitLocker): the code only uses them in the measured reference table (`omitted()`, used only by tests). They remain in the catalog and in the allow list; if preferred, the code can stop marking them for translation (and the 3 messages leave the 57 `.ts`).
- **Windows vocabulary without a brand** (Este Computador, Acesso rápido, Lixeira, Início, Galeria, Rede, Bibliotecas — This PC, Quick access, Recycle Bin, Home, Gallery, Network, Libraries): these are the names the application gives its own pages and not product names; unchanged.
- **«Aplicativo do Windows» as a file type (.exe/.lnk/.msi)**: the app does not have this string; the type names come from the system MIME database. Nothing to change.
- **Formats and protocols**: there is no interface text with «Windows bitmap», «Windows-1252» or «compartilhamento do Windows/SMB»; only NTFS/vfat/ZIP/CAB (format names, kept).

## 3. Out of scope (not interface text); only listed

- **Product name and description**: `README.md`, `explorerqt.1.in` (man), `packaging/explorerqt.desktop*` (`Comment`, `Comment[pt_BR]`), `packaging/debian-copyright`, `.deb`, `CHANGELOG.md`, `packaging/THIRD_PARTY_NOTICES.md`, `.github/*`: they say «Windows 11 Explorer interface».
- **Fidelity docs** (`docs/fidelity/*`) and code comments: they cite Windows as the measured reference.
- **Identifiers**: `IconTheme=windows`, `windowsIconsDownload`/`windowsIcons*` (objectName), `explorerwindowsicons.*`, `windows-icons.verified`, `file-dialog-windows.json`, `windowsSearchIndexer` (option key), `win11-*` (Qt theme names), test names.
- **Untranslated internal tables** of `explorercontextmenu.h` and `omissionReason()` of `explorernavmenu.cpp` («antivírus do Windows» (Windows antivirus)…): documentation of the omitted rows, never displayed.
- **Resources and credits**: Fluent System Icons / Selawik (attribution), the PNGs of `docs/fidelity` (own captures of ExplorerQt; the reference captures of the Windows interface are not distributed, see `docs/PUBLISHING_AUDIT.md`).

## 4. Translations

Each replaced msgid is a new message in the catalogs (the old translation stops matching). The flow used, in order:

1. `tools/i18n/ts_rekey.py` (25 new steps; it now understands the quotes and apostrophes that `lupdate` writes in `<source>`): changes the key in the 53 languages, in en/en_GB only the key, in pt_BR removes it.
2. `tools/i18n/en_catalog.py` + `fill_en.py`: the English (en and en_GB) of the 25 messages. The `lupdate` extraction = en = en_GB (0 missing).
3. `tools/i18n/batches/brand-text-batch8.json` (batch 8: 25 messages x 51 languages, model-generated like the others, without native review), unpacked by `tools/i18n/unpack_batch.py` and applied by `tools/i18n/apply_translations.py`. No new translation has Windows/Microsoft/OneDrive/Cortana; placeholders `%1`, the line break of the «clássicos» (classic) box and the quotes of «Não»/«Sim» (No/Yes) were validated by the tool.
4. `tools/i18n/superseded.json` (new): lists the 25 old messages (and the 2 orphans below); `apply_translations.py` ignores them in all old batches and in the translators' files, so that a new run never writes the old text back.
5. `tools/i18n/ts_drop_messages.py` (new, only deletes, refuses what is still in the source): removed from the catalogs the two orphan messages «Windows-style, redrawn…» and «The built-in icon theme is always used…» of `PreferencesDialog` (unused in the code).

Languages: the project's 49 «full» ones (incl. `pt` and `es_VE`) received the 25. **Low confidence** (as the project already records in `docs/i18n-translations.md`): `ie` (21 of the 25: the ones it already had), `kab` (3: libraries/index), `ug` and `si` (25, «medium» confidence; spelling and grammar not checked by natives). `arn` and `lg` never translated the old messages and remain in English. The translators' notes in `docs/i18n-translations.md` («termos do Windows 11…» (Windows 11 terms…)) are internal documentation and did not change.

To integrate: copy the batch to the shared batch directory with `python3 tools/i18n/unpack_batch.py tools/i18n/batches/brand-text-batch8.json .state/i18n-todo` (ids 1543-1567, after the `todo7.json` that already exists).

## 5. Tests

- `brand-text` (`tests/i18n/test_brand_text.py`, ctest `brand-text`): extracts the pt-BR source with `lupdate` and scans the 57 `.ts` (msgid and translation, without URLs); it fails if it finds a brand outside the allow list, if an entry of the list matches no message (list with no leftovers) or if an old text comes back.
- **RED** at commit 1: 25 source messages and ~1000 catalog ones failed. **Mutation** (copy of the source/catalogs): reintroducing «O Windows não pode localizar» in the source fails 2 tests; «Windows» in a `de` translation fails `test_every_catalogue`; «Pesquisar com Cortana» fails the source test; with no allow-list entry the test fails on the kept messages (`test_the_detector_sees_the_allowed_messages`).
- Tests that pinned the old text, updated only to the new text: `tst_neterrors` (title, «O sistema não pode…», «The system can't…»), `tst_home` (permission), `tst_homefilter` (Documentos/Planilhas/Apresentações), `tst_ctxmenu` (label of the classic menu), `tst_about` (description: «Windows 11» is no longer required and becomes forbidden there).
