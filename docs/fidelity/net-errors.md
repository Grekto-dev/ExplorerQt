# Erros de navegação, rede e montagem — as caixas medidas do Windows 11 (Onda 8, lote L4)

Autor: Grekto. Código: `pcmanfm/explorerneterrors.{h,cpp}` (mapeamento puro + `Presenter`), pontos de chamada em `tabpage.cpp` (`onFolderError`, `chdir`, `noteTypedPath`, `enterComputer`), `mainwindow.cpp` (`onPathEntryReturnPressed`, `onPathBarChdir`), `explorerstyle_nav.cpp` (`mountOp`), `explorercomputersource.cpp` / `explorercomputerpage.{h,cpp}` (montar / ejetar). Testes: `tests/neterrors/` (`tst_neterrors`; CTest `neterrors-dpr-{1,1.5,2}` e `neterrors-textfit-dpr*-font*`).
Medidas (VM Windows 11 pt-BR, 100 %, fora do Git em `.state/p8/`): **M-D** (`w8-ref/M-D/RESUMO.md`: `C:\naoexiste`, `a|b`, `\\servidor-inexistente\x`), **1-pasta-sem-acesso** (`w11-ref/`), **M-C** (`w8-ref/M-C`: «Pasta em Uso»), **7-erros-excluir-colar** (`w11-ref`: «Arquivo em Uso»). Motor das caixas: `ExplorerMessageBox` (`message-boxes.md`).

Convenção: **MEDIDO** = capturado na VM · **INFERIDO** = o texto mais provável do Windows, sem medida (`BoxSpec::inferred == true`; lista abaixo). O texto do Windows vem do medido, **mesmo quando menciona o produto** («O Windows não pode localizar …»): é texto do Windows medido, não texto do app.

## 1. Defeito corrigido

`tabpage.cpp` mostrava para pasta sem permissão um texto **inferido** («Local não disponível» / «%1 não está acessível. Acesso negado.», só OK) que **não bate** com o medido. Agora a caixa é a medida (título = nome da pasta; «No momento, você não tem permissão para acessar esta pasta.»; «Clique em Continuar para obter acesso permanente a esta pasta.»; [Continuar][Cancelar]). O breadcrumb mantinha o caminho que falhou quando a pasta tinha informação mas não listava (permissão negada): a volta ao caminho anterior (C05) só valia para pasta sem informação.

## 2. As caixas (texto, botões, padrão, Esc)

Perfis do motor: «claro» = `Appearance::Light` (a caixa não escurece, como no Windows: MEDIDO igual claro/escuro). «Em Uso» segue o tema do app (M-C).

| caixa | título | instrução / texto | botões (padrão · Esc) | ícone | status |
|---|---|---|---|---|---|
| **Caminho não encontrado** (`PathNotFound`) | `Explorador de Arquivos` | `O Windows não pode localizar '<digitado>'. Verifique a ortografia e tente novamente.` (aspas simples retas; eco do que foi digitado, inclusive `a\|b`) | `OK` (padrão · Esc) | erro (círculo laranja, X branco) | MEDIDO (M-D: `C:\naoexiste` e `a\|b`, uma linha, Esc fecha) |
| **Sem permissão** (`NoPermission`) | nome da pasta (sem caminho) | instrução azul `#003399` «No momento, você não tem permissão para acessar esta pasta.» + «Clique em Continuar para obter acesso permanente a esta pasta.» | `Continuar` (ícone de escudo; padrão) · `Cancelar` (Esc) | aviso (triângulo amarelo) | MEDIDO (1-pasta-sem-acesso, 352×185: quebra a coluna de texto em 280 px) |
| **Erro de rede** (`NetworkError`) | `Erro de rede` | instrução azul «O Windows não pode acessar <digitado ou URI>» + «Verifique a ortografia do nome. Caso contrário, pode ocorrer um problema na rede. Para tentar identificar e resolver problemas de rede, clique em Diagnosticar.» + expansor `Ver detalhes` (recolhido) → `Código de erro: 0x80070043` / `O nome da rede não foi encontrado.` | `Diagnosticar` (padrão) · `Cancelar` (Esc) | nenhum | MEDIDO (M-D, `\\servidor-inexistente\x`). Código `0x80070043` MEDIDO para host inexistente; `0x80070035` («O caminho da rede não foi encontrado.», texto MEDIDO em «Restaurando Conexões de Rede») para os demais: **código INFERIDO** |
| **Pasta em Uso** (`FolderInUse`, GIO `BUSY` ao abrir) | `Pasta em Uso` | «A ação não pode ser concluída porque o arquivo ou a pasta está aberto em outro programa.» + «Feche o arquivo ou a pasta e tente novamente.» + nome | `Tentar novamente` (padrão; reabre a pasta) · `Cancelar` (Esc) | aviso | texto MEDIDO (M-C, ao renomear); **aplicá-lo a «abrir pasta» é INFERIDO** |
| **Ejetar em uso** (`DeviceInUse`, `BUSY` ao ejetar) | `Problema ao Ejetar Dispositivo de Armazenamento em Massa USB` | «Este dispositivo está em uso no momento. Feche todos os programas ou janelas que possam estar usando o dispositivo e tente novamente.» | `Tentar novamente` (padrão; ejeta de novo) · `Cancelar` (Esc) | aviso | **INFERIDO** (de memória; a única unidade óptica da VM é a mídia do sistema) |
| **Local não disponível** (`Unavailable`, volume não montado / sumiu) | `Local não disponível` | «<local> não está acessível.» | `OK` | erro | **INFERIDO** (a frase clássica do Windows; o texto medido é o da permissão) |
| **Genérica** (`Generic`) | `Explorador de Arquivos` | «O Windows não pode acessar '<local>'.» + a mensagem do GIO (inglês) como detalhe | `OK` | erro | **INFERIDO** (sem equivalente medido) |

