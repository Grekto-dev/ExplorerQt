# Transfers: opt-in presentation on top of the libfm-qt engine

## Available visual evidence

The Windows reference is in `.state/fidelity/reference/phase2/20261031T0003-0300/TRANSFER_READY.json` (outside Git). The real dialog appeared in samples at ~2.984 s and was no longer visible at ~6.259 s; the 2 GiB copy finished and the SHA-256 matched. The state observed in `paste_2s.png` was collapsed, showed 100%, a green bar, "Copiando 1 item" (Copying 1 item), "Mais detalhes" (More details) and pause/cancel icons. The disappearance interval is sampled, not an exact time. The controls were not exercised; no animation or pause/resume semantics is inferred.

## Versioned opt-in seam

`patches/libfm-qt/0001-opt-in-progress-dialog.patch` adds an opt-in `DialogFactory` to `Fm::FileOperation`. Without `setDialogFactory()`, the dialog constructor remains the upstream default. A consumer can register a subclass of `Fm::FileOperationDialog` that controls its presentation; the progress, source/dest, conflict and error methods are virtual. `FileOperation` remains the owner of the job and keeps routing `fileExists` and errors to the same dialog instance. Therefore there is no second engine, no duplicated prompt and no change to the `SKIP`/`OVERWRITE`/`RENAME`/`RETRY`/`ABORT` policy.

The original error API uses `ErrorAction&`; in Qt 6.8 the `BlockingQueuedConnection` connection could not queue that reference (a warning observed at run time and the handler was not called). The overlay adds the signal `Job::errorRequested(..., ErrorAction*)`, keeps the old signal for existing consumers and connects the `FileOperation` flow to the new signal with `BlockingQueuedConnection`. The pointer is valid during the blocking call and allows a synchronous answer under the same contract. This adds/changes C++ symbols; rebuild consumers against the overlay and do not mix headers/ABI of the base SDK with the overlay library.

The factory is static/global and must be installed once at start-up, before starting operations, and cleared only when no operation is pending. The default is `nullptr`. The patch keeps the GIO engine and the upstream error/conflict routines.

## Isolated overlay build

`./scripts/fidelity/build-libfm-overlay.sh`:

1. requires the local libfm-qt checkout at revision `4294f29` and verifies the SHA-256 of the upstream files listed in the script;
2. copies the source, including the LGPL-2.1-or-later licence, to `.state/overlay-source/libfm-qt` and applies the versioned patch;
3. builds/installs exclusively into `.state/libfm-overlay-build` and `.state/libfm-overlay-prefix`;
4. builds and runs `tests/transfer` using the private library.

The script does not write to `.deps`, to the shared SDK prefix or to the system installation. The exported CMake paths are absolute to the local worktree, like the existing SDK.

## Observer and lifecycle

`ExplorerTransferController` is a borrowed observer, not the owner of the `Fm::FileOperationJob`. States: `Idle` before `markStarted()`, `Preparing` when the owner declares it will call `runAsync()`, `Running` after `preparedToRun`, `Cancelling` after a `GCancellable` request/signal, `Finished` at the backend's terminal publication immediately before `Job::finished`, or `Detached` if the job is destroyed without an observed completion. `cancelled`/`cancellationRequested` describes a cancellation request, not terminality. Cancelling neither stops the timer nor completes the operation.

`Fm::Job` provides no start signal separate from `preparedToRun`; the observer's caller must call `markStarted()` immediately before `runAsync()`. Completion publishes the counters and the real cancellation request in `FileOperationJob::Completion`, with a mutex and an independent shared lifetime, before emitting `finished`. The controller keeps only a `shared_ptr<const Completion>`; all connections from the backend to the controller are queued. No worker callback captures/accesses the controller, its clock or a `QPointer` of the job. Thus a `finished` handler registered earlier by the owner can destroy the dialog/controller without racing over a counters capture. UI, local states and timer live exclusively on the controller's thread; the immutable terminal snapshot takes precedence over any local state and over the later destruction of the job. Destroying the observer neither destroys nor cancels the job. Concurrent use requires respecting the controller's thread affinity and the owner remains responsible for keeping the job alive until its terminal signal.

## Tests/evidence

