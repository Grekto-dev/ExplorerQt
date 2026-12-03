<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# Marca Windows/Microsoft no texto da interface (lote w41)

O ExplorerQt roda em Linux. Um texto como «O Windows não pode acessar…» diz ao usuário que o sistema dele é outra coisa, e «Pesquisar com Cortana e OneDrive» oferece produtos que o programa não tem. Este lote troca esses textos, **caso a caso**, por um equivalente natural que não cita o sistema nem produtos da Microsoft, mantendo o sentido e o tamanho aproximado (os testes `textfit-*` medem). Onde a menção é um fato ou uma atribuição que a lei ou a licença pedem, o nome fica, numa lista de permissão explícita e comentada no teste `brand-text`.

## Critério

1. **Troca** quando o texto chama o sistema do usuário de «Windows», cita um aplicativo/serviço da Microsoft como se fosse parte do programa ou explica o programa pela marca. O substituto diz o que a coisa é («o sistema», «o gerenciador de arquivos», «nuvem», «assistente virtual»).
2. **Mantém** quando a menção é (i) o aviso do tema de ícones «Windows» de que os ícones são propriedade da Microsoft e vêm de repositório de terceiros; (ii) atribuição de licença e aviso de marcas (Sobre); (iii) nome de formato ou de sistema de arquivos que existe de fato (NTFS, vfat); (iv) o nome do próprio tema «Windows» (decisão do dono, ver abaixo); (v) texto que nenhum usuário vê.
3. **Não mexe** em chaves de configuração, `IconTheme=windows`, ids/objectName, nomes de classe, comentários, nomes de arquivos, testes e docs de fidelidade (identificadores internos e persistidos).

## 1. Textos trocados (25 mensagens)

Contexto = contexto de tradução (`.ts`). «Antes»/«Depois» = msgid pt-BR (o idioma-fonte do código). A coluna EN é o texto novo em inglês (`en`, `en_GB`).

