# "Intermittent" SEGFAULTs of `tst_addressbar_flyout` and `tst_explorerchrome` — root cause

Origin: during the gate of agent `w7-fixc` (base `233a2d5`), `explorer-addressbar-flyout` died with SIGSEGV in the `MainWindow` destructor and
`explorer-chrome` in `findChild`, with a fluent build compiling in parallel. Nothing reproduced afterwards. This note records the investigation (W9-C).

## Verdict

**A test bug, not a production one.** Both SEGFAULTs are the very SIGTERM that the *harness* sent to the test process (timeout or interrupted
gate, with the machine under load): `Application` installs a SIGTERM handler (`installSigtermHandler`, `application.cpp`) that closes every
`MainWindow` and calls `quit()`. `MainWindow` has `WA_DeleteOnClose`; the test keeps the window in a `std::unique_ptr` (or in a raw pointer). With the signal
delivered inside a `qWait`/`QTRY_*`, the window is deleted from under the test, which then:

* on leaving the scope does a `delete` of an already freed window (**double delete**: the vptr of the freed block points to a heap/`main_arena` chunk;
  the virtual call becomes `call 0`) → `~unique_ptr<MainWindow>` + `PC = 0`;
* or calls `w->findChild<…>()` (`barOf(w)`) on a window that no longer exists → SIGSEGV in `qt_qFindChild_helper`.

The product's behavior is right: SIGTERM closes the windows and exits cleanly. The machine load and the parallel build only matter
because they make timeouts blow — they do not cause the failure. That is why no repetition loop reproduced it: the trigger is an external signal, not a race.

## Evidence

1. **The original cores still exist** (`coredumpctl`): 14:05:09 `tst_explorerchrome` (`segfault at 1000000001 … libQt6Core+0x18aacc`, in `findChild`) and
   14:05:25 `tst_addressbar_flyout` (`ip 0`, 3 test frames → `qt_static_metacall`). The cores from this investigation (15:04:14, five processes in the same
   second, at the instant the agent was interrupted) have the same signature, and with symbols:
   ```
   #0  0x0000000000000000 in ?? ()
   #1  std::default_delete<PCManFM::MainWindow>::operator() (__ptr=0x5e12af186bf0)
   #2  std::unique_ptr<PCManFM::MainWindow>::~unique_ptr
   #3  AddressFlyoutTest::closingWhileLoadingCancelsTheListing  (tst_addressbar_flyout.cpp:780, end of the function)
   ---
   #0  qt_qFindChild_helper(QObject const*, QAnyStringView, QMetaObject const&, …)
   #1  QObject::findChild<Fm::PathBar*>
   #3  AddressFlyoutTest::barOf (w=0x63b535129640)  /  parentSeg  /  aHungFolderTimesOutAndNeverStarvesTheOtherFlyouts (:312)
   ```
   In the first, the "MainWindow" at `__ptr` has `[0]=heap pointer`, `[1]=&main_arena+…`: it is an **already freed** chunk (unsorted bin).
2. **Deterministic reproduction** with the binary itself: SIGTERM sent at a random instant (3–30 s) to a running test process
   (private environment, offscreen): `tst_addressbar_flyout` **16/16 SIGSEGV**; `tst_explorerchrome` **9/16 SIGSEGV and 7/16 without dying** (the handler only asks
   `quit()` and the test goes on with deleted windows).
3. **The production-race hypothesis was ruled out**: 1138 runs under load (6 `yes` loops with `nice 19` + up to 13 tests in parallel + other agents'
   builds, average load 10–17) without **any** fatal signal — see numbers below; ASAN (with `detect_stack_use_after_return`) and UBSAN clean.

## Investigation numbers (before the fix, base `be1c672`)

| Run | Target | Runs | SIGSEGV/ABRT/ASAN |
|---|---|---|---|
| no sanitizer, `plain` | `explorer-addressbar-flyout` (fluent 145 + clean 145) | 290 (72 of them under `gdb -batch`) | 0 |
| same | `explorer-chrome` (fluent 124 + clean 108) | 232 (54 under gdb) | 0 |
| same | `explorer-chrome-clean` ×40, `-clean-dpr-1.5` ×45, `-clean-dpr-2` ×45, `explorer-command-dpr-1.5/2` ×45 each | 220 | 0 |
| ASAN (`-fsanitize=address -fno-omit-frame-pointer`, `detect_stack_use_after_return=1`) | full flyout ×92 + window-lifecycle subset ×200 | 292 | 0 |
| ASAN | full chrome | 40 | 0 |
| UBSAN (`-fsanitize=undefined -fno-sanitize=vptr`) | flyout ×40 + chrome ×24 | 64 | 0 |
| **Total** | | **1138** | **0** |

Functional failures (test FAIL!, never a signal) seen under this extreme load, **independent** of the SEGFAULT and *not* handled here:
`aCancelledScanThatComesBackLateIsNeitherShownNorCached` (`stuckWorkerCount()==1` at line 564; hypothesis from reading the code: the test's `Gate`
closes again between `cleanup()`'s `release()` and the wake-up of a late worker, which re-enters the `while(!open)`),
`aFolderWhoseNameIsNotUtf8IsOpenedByItsBytes` (line 857), `aSlowListingOnAMountMarksTheFolderNotTheMount…`, and
`theNeighbourPushedAsideByAReorderCarriesItsTitleWithItsSlidingCard` (animation with a 3 px tolerance; 37/40 under ASAN, 8/178 without). Also
a UBSAN finding with `vptr` on: `ExplorerDialogChrome::eventFilter` (`explorerdialogchrome.cpp:312`) compares a `QPointer<QDialog>` with a `QObject*`
whose type, during construction, is still `QWidget` (invalid downcast, harmless in practice, not the cause).

## Fix (tests only)

`tests/chrome/tst_addressbar_flyout.cpp` and `tests/chrome/tst_explorerchrome.cpp`: after `app.init()`, `std::signal(SIGTERM, SIG_DFL)` — a test
stops when told to stop (the harness sees "terminated by SIGTERM", no core and no false SEGFAULT). The product does not change.

Deterministic RED: `AddressFlyoutTest::sigtermStopsTheTestProcessInsteadOfDeletingItsWindows` brings up a child (`--sigterm-child`) set up by
`main()` exactly like the real test, with a `MainWindow` open, sends SIGTERM to itself and requires shell status 143 (killed by the signal).
Before the fix: `rc=139` (SIGSEGV) **10/10**. After: `rc=143` **150/150** (under load) and, with SIGTERM at a random instant in the full binaries,
**32/32 killed by SIGTERM** (before: 25 SEGV + 7 not dying out of 32).

Full loops after the fix (same extreme load): flyout 80 runs (fluent 40 + clean 40), chrome 71 (fluent 40 + clean 31, loop interrupted):
**0 fatal signals**; the only functional failures are the 5 of `aCancelledScan…` (line 564) already listed above, unrelated to the signal.

Gap: there is no record of who sent the SIGTERM in the original gate; the attribution comes from the identical signature in the 14:05 cores and from the reproduction. Gap: the other test binaries that create `PCManFM::Application` (`tst_statusinfo`, `tst_msgbox`, …) have the same exposure; only these two were
fixed here. Tests that hold windows in a `unique_ptr` are the most exposed.