En-US (Windows 11): «You don't currently have permission to access this folder.» / «Click Continue to permanently get access to this folder.» [Continue][Cancel] (texto dado pelo dono do produto); «Windows can't find '%1'. Check the spelling and try again.» (título `File Explorer`); `Network Error` / «Windows can't access %1» / «Check the spelling of the name. Otherwise, there might be a problem with your network. To try to identify and resolve network problems, click Diagnose.» / `See details` → `Error code: 0x80070043` / `The network name cannot be found.` [Diagnose][Cancel] (o en de «Ver detalhes» / «Ocultar detalhes» é «See details» / «Hide details»: INFERIDO); `Folder In Use` / «The action can't be completed because the folder or a file in it is open in another program.» / «Close the folder or file and try again.» [Try Again][Cancel]; `Problem Ejecting USB Mass Storage Device`; `Location is not available`. Catálogo: `tools/i18n/en_catalog.py`, contexto `PCManFM::ExplorerNetErrors` (as duas entradas antigas de `PCManFM::TabPage` ficam no `.ts` sem uso).

## 3. Mapeamento GIO → caixa (`ExplorerNetErrors::boxFor`)

«remoto» = esquema `smb cifs sftp ssh ftp ftps dav davs http https nfs afp network`. Operação: abrir pasta (`Navigate`), montar (`Mount`), ejetar (`Eject`). Só `Navigate` desfaz a navegação do tab (coluna «volta»).

| erro GIO (domínio, código) | contexto | caixa | código Windows | volta |
|---|---|---|---|---|
| `NOT_FOUND` | local, abrir | Caminho não encontrado | — | sim |
| `INVALID_FILENAME`, `FILENAME_TOO_LONG`, `INVALID_ARGUMENT` | local, abrir | Caminho não encontrado (o `a\|b` medido) | — | sim |
| `NOT_DIRECTORY` | local, abrir | Caminho não encontrado (**INFERIDO**: o Windows abriria o arquivo) | — | sim |
| `PERMISSION_DENIED` | abrir (local ou remoto) | Sem permissão | — | sim |
| `PERMISSION_DENIED` | montar / ejetar | Genérica | — | não |
| `NOT_FOUND`, `NOT_DIRECTORY`, `INVALID_*` | remoto | Erro de rede | `0x80070043` | sim |
| `HOST_NOT_FOUND`; resolvedor `NOT_FOUND` | qualquer | Erro de rede | `0x80070043` (MEDIDO) | sim |
| `TIMED_OUT`, `HOST_UNREACHABLE`, `NETWORK_UNREACHABLE`, `CONNECTION_REFUSED`, `NOT_CONNECTED`, `BROKEN_PIPE`, `PROXY_*`; resolvedor `TEMPORARY_FAILURE` | qualquer | Erro de rede | `0x80070035` (inferido) | sim |
| `NOT_MOUNTED` (a montagem falhou) | remoto | Erro de rede | `0x80070035` | sim |
| `NOT_MOUNTED`, `NOT_FOUND` (montar) | local | Local não disponível | — | sim (abrir) |
| `FAILED` | remoto | Erro de rede | `0x80070035` | sim |
| `FAILED` | local | Genérica | — | não |
| `BUSY` | abrir / montar | Pasta em Uso | — | sim (abrir) |
| `BUSY` | ejetar | Ejetar em uso | — | não |
| `CANCELLED`, `FAILED_HANDLED` | qualquer | **nada** (o usuário cancelou a senha / já foi tratado); a navegação ainda volta | — | sim |
| `IS_DIRECTORY`, `NOT_SUPPORTED`, `TOO_MANY_OPEN_FILES`, demais, outro domínio | qualquer | Genérica | — | não |