| # | Arquivo:linha | Contexto | Antes (msgid) | Depois (msgid) | EN | Motivo |
|---|---|---|---|---|---|---|
| 1 | `exploreraboutdialog.cpp:195` | `ExplorerAboutDialog` | Gerenciador de arquivos nativo para Linux com a interface do Explorador de Arquivos do Windows 11, construído em Qt Widgets. | Gerenciador de arquivos nativo para Linux, com interface moderna, construído em Qt Widgets. | A native file manager for Linux with a modern interface, built with Qt Widgets. | descrição do produto no Sobre: cita o Windows 11 e o 'Explorador de Arquivos' como se fossem a identidade do programa. A mesma página já traz o aviso de marcas (mantido) que diz qual aparência o programa imita; a descrição fica neutra. |
| 2 | `explorerfolderoptions.cpp:222` | `ExplorerFolderOptions` | Abrir Explorador de Arquivos para: | Abrir o gerenciador de arquivos em: | Open the file manager at: | 'Explorador de Arquivos' é o nome do programa do Windows; aqui é o próprio aplicativo. |
| 3 | `explorerfolderoptions.cpp:224` | `ExplorerFolderOptions` | Abrir Explorador de Arquivos para | Abrir o gerenciador de arquivos em | Open the file manager at | nome acessível da mesma caixa (sem os dois-pontos). |
| 4 | `explorerfolderoptions.cpp:226` | `ExplorerFolderOptions` | As páginas Início e Meu Computador do Windows não são opções de inicialização deste aplicativo. | As páginas Início e Este Computador não são opções de inicialização deste aplicativo. | The Home and This PC pages are not startup options in this application. | 'Meu Computador do Windows' -> o nome que o próprio aplicativo dá à página (Este Computador). |
| 5 | `explorerfolderoptions.cpp:249` | `ExplorerFolderOptions` | OneDrive e recomendações da conta Microsoft não estão disponíveis. | Recomendações de nuvem e de conta online não estão disponíveis. | Cloud and online account recommendations are not available. | OneDrive e 'conta Microsoft' -> 'nuvem' e 'conta online' (o sentido: não há recomendações de serviço online). |
| 6 | `explorerfolderoptions.cpp:382` | `ExplorerFolderOptions` | Usar menus de contexto clássicos↵(estilo Windows 10) | Usar menus de contexto clássicos↵(sem a barra de ações) | Use classic context menus↵(without the action bar) | 'estilo Windows 10' descrevia o menu em lista; a diferença visível é a ausência da barra de ações do topo do menu novo. |
| 7 | `explorerfolderoptions.cpp:394` | `ExplorerFolderOptions` | Abre direto o menu clássico ao clicar com o botão direito, em vez do menu do Windows 11. Vale para todas as janelas abertas. | Abre direto o menu clássico ao clicar com o botão direito, em vez do menu com a barra de ações. Vale para todas as janelas abertas. | Opens the classic menu directly on right-click, instead of the menu with the action bar. Applies to all open windows. | idem: 'menu do Windows 11' -> 'menu com a barra de ações'. |
| 8 | `explorerfolderoptions.cpp:445` | `ExplorerFolderOptions` | A opção depende da integração com NTFS do Windows. | A opção depende de recursos do NTFS que este aplicativo não integra. | The option depends on NTFS features that this application does not integrate. | NTFS é o nome do sistema de arquivos (fato, mantido); 'do Windows' sai. |
| 9 | `explorerfolderoptions.cpp:447` | `ExplorerFolderOptions` | OneDrive e outros provedores de nuvem do Windows não estão integrados. | Provedores de armazenamento em nuvem não estão integrados. | Cloud storage providers are not integrated. | OneDrive era só o exemplo: a frase vale para qualquer provedor. |
| 10 | `explorerfolderoptions.cpp:449` | `ExplorerFolderOptions` | A proteção de arquivos do sistema Windows não é configurada aqui. | A proteção de arquivos do sistema não é configurada aqui. | System file protection is not configured here. | 'sistema Windows' -> 'sistema' (é o sistema do usuário). |
| 11 | `explorerfolderoptions.cpp:464` | `ExplorerFolderOptions` | Mostrar bibliotecas do Windows | Mostrar bibliotecas | Show libraries | 'bibliotecas' é um recurso de pasta; sem a marca o rótulo continua claro. |
| 12 | `explorerfolderoptions.cpp:464` | `ExplorerFolderOptions` | As bibliotecas do Windows não estão disponíveis. | As bibliotecas não estão disponíveis. | Libraries are not available. | idem. |
| 13 | `explorerfolderoptions.cpp:485` | `ExplorerFolderOptions` | Usar o índice do Windows Search | Usar o índice de pesquisa do sistema | Use the system search index | Windows Search é produto da Microsoft; o equivalente genérico é o índice de pesquisa do sistema. |
| 14 | `explorerfolderoptions.cpp:486` | `ExplorerFolderOptions` | O aplicativo não usa Windows Search nem o indexador do Windows. | O aplicativo não usa um indexador de pesquisa do sistema. | The application does not use a system search indexer. | idem. |
| 15 | `explorerfolderoptions.cpp:493` | `ExplorerFolderOptions` | Pesquisar com Cortana e OneDrive | Pesquisar com assistente virtual e nuvem | Search with a virtual assistant and the cloud | Cortana e OneDrive -> o que eles são (assistente virtual, nuvem). |
| 16 | `explorerfolderoptions.cpp:494` | `ExplorerFolderOptions` | A busca não usa Cortana, OneDrive ou serviços de conta na nuvem. | A busca não usa assistentes virtuais nem serviços de conta na nuvem. | Search does not use virtual assistants or cloud account services. | idem. |
| 17 | `explorerhomepage.cpp:307` | `PCManFM::ExplorerHomePage` | Explorador de Arquivos precisa de permissão para mostrar seus arquivos usados recentemente aqui. | O gerenciador de arquivos precisa de permissão para mostrar seus arquivos usados recentemente aqui. | The file manager needs permission to show your recently used files here. | o programa do Windows -> o gerenciador de arquivos (o próprio aplicativo). |
| 18 | `explorerneterrors.cpp:92` | `PCManFM::ExplorerNetErrors` | Explorador de Arquivos | Gerenciador de Arquivos | File Manager | título das caixas de erro de rede/caminho. |
| 19 | `explorerneterrors.cpp:143` | `PCManFM::ExplorerNetErrors` | O Windows não pode localizar '%1'. Verifique a ortografia e tente novamente. | O sistema não pode localizar '%1'. Verifique a ortografia e tente novamente. | The system can't find '%1'. Check the spelling and try again. | o exemplo dado pelo dono. |
| 20 | `explorerneterrors.cpp:167` | `PCManFM::ExplorerNetErrors` | O Windows não pode acessar %1 | O sistema não pode acessar %1 | The system can't access %1 | idem. |
| 21 | `explorerneterrors.cpp:222` | `PCManFM::ExplorerNetErrors` | O Windows não pode acessar '%1'. | O sistema não pode acessar '%1'. | The system can't access '%1'. | idem. |
| 22 | `preferencesdialog.cpp:393` | `PCManFM::PreferencesDialog` | Desligado (padrão seguro): o foco inicial e a tecla Enter ficam em "Não". Ligado: ficam em "Sim", como no Windows. Esc, o X e Alt+F4 sempre respondem "Não". | Desligado (padrão seguro): o foco inicial e a tecla Enter ficam em "Não". Ligado: ficam em "Sim". Esc, o X e Alt+F4 sempre respondem "Não". | Off (the safe default): the initial focus and the Enter key are on "No". On: they are on "Yes". Esc, the X and Alt+F4 always answer "No". | a comparação 'como no Windows' não informa nada ao usuário; sai. |
| 23 | `explorerhomefilter.cpp:23` | `PCManFM::ExplorerHomeFilter` | Word | Documentos | Documents | Word é produto da Microsoft; o filtro lista arquivos de texto (doc, docx, odt...). |
| 24 | `explorerhomefilter.cpp:24` | `PCManFM::ExplorerHomeFilter` | Excel | Planilhas | Spreadsheets | idem (xls, xlsx, ods...). |
| 25 | `explorerhomefilter.cpp:25` | `PCManFM::ExplorerHomeFilter` | PowerPoint | Apresentações | Presentations | idem (ppt, pptx, odp...). |

