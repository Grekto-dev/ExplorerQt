# Reliability of the real visual pause test

Scope: `liveOperationPauseButtonWaitsForBackendAck`, on snapshot
`648cc3ec3c75dd7e7869298e1290475f267f51d7`. No change to the controller,
the dialog, the libfm-qt engine, or the overlay patches.

## Reproduction and causality

The integrator's full suite failed with 22 passes and one failure: the `QTRY`
on the `Retomar` (Resume) caption had a 5,000 ms limit; Qt reported that 8,300 ms
would have been enough. The independent 2 GiB copy with SHA-256 passed in
5,469 ms (5.469 seconds), not in 5 ms. Log: `.state/parent-transfer-337.txt`.

Two fresh processes ran only the target test, with no automatic retry:

- `.state/pause-qa-target-1.log`: with the original limit kept, the request was
  observed at 1,062 ms, with 116,129,792 bytes at the destination and ACK false. At
  the 16,033 ms sample, there was still a request without ACK, `Pausando…`
  (Pausing…), published progress at zero, and 1,069,285,376 bytes at the destination.
  The test failed. The GUI's periodic events kept being processed. So the ACK
  was missing in the backend; it was not just a delayed caption.
- `.state/pause-qa-target-2.log`: a purely diagnostic run with a larger
  window to observe the checkpoint, not an accepted fix. Request
  at 996 ms; ACK/caption at 2,168 ms, with 2,147,479,552 bytes at the destination.
  `.state/pause-qa-syscalls-2.log`, collected with `strace -f -ttt -T`, showed
  `FICLONE` refused (`EOPNOTSUPP`) and `copy_file_range` requesting the 4 GiB,
  returning 2,147,479,552 bytes after 2.045780 s. After resuming, another call
  of that size took 8.229534 s. These times vary between runs.

The implementation read was that of the overlay actually loaded:
`FileTransferJob::copyRegularFile()` calls `g_file_copy()`;
`gfileCopyProgressCallback()` calls `waitWhilePaused()` BEFORE publishing
progress. `JobPauseGate::wait()` is what publishes the ACK. Therefore, the size on the
filesystem can grow while the published progress stays at zero and the
request is still waiting for the next callback. The synchronous call in
progress is not interrupted by this cooperative request. The syscall trace confirms
this copy path; the red run was not traced with strace, so its specific
syscall and exact duration were not measured.

The normal dialog is created by a 1 s timer (`SHOW_DLG_DELAY`), after the
operation starts. Waiting for that timer and only then requesting the pause added
another race: on fast storage the copy could finish before the
dialog was created/clicked. This investigation did not identify a state bug
that would justify changing production code. Scheduler, cache, and disk may affect the
timings, but their individual contributions were not isolated. There is
concurrent I/O from other jobs/VM; this is not an isolated benchmark.

## Fixture and contract of the fixed test

The fixture still materializes 4 GiB and runs `Fm::FileOperation::Copy`, the
`FileTransferJob`, the dialog, and the real clicks. A test connection to the
`preparedToRun` signal, after the normal blocking handler of `FileOperation`,
holds the worker until the normal timer creates the dialog and the click requests a pause.
This rendezvous has a 15 s watchdog and neither publishes an ACK nor copies bytes.

With the worker held, the test requires a real request, ACK false, `Pausing` state,
the `Pausando…` caption disabled, and GUI event dispatch without offering
`Retomar`. Only then does it release the worker. The pause must be confirmed by the
real GIO checkpoint, have `0 < bytes at the destination < 4 GiB`, and enable
`Retomar`. Stability is sampled roughly every 10 ms for
at least 300 ms, with ACK still true and at least five ticks of the 25 ms
GUI timer. Resuming must withdraw the request and finish the 4 GiB copy.
The independent proof `reportsRealTwoGiBCopyProgressAndIntegrity` remains
unchanged: materialization, progress, pause, resume, and source/destination SHA-256.

Explicit change to the test contract: the uncontracted 5 s ACK SLA is removed.
ACK and completion share ONE finite I/O budget of 180 s,
inherited from the budget the test already granted to completion, without restarting it on
resume. `qWaitFor` observes the events/states and fails at the limit, without the
implicit second window of `QTRY`. This budget is an operational safeguard of the
heavy test, not a guarantee of product pause latency nor proof
that every disk will respond within 180 s. The external timeout of the runner/CTest
still applies and may end the run earlier on excessively slow machines.