Um erro de montagem durante a navegação (`NOT_MOUNTED` → o app monta o volume do local) passa a usar `MountOperation` **não interativa** e lê o erro do sinal `finished`: o libfm deixa de abrir a própria caixa «Error» em inglês (antes: duas caixas, a dele e a do app). As senhas e perguntas do GIO continuam aparecendo (são sinais da operação, não do modo interativo). O mesmo vale para montar / ejetar em «Este Computador» e no painel de navegação.

## 4. Comportamento

- **Não modal, uma por tab.** `Presenter` (um por `TabPage`): a caixa é filha do tab (some com ele), não bloqueia a janela, um erro novo **substitui** a aberta e o mesmo erro de novo é descartado. Digitar vários caminhos errados em seguida nunca empilha janelas (teste `severalWrongPathsDoNotStackBoxes` amostra a cada 5 ms: no máximo 1). Nunca há laço de eventos dentro do callback do job (D-04).
- **Volta ao caminho anterior.** Erro de navegação que significa «não abre» marca `loadFailed_`; o `finish-loading` seguinte desfaz a navegação (a mecânica C05 já existia, só valia para pasta sem informação). O breadcrumb é ressincronizado (`previousFolderRestored`) e o histórico fica como estava (o caminho inválido não entra; teste `canBackward()/canForward()`). Se o usuário digita outro caminho enquanto o anterior ainda carrega ou falhou, o destino da volta continua sendo a **última pasta que carregou** e o histórico é devolvido ao estado dela.
- **Eco do digitado.** `MainWindow` entrega ao tab o texto digitado no editor do breadcrumb / na barra (`noteTypedPath`); sem texto digitado (duplo clique, histórico) a caixa usa o caminho de exibição do local.
- **Esc / X / Alt+F4.** Sempre fecham e não fazem mais nada: o Esc é o botão `Cancelar` (ou o `OK` único); o X e o Alt+F4 (pedido espontâneo do gerenciador de janelas) fecham como o Esc. O Windows mediu Esc (fecha) nas caixas «não encontrado» e «sem permissão»; X / Alt+F4 / Enter em «Continuar» **NÃO MEDIDOS**.
- **«Continuar» e «Diagnosticar» (divergência declarada).** No Windows, «Continuar» pede elevação (UAC) e «Diagnosticar» abre o solucionador de problemas de rede. No Linux **nada é elevado nem executado**: os dois botões ficam, com o texto medido, e **só fecham a caixa**, mantendo o tab na pasta atual. Opção segura escolhida em vez de omitir o botão: a caixa continua idêntica à medida e nenhuma ação privilegiada nasce de um clique. O que o Windows faz depois do «Continuar» não foi medido.
- **Tempo.** O Windows levou ≈ 4,4 s do Enter até o «Erro de rede» (host inexistente), com a barra / aba em estado de carga e **sem** caixa nesse intervalo; o caminho inexistente local responde em 0,3–0,55 s. O app não simula atraso: a caixa aparece quando o GIO responde (o cursor ocupado e o botão «parar» já cobrem a espera); em teste, `sftp://servidor-inexistente.invalid/x` devolveu `HOST_NOT_FOUND` e a caixa «Erro de rede» (a espera depende do resolvedor).
- **Montar / ejetar.** `ExplorerComputerSource` emite `operationFailed(Input, retry)`; `TabPage` mostra a caixa do tab. «Tentar novamente» chama `eject` de novo (teste `ejectInUseShowsTheBoxAndRetryEjectsAgain`). No painel de navegação a caixa é uma por janela.

## 5. Mudanças mínimas declaradas fora dos arquivos do lote