Efeitos além do texto: o filtro da página Início (`explorerhomefilter.cpp`) passou a aceitar também `odt/ott`, `ods/ots` e `odp/otp`, porque «Documentos», «Planilhas» e «Apresentações» seriam enganosos listando só os formatos do Office (decisão do dono se prefere manter só doc/xls/ppt).

## 2. Textos mantidos (lista de permissão do teste `brand-text`)

| Contexto | Começo do msgid | Por que o nome fica |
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
| `PCManFM::ExplorerIconTheme` | Windows | label of the icon theme combo: the name of the theme (owner's decision, see docs/fidelity/brand-text.md) |
| `ExplorerFolderOptions` | Volta ao tema Fluent e apaga os ícones do Windows | tooltip of 'Remover ícones baixados' (the theme named Windows) |
| `PCManFM::ExplorerNavMenu` | Abrir janela do Power&Shell aqui | label of a row of the measured reference table that the app omits (omitted() is used by tests only): never shown |
| `PCManFM::ExplorerNavMenu` | Verificar com o Microsoft Defender | same: omitted row of the reference table, never shown |
| `PCManFM::ExplorerNavMenu` | Ligar BitLoc&ker | same: omitted row of the reference table, never shown |
| `DesktopEntryDialog` | Semicolon separated categories | 'Office' is a category of the freedesktop.org Desktop Entry specification |

Todos os outros textos da interface, em pt-BR (fonte), en, en_GB e nos 53 demais catálogos, **não** contêm Windows, Microsoft, OneDrive, Cortana, Office, BitLocker, Defender, PowerShell, Word/Excel/PowerPoint, «File Explorer», «Explorador de Arquivos» nem «Meu Computador».

### Decisão do dono (propostas, NADA disso foi aplicado)

- **Nome do tema de ícones «Windows»** (combo em Preferências e em Opções de Pasta; «Usar ícones do Windows», «Os ícones do Windows baixados…», título do aviso, cabeçalho do Sobre): continua porque é o nome do que se baixa (ícones da Microsoft de um repositório de terceiros) e o aviso precisa dizer de quem são. Alternativas, se quiser: «Ícones externos (estilo Windows)», «Ícones de terceiros» ou «Ícones clássicos»; o valor salvo `IconTheme=windows` não mudaria.
- **«Fluent (padrão)»**: nome de um sistema de design de terceiro com atribuição (Sobre/NOTICE). Não renomeado. Alternativa: «Padrão».
- **Descrição do Sobre**: agora neutra. A primeira página do Sobre continua dizendo que as marcas «Windows» e «Explorer» são citadas «só para dizer qual aparência o programa imita» (aviso de não afiliação, mantido).
- **Linhas do menu de navegação que o app omite** (PowerShell, Microsoft Defender, BitLocker): o código só as usa na tabela de referência medida (`omitted()`, usada só pelos testes). Seguem no catálogo e na lista de permissão; se preferir, o código pode deixar de marcá-las para tradução (e as 3 mensagens saem dos 57 `.ts`).
- **Vocabulário do Windows sem marca** (Este Computador, Acesso rápido, Lixeira, Início, Galeria, Rede, Bibliotecas): são os nomes que o aplicativo dá às suas próprias páginas e não nomes de produto; não mudaram.
- **«Aplicativo do Windows» como tipo de arquivo (.exe/.lnk/.msi)**: o app não tem essa string; os nomes de tipo vêm do banco MIME do sistema. Nada a mudar.
- **Formatos e protocolos**: não há texto de interface com «Windows bitmap», «Windows-1252» ou «compartilhamento do Windows/SMB»; só NTFS/vfat/ZIP/CAB (nomes de formato, mantidos).

## 3. Fora de escopo (não são texto da interface); só listados

- **Nome e descrição do produto**: `README.md`, `explorerqt.1.in` (man), `packaging/explorerqt.desktop*` (`Comment`, `Comment[pt_BR]`), `packaging/debian-copyright`, `.deb`, `CHANGELOG.md`, `packaging/THIRD_PARTY_NOTICES.md`, `.github/*`: dizem «Windows 11 Explorer interface».
- **Docs de fidelidade** (`docs/fidelity/*`) e comentários de código: citam o Windows como referência medida.
- **Identificadores**: `IconTheme=windows`, `windowsIconsDownload`/`windowsIcons*` (objectName), `explorerwindowsicons.*`, `windows-icons.verified`, `file-dialog-windows.json`, `windowsSearchIndexer` (chave de opção), `win11-*` (nomes de temas Qt), nomes de teste.
- **Tabelas internas não traduzidas** de `explorercontextmenu.h` e `omissionReason()` de `explorernavmenu.cpp` («antivírus do Windows»…): documentação das linhas omitidas, nunca exibida.
- **Recursos e créditos**: Fluent System Icons / Selawik (atribuição), 28 PNGs de `docs/fidelity` (ver o inventário).

## 4. Traduções

Cada msgid trocado é uma mensagem nova nos catálogos (a tradução antiga deixa de casar). O fluxo usado, na ordem:

1. `tools/i18n/ts_rekey.py` (25 passos novos; passou a entender as aspas e apóstrofos que o `lupdate` grava em `<source>`): troca a chave nos 53 idiomas, em en/en_GB só a chave, em pt_BR remove.
2. `tools/i18n/en_catalog.py` + `fill_en.py`: o inglês (en e en_GB) das 25 mensagens. A extração do `lupdate` = en = en_GB (0 faltando).
3. `tools/i18n/batches/brand-text-batch8.json` (lote 8: 25 mensagens x 51 idiomas, gerado por modelo como os demais, sem revisão nativa), desembrulhado por `tools/i18n/unpack_batch.py` e aplicado por `tools/i18n/apply_translations.py`. Nenhuma tradução nova tem Windows/Microsoft/OneDrive/Cortana; placeholders `%1`, a quebra de linha da caixa «clássicos» e as aspas de «Não»/«Sim» foram validados pela ferramenta.
4. `tools/i18n/superseded.json` (novo): lista as 25 mensagens antigas (e as 2 órfãs abaixo); `apply_translations.py` as ignora em todos os lotes antigos e nos arquivos dos tradutores, para uma nova execução nunca gravar o texto antigo de volta.
5. `tools/i18n/ts_drop_messages.py` (novo, só apaga, recusa o que ainda está no fonte): removeu dos catálogos as duas mensagens órfãs «Windows-style, redrawn…» e «The built-in icon theme is always used…» do `PreferencesDialog` (sem uso no código).

Idiomas: os 49 «full» do projeto (incl. `pt` e `es_VE`) receberam as 25. **Baixa confiança** (como o projeto já registra em `docs/i18n-translations.md`): `ie` (21 das 25: as que já tinha), `kab` (3: bibliotecas/índice), `ug` e `si` (25, confiança «média»; ortografia e gramática não conferidas por nativos). `arn` e `lg` nunca traduziram as mensagens antigas e seguem em inglês. As notas dos tradutores no `docs/i18n-translations.md` («termos do Windows 11…») são documentação interna e não mudaram.

Para integrar: copiar o lote para o diretório de lotes compartilhado com `python3 tools/i18n/unpack_batch.py tools/i18n/batches/brand-text-batch8.json .state/i18n-todo` (ids 1543-1567, depois do `todo7.json` que já existe).

## 5. Testes

- `brand-text` (`tests/i18n/test_brand_text.py`, ctest `brand-text`): extrai o fonte pt-BR com `lupdate` e varre os 57 `.ts` (msgid e tradução, sem URLs); falha se achar uma marca fora da lista de permissão, se uma entrada da lista não corresponde a nenhuma mensagem (lista sem sobra) ou se um texto antigo voltar.
- **RED** no commit 1: 25 mensagens do fonte e ~1000 do catálogo falhavam. **Mutação** (copia do fonte/catálogos): reintroduzir «O Windows não pode localizar» no fonte derruba 2 testes; «Windows» numa tradução `de` derruba `test_every_catalogue`; «Pesquisar com Cortana» derruba o teste do fonte; sem nenhuma entrada de permissão o teste falha nas mensagens mantidas (`test_the_detector_sees_the_allowed_messages`).
- Testes que fixavam o texto antigo, atualizados só para o texto novo: `tst_neterrors` (título, «O sistema não pode…», «The system can't…»), `tst_home` (permissão), `tst_homefilter` (Documentos/Planilhas/Apresentações), `tst_ctxmenu` (rótulo do menu clássico), `tst_about` (descrição: «Windows 11» deixa de ser exigido e passa a ser proibido ali).