The test uses a real `FileOperation` and verifies the opt-in factory, a conflict with a `SKIP` answer, an invalid-destination error through `BlockingQueuedConnection`, preservation of the destination content, a real 2 GiB copy/hash, cancellation during a copy, idle/preparing/running/cancelling/finished states, the final snapshot and early destruction of the job/observer. A missing-source error did not produce the error flow in this libfm-qt; the test uses a destination that is a regular file, not a directory. A permission test was omitted so as not to depend on non-root execution or on variable host permissions.

## Bounded cooperative pause

`Job::pause()`/`resume()` now have an implementation for a bounded path: `FileTransferJob::Mode::COPY` of exactly one native regular file to a native destination, using the progress callback of `g_file_copy()`. At each callback, the engine reaches a cooperative checkpoint and waits on its own condition variable, without holding the mutex of the progress counters. `pause()` only acknowledges the request; the controller goes from `Pausing` to `Paused` only after the callback acknowledges the checkpoint. `resume()` releases the wait. Cancelling wakes the condition variable and lets GIO finish the cancelled operation; repeated requests and requests after `Finished` are no-ops.

Update (w45, patch `0008-copy-in-blocks`): for a local file on the SAME filesystem, GIO 2.80's `g_file_copy()` made a single `copy_file_range` and a single callback, at the end; so the checkpoint (and per-byte progress) only happened at the end of the file. That case is now copied by the job itself in 8 MiB blocks, with the same checkpoint (`waitWhilePaused()`) and the cancellation checked BEFORE each block and the progress updated after each one: Pause/Cancel act in the middle of the file and the bar advances per byte (`docs/fidelity/copy-progress-same-filesystem.md`). Other filesystems stay on `g_file_copy()` (callback per MiB).

`supportsPause()` returns false for MOVE/LINK, multiple sources, directories, non-native paths, remote providers and jobs that are not a `FileTransferJob`. General support for GIO is not announced: callback, frequency and latency remain dependent on the provider; the contract measured here is only for a local regular file copied via `g_file_copy()`. A request is not a confirmation: consumers must wait for the `paused` snapshot/`Paused` state. The new marker `LIBFM_QT_COOPERATIVE_COPY_PAUSE_API` identifies the overlay API; rebuilding the application and consumers against the private prefix is mandatory because of the ABI change.

The integration test uses a materialised local 2 GiB fixture: it requests a pause before the job starts, waits for the checkpoint confirmation, confirms that the destination already contains bytes but has not yet reached the final size, verifies a stable size for at least 350 ms and responsive event-loop ticks, resumes and compares the SHA-256 of source/destination. Additional tests cancel while paused, verify one notification per internal/external cancellation, a false capability for LINK, and no-op pause/resume after completion. The complete 2 GiB copy and the pointer-based error path also run against the real overlay library without an artificial `qRegisterMetaType` in the tests.


## Concurrency fix S1/L1/L2/L3

The existing patch `0002` now includes `core/jobpausegate_p.h` (an internal helper,
no application debug API), `FileOperationJob::Completion`,
`completion()` and the protected hook `Job::publishCompletion(bool)`.
`Job::requestCancellation()` returns whether the request won the terminal cut;
the `cancel()` slot keeps its signature and forwards to that method.
`LIBFM_QT_COOPERATIVE_COPY_PAUSE_API` goes to 2. There is a layout/vtable change:
rebuild the private library, the application and all tests/consumers.
Do not mix new headers and the old `.so`.

Terminal publication and the backend controls use the same mutex as the pause.
The predicate uses a cancellation flag protected by that mutex, not an external
read of a GCancellable that could change/notify in the gap between
predicate and wait. Both `Job::cancel()` and the GCancellable callback
publish through that path. `g_cancellable_cancel()` and the `cancelled` signal
stay outside the lock: the GLib callback is synchronous and re-acquires the mutex.
The terminal cut seals the controls and publishes the snapshot before any
`finished` handler. Requests accepted before the cut remain recorded,
even if the GUI signal is only dispatched afterwards; later requests do not
reopen the job. `cancellationRequested` and the `cancelled` alias remain a
request, not a statement of success/failure/cancellation as an outcome.
Pause/ACK are false in the terminal snapshot. Finished and Detached are terminal
for the public interface; the controller stays borrowed and neither cancels
nor destroys the active job when it is destroyed.