- `explorermessagebox.{h,cpp}` (motor L1; o lote não tem outra forma de desenhar o escudo nem de estreitar a coluna): `Spec::Button::icon` + `ExplorerMessageBox::setButtonIcon(id, icon)` (glifo de 16 px à esquerda do texto; o botão fica mais largo), e `Spec::maxTextWidth` + `setMaxTextWidth(px)` (0 = a do perfil). Nada mais mudou.
- `mainwindow.cpp`: 2 hunks pequenos (`onPathEntryReturnPressed`, `onPathBarChdir`); `explorerstyle_nav.cpp`: `mountOp` (+ 2 membros e 1 argumento no `Cmd::Mount`); `tabpage.cpp` / `.h`: `onFolderError`, `chdir` (carry da volta), `noteTypedPath`, `errorPresenter`; `explorercomputer*`: o sinal e a montagem não interativa.
- Testes antigos adaptados: `tst_explorer` (a caixa de erro agora é `ExplorerMessageBox`, não `QMessageBox`) e `tst_i18n` (`folderWithoutPermissionIsExplainedInTheSessionLanguage`: o texto novo, em pt e en).

## 6. Verificação

`tst_neterrors` (por DPR 1 / 1,5 / 2; `neterrors-textfit-*` repete texto-que-cabe e contraste com fonte 120 % e 150 %; o texto-que-cabe audita também a caixa de rede com os detalhes abertos): tabela de mapeamento (37 linhas), textos medidos pt-BR exatos, en-US, sem português nas caixas em inglês, flags INFERIDO, Esc / X / Alt+F4 seguros em todas as 12 amostras, «Continuar» só fecha, o expansor abre / fecha por clique e por Espaço e a caixa cresce, «Tentar novamente» roda uma vez, não modal, uma por dono, **tab real** (pasta sem permissão `chmod 000`, caminho digitado inexistente no editor do breadcrumb e `a|b`, cinco caminhos errados em seguida, `sftp://` inexistente (**opt-in**: `NETERRORS_REMOTE=1`, porque sobe daemons gvfs / goa / keyring no teste; rodado à mão), histórico à frente limpo), a caixa some com o tab, ejetar em uso com fonte falsa, escudo com as cores medidas, contraste ≥ 4,5:1 em pixels (texto, informativo, detalhes, título, botões; X ≥ 3:1; instrução azul) com a **folha de estilo real** `explorerStyleSheet(dark)` num dono, app claro e escuro, corpo claro mesmo no app escuro (as caixas «claras») e escuro nas «Em Uso». `NETERRORS_SHOTS=<dir>` grava as capturas (12 amostras × claro / escuro).

## 7. Lacunas e diferenças

1. **Expansor «Ver detalhes / Ocultar detalhes»** do «Erro de rede»: existe (caixa recolhida ao abrir, como no Windows; o clique ou o Espaço abrem `Código de erro` + descrição e a caixa cresce ≈ 65 px). O motor não tem expansor: o botão é um filho do painel (`DetailsToggle`, em `explorerneterrors.cpp`) que segue o rodapé e reconstrói a caixa com / sem as linhas (`setDataLines`). O chevron e a ordem de Tab (o expansor é o último) são aproximações a olho.
2. **«Pasta em Uso»**: sem a miniatura e a «Data da criação» da caixa medida (só o nome); «Arquivo em Uso» ao copiar / excluir / renomear é do transferidor e das caixas de L2 / L3 (`explorertransferdialog*`, `explorerfileprompts*`, `explorerrenameprompts*`), fora deste lote; «Acesso Negado à Pasta de Destino» (copiar para pasta protegida, janela `OperationStatusWindow` 449×223) idem. **«Restaurando Conexões de Rede»** (unidade mapeada desconectada) não tem equivalente: o app não restaura conexões.
3. **Fonte**: o app usa Selawik, ≈ 8 % mais larga que a Segoe UI: as quebras de linha diferem um pouco (a instrução da permissão quebra depois de «tem», no Windows depois de «permissão»); o quadro tem a largura medida (352).
4. **Elevação / diagnóstico**: ver §4. **Texto digitado**: a medida mostra `'c:\naoexiste'` em minúsculas (não se sabe se o Windows normalizou ou se foi digitado assim: M-D não separa os dois); o app ecoa o texto exatamente como digitado.
5. **Código Windows do erro de rede** além do host inexistente (`0x80070035`) e **todo o texto de «Local não disponível», ejetar e genérica** são INFERIDOS (§2).
6. **Remoto sem permissão**: o Windows pode usar outra caixa (NÃO MEDIDO); usa-se a mesma de pasta local.
7. Chamadas de `QMessageBox` do `tabpage.cpp` que sobram: «Cannot open as Admin.» (`canOpenAdmin`) e a mensagem em texto de `ExplorerComputerPage::errorOccurred` (caixa `Win32` do filtro). Os `.ts` mantêm as duas entradas antigas de `PCManFM::TabPage`.
