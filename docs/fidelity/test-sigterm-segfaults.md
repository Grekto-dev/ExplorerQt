# SEGFAULTs "intermitentes" de `tst_addressbar_flyout` e `tst_explorerchrome` — causa raiz

Origem: durante o gate do agente `w7-fixc` (base `233a2d5`), `explorer-addressbar-flyout` morreu com SIGSEGV no destrutor de `MainWindow` e
`explorer-chrome` em `findChild`, com um build fluent compilando em paralelo. Nada reproduzia depois. Esta nota registra a investigação (W9-C).

## Veredito

**Bug de teste, não de produção.** Os dois SEGFAULTs são o próprio SIGTERM que o *harness* mandou ao processo de teste (tempo-limite ou gate
interrompido, com a máquina carregada): o `Application` instala um tratador de SIGTERM (`installSigtermHandler`, `application.cpp`) que fecha todo
`MainWindow` e chama `quit()`. `MainWindow` tem `WA_DeleteOnClose`; o teste guarda a janela num `std::unique_ptr` (ou num ponteiro cru). Com o sinal
entregue dentro de um `qWait`/`QTRY_*`, a janela é apagada por baixo do teste, que então:

* ao sair do escopo faz `delete` de uma janela já liberada (**double delete**: o vptr do bloco liberado aponta para um chunk do heap/`main_arena`;
  a chamada virtual vira `call 0`) → `~unique_ptr<MainWindow>` + `PC = 0`;
* ou chama `w->findChild<…>()` (`barOf(w)`) numa janela que já não existe → SIGSEGV em `qt_qFindChild_helper`.

O comportamento do produto está certo: SIGTERM fecha as janelas e encerra de forma limpa. A carga da máquina e o build em paralelo só importam
porque fazem estourar tempos-limite — não causam a falha. Por isso nenhum laço de repetição reproduzia: o gatilho é um sinal externo, não uma corrida.

## Evidência

1. **Os cores originais ainda existem** (`coredumpctl`): 14:05:09 `tst_explorerchrome` (`segfault at 1000000001 … libQt6Core+0x18aacc`, em `findChild`) e
   14:05:25 `tst_addressbar_flyout` (`ip 0`, 3 quadros de teste → `qt_static_metacall`). Os cores desta investigação (15:04:14, cinco processos no mesmo
   segundo, no instante em que o agente foi interrompido) têm a mesma assinatura, e com símbolos:
   ```
   #0  0x0000000000000000 in ?? ()
   #1  std::default_delete<PCManFM::MainWindow>::operator() (__ptr=0x5e12af186bf0)
   #2  std::unique_ptr<PCManFM::MainWindow>::~unique_ptr
   #3  AddressFlyoutTest::closingWhileLoadingCancelsTheListing  (tst_addressbar_flyout.cpp:780, fim da função)
   ---
   #0  qt_qFindChild_helper(QObject const*, QAnyStringView, QMetaObject const&, …)
   #1  QObject::findChild<Fm::PathBar*>
   #3  AddressFlyoutTest::barOf (w=0x63b535129640)  /  parentSeg  /  aHungFolderTimesOutAndNeverStarvesTheOtherFlyouts (:312)
   ```
   No primeiro, o "MainWindow" em `__ptr` tem `[0]=ponteiro de heap`, `[1]=&main_arena+…`: é um chunk **já liberado** (unsorted bin).
2. **Reprodução determinística** com o próprio binário: SIGTERM enviado em instante aleatório (3–30 s) a um processo de teste em andamento
   (ambiente privado, offscreen): `tst_addressbar_flyout` **16/16 SIGSEGV**; `tst_explorerchrome` **9/16 SIGSEGV e 7/16 sem morrer** (o tratador só pede
   `quit()` e o teste segue com janelas apagadas).
3. **Descartada a hipótese de corrida de produção**: 1138 execuções sob carga (6 laços `yes` com `nice 19` + até 13 testes em paralelo + builds de
   outros agentes, load médio 10–17) sem **nenhum** sinal fatal — ver números abaixo; ASAN (com `detect_stack_use_after_return`) e UBSAN limpos.