Regressions run in this fix:

- Cancellation on the worker and direct GCancellable, with a join before any GUI
  dispatch: the terminal snapshot already contains the request and the later notification
  is unique. The original test failed on the flag (RED).
- A finished handler connected before the observer blocks on a barrier;
  the GUI queries counters/Finished, tries controls and destroys the observer before
  releasing the worker. The original test returned Preparing (RED).
- The same private primitive used by Job blocks in the gap between a false
  predicate and the wait. The canceller is started there; the variant without a mutex
  finishes the notification before the wait and loses the wake (RED). The test rescues blocked
  threads with resume; the fixed version wakes up without that rescue.
  The 200 ms/2 s deadlines are observation/failure limits, not sleeps
  used to produce the window. A direct GCancellable was also exercised
  in the real paused-copy test.
- Backend controls after publication cannot reopen the pause nor
  cancel an already finished job (RED: pause was accepted).

Local logs of the fix worktree: `.state/logs/red-cancel.log`,
`green-cancel.log`, `red-publication.log`, `green-publication.log`,
`red-wake.log`, `green-wake.log`, `red-terminal.log`, `green-terminal.log`
and `full-suite-final.log`. The last full run returned 23 passed,
0 failed, 0 skipped, including the materialised 2 GiB copy, pause/ACK,
destination stability, event loop, resume/hash, cancellation, error and SKIP.
SHA-256 of the 2 GiB source/destination:
`52cc8d15b836b3d498ad36d61a06e71ab0bd8118c22d43cef8db6419f2fff6bd`.
The first full run had one timeout of the visual ACK of 4 GiB
(5,200 ms versus a limit of 5,000 ms); it was preserved in `full-suite.log`.
The same test, without changing the timeout/assertions, passed in isolation and in the
final full run. propagateSizeHints warnings come from the offscreen plugin.

ASAN/TSAN was not run. Barriers cover the described orders, not a
proof by enumeration of all schedules; it is not claimed that
timed tests prove the universal absence of a race. Lifetime safety
also rests on the removal of every worker callback that accessed the observer.
Independent review and integration remain the parent's responsibility.

### Reproduction and integration

All the directories below belong to the worktree's `.state/`; the SDK is
read-only. There is no new patch to wire in: apply 0001 and the updated 0002,
in that order, to the pin `4294f29ed314388f1f6d051ae0128320354e417a`.
0002 also now modifies `core/fileoperationjob.h/.cpp`; the integrator
responsible for the guards must add those two files to the upstream hash
verification. No script/guard/CMake was modified in this fix.

With the environment of `/home/pedro/win11-explorer-qt/.deps/env.sh` loaded,
the library was configured in `.state/libfm-overlay-build`, installed in
`.state/libfm-overlay-prefix` and the tests configured with:

```sh
cmake -S tests/transfer -B .state/transfer-overlay-build \
  -Dfm-qt6_DIR="$PWD/.state/libfm-overlay-prefix/share/cmake/fm-qt6" \
  -DCMAKE_PREFIX_PATH="$PWD/.state/libfm-overlay-prefix;$SDK_PREFIX;$QT_ROOT" \
  -DLIBFMQT_SOURCE_DIR="$PWD/.state/overlay-source/libfm-qt/src" \
  -DLIBFMQT_INCLUDE_DIR="$PWD/.state/libfm-overlay-prefix/include/libfm-qt6"
cmake --build .state/libfm-overlay-build --parallel 2
cmake --install .state/libfm-overlay-build
cmake --build .state/transfer-overlay-build --parallel 2
LD_LIBRARY_PATH="$PWD/.state/libfm-overlay-prefix/lib:$LD_LIBRARY_PATH" \
 QT_QPA_PLATFORM=offscreen .state/transfer-overlay-build/tst_explorertransfercontroller
```

The `ldd` of the tests resolved the `.so` inside this worktree's private prefix
(`.state/logs/ldd-tests.log`). The application/core and general tests were also
rebuilt in `.state/app-build`, pinning `fm-qt6_DIR` explicitly to
the same overlay; configure/build returned 0. The general application tests
were not run at this stage. There was no run on :0, Xephyr or the VM.