`PAUSE_TRACE` records the monotonic clock, phase, real controller state,
job request/ACK, progress, bytes at the destination, GUI ticks, and caption. The
`ack_latency_ms` metric includes the 75 ms of deliberate no-ACK observation in the
rendezvous; `checkpoint_wait_ms` starts when the worker is released. Do not measure
product latency with these numbers as if the fixture did not interfere.
Cleanup restores the factory and releases/cancels the worker even on failure; if
the cancellation also exceeds its limit, it preserves and identifies the still-active
fixture instead of removing files from under the worker.

There is no promise of instant pause, syscall preemption, coverage
of all filesystems, or timing parity with Windows. A filesystem
that completes the 4 GiB in a single operation/reflink does not satisfy the
partial-pause precondition of this fixture and must fail explicitly, not become a skip
or accept a pause after the complete copy.

## Environment and logs

Incremental build: `.state/transfer-overlay-build`, at most two jobs.
Read-only SDK: `/home/pedro/win11-explorer-qt/.deps/env.sh`.
`LD_LIBRARY_PATH` puts `.state/libfm-overlay-prefix/lib` before the SDK;
`.state/pause-qa-ldd.txt` confirms that `libfm-qt6.so.17` resolves to the private
prefix of this worktree. `QT_QPA_PLATFORM=offscreen`, scratch TMPDIR, and a private
XDG runtime; no VM, personal display, or system installation.

The first build hit an absolute CMake path removed from the uv
cache; regenerating the same build with the CMake resolved by the SDK fixed the
infrastructure. It was not a test failure. The diagnostic build log was
replaced by the successful incremental build; the original failure remains
in the session's tool result.
The free space observed before the fixtures was 56 GiB and, after the two
diagnostic processes, 58 GiB. `QTemporaryDir` removes the normal fixtures.
The failure and diagnostic logs are preserved in `.state/`, outside Git.

## Final validation, no retry

The final build passed with `QT_NO_CAST_FROM_ASCII`, `QT_NO_CAST_TO_ASCII`, and
`QT_USE_QSTRINGBUILDER`, with at most two jobs and no compiler warnings.
Logs: `.state/pause-qa-configure-final.log`, `.state/pause-qa-build-final.log`.
The overlay resolution was verified again before running, in
`.state/pause-qa-ldd-final.txt`.

After the fix, the full binary was run ONCE, directly, with an
external limit of 360 s. CTest and the full suite were not re-run
until a green result. Result in `.state/pause-qa-full-final.log`: **23 passed,
0 failed, 0 skipped**, 44,831 ms. The count of PASS lines was reconciled
programmatically with the Qt total. There are four known warnings from the offscreen
plugin about `propagateSizeHints`; this was not a run free of GUI warnings.

The fixed version passed in that full run:

- Request without ACK and `Pausando…`: 965 ms after the operation started, worker held.
- ACK/`Retomar`: 2,790 ms; `ack_latency_ms=1825`, including the fixture's
  deliberate wait; `checkpoint_wait_ms=1749`, after releasing the worker.
- Paused destination: 2,147,479,552 bytes, strictly between zero and 4 GiB.
- Sampled stability: 303 ms; 11 GUI ticks during the pause.
- Destination completed after resuming: 4,294,967,296 bytes, in 11,747 ms since the
  start of the operation (does not include materializing the source).
- Independent 2 GiB test: 1,716 ms of operation; source and destination SHA-256
  equal to `52cc8d15b836b3d498ad36d61a06e71ab0bd8118c22d43cef8db6419f2fff6bd`.

There were only three runs of the 4 GiB fixture: two isolated diagnostic ones
(one red) and the final run inside the full suite. No additional repetition
of the fixed target was made so as not to exceed that budget;
no statistical flake-free rate is claimed. When finished, there were no
`tst_explorertransfercontroller-*` directories left in the scratch TMPDIR.
The free space observed at the end was 54 GiB; other jobs keep
using the disk and that difference was not attributed to this fixture.