## Números da investigação (antes da correção, base `be1c672`)

| Execução | Alvo | Execuções | SIGSEGV/ABRT/ASAN |
|---|---|---|---|
| sem sanitizador, `plain` | `explorer-addressbar-flyout` (fluent 145 + clean 145) | 290 (72 delas sob `gdb -batch`) | 0 |
| idem | `explorer-chrome` (fluent 124 + clean 108) | 232 (54 sob gdb) | 0 |
| idem | `explorer-chrome-clean` ×40, `-clean-dpr-1.5` ×45, `-clean-dpr-2` ×45, `explorer-command-dpr-1.5/2` ×45 cada | 220 | 0 |
| ASAN (`-fsanitize=address -fno-omit-frame-pointer`, `detect_stack_use_after_return=1`) | flyout completo ×92 + subconjunto de ciclo de vida da janela ×200 | 292 | 0 |
| ASAN | chrome completo | 40 | 0 |
| UBSAN (`-fsanitize=undefined -fno-sanitize=vptr`) | flyout ×40 + chrome ×24 | 64 | 0 |
| **Total** | | **1138** | **0** |

Falhas funcionais (FAIL! de teste, nunca sinal) vistas sob essa carga extrema, **independentes** do SEGFAULT e *não* tratadas aqui:
`aCancelledScanThatComesBackLateIsNeitherShownNorCached` (`stuckWorkerCount()==1` na linha 564; hipótese pela leitura do código: o `Gate` do teste
volta a fechar entre a `release()` do `cleanup()` e o despertar de um worker atrasado, que reentra no `while(!open)`),
`aFolderWhoseNameIsNotUtf8IsOpenedByItsBytes` (linha 857), `aSlowListingOnAMountMarksTheFolderNotTheMount…`, e
`theNeighbourPushedAsideByAReorderCarriesItsTitleWithItsSlidingCard` (animação com tolerância de 3 px; 37/40 sob ASAN, 8/178 sem). Também
um achado do UBSAN com `vptr` ligado: `ExplorerDialogChrome::eventFilter` (`explorerdialogchrome.cpp:312`) compara `QPointer<QDialog>` com um `QObject*`
cujo tipo, durante a construção, ainda é `QWidget` (downcast inválido, inofensivo na prática, não é a causa).

## Correção (só nos testes)

`tests/chrome/tst_addressbar_flyout.cpp` e `tests/chrome/tst_explorerchrome.cpp`: depois de `app.init()`, `std::signal(SIGTERM, SIG_DFL)` — um teste
para quando mandam parar (o harness vê "terminado por SIGTERM", sem core e sem falso SEGFAULT). O produto não muda.

RED determinístico: `AddressFlyoutTest::sigtermStopsTheTestProcessInsteadOfDeletingItsWindows` sobe um filho (`--sigterm-child`) montado por
`main()` exatamente como o teste real, com uma `MainWindow` aberta, manda SIGTERM a si mesmo e exige status de shell 143 (morto pelo sinal).
Antes da correção: `rc=139` (SIGSEGV) **10/10**. Depois: `rc=143` **150/150** (sob carga) e, com SIGTERM em instante aleatório nos binários completos,
**32/32 mortos por SIGTERM** (antes: 25 SEGV + 7 sem morrer em 32).

Laços completos depois da correção (mesma carga extrema): flyout 80 execuções (fluent 40 + clean 40), chrome 71 (fluent 40 + clean 31, laço interrompido):
**0 sinais fatais**; as únicas falhas funcionais são as 5 do `aCancelledScan…` (linha 564) já listadas acima, sem relação com o sinal.

Lacuna: não há registro de quem enviou o SIGTERM no gate original; a atribuição vem da assinatura idêntica nos cores de 14:05 e da reprodução. Lacuna: os demais binários de teste que criam `PCManFM::Application` (`tst_statusinfo`, `tst_msgbox`, …) têm a mesma exposição; só estes dois foram
corrigidos aqui. Tests que seguram janelas em `unique_ptr` são os mais sujeitos.
