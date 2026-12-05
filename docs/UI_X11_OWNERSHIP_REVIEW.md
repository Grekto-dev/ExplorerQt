# Limited UI/X11 ownership review

## Scope

Fixes for findings S1/L1 of the review of `c5fc28b`, restricted to the
selection harness. There is no change to the production application, painting,
the style proxy, DND, icons or the backend.

## Routing chain investigated

Qt primary sources, tag `v6.8.3`:

- `qtbase/src/gui/kernel/qguiapplication.cpp`,
  `QGuiApplicationPrivate::createPlatformIntegration()`: reads `QT_QPA_PLATFORM`,
  lets `-platform`/`--platform` override it and processes the plugin path.
- `qtbase/src/plugins/platforms/xcb/qxcbintegration.cpp`,
  `QXcbIntegration::QXcbIntegration()`: processes `-display`/`--display` and
  passes the explicit target to `QXcbConnection`.
- `qtbase/src/plugins/platforms/xcb/qxcbconnection_basic.cpp`,
  `QXcbBasicConnection::QXcbBasicConnection()`: opens the explicit target or,
  in its absence, `DISPLAY`; with `xcb_xlib`, XCB shares that `Display`.
- The installed SDK exposes `QNativeInterface::QX11Application::display()` in
  `QtGui/qguiapplication_platform.h`.

The old check of a separate Xlib connection did not bind the Qt route.
The minimal solution is to fail before the constructor when the XTEST mode
contains any display/platform/plugin-path override or when
`QT_QPA_PLATFORM` is not exactly `xcb`. We do not remove arguments from `argv`.
After the constructor, before `app.init()`, we require a non-null Qt `Display`
and check its own socket against the identity of the reserved Xephyr.
There is no fallback to a new connection when the native interface is absent.
The non-XTEST modes keep accepting the offscreen platform of the tests.

The runner's negative case now picks `:2`, or `:3` if the legitimate target is `:2`,
and checks the distinction before starting the subprocess. These numbers are
only strings for rejection: the negative case does not open any of these targets.

## Coverage and local evidence

Ignored artifacts in `.state/authorized-ui/`:

- `routing-red/`: the child with `-platform offscreen` completed the case (exit 0),
  when it should have been rejected (exit 2).
- `mismatch-red/`: with its own Xephyr on `:19`, the distinction assertion failed
  before starting the subprocess; the defect was not reproduced by starting another WM.
- `routing-green/`, `native-19/`, `native-2/`: rejection and native flows.
- `ctest.log`: full configured suite, including earlier regressions.
- `ldd.log`: Qt 6.8.3 from the SDK and libfm-qt from the private overlay of this worktree.
- `mutations/`, `mutation-routing/`, `mutation-fixed-target/`: compiled copies
  with the pre-Qt guard removed and with a return to the fixed target; both tests go RED.
- `qt-peer-fault.c`, `actual-qt-peer-rejected/`, `mutant-separate-accepts/`:
  a local interposition forges only the PID returned by SO_PEERCRED for the Qt
  socket. The fixed version rejects before QtTest; the mutant that queries
  a new Xlib connection accepts. All real connections remain on the
  dedicated Xephyr, with no input injected in this counter-proof.

`qtRoutingGuardDoesNotConsumeQtTestArguments` exercises the pure policy without opening
connections: short/long options, separated/`=` values, truncated arguments,
missing/empty/fallback/parameterized platform and QtTest arguments. The native
case checks rejection by subprocess and runs a named case with a JUnit
report. `test_selection_wrapper.py` checks the absence of Popen, case
execution, Xlib opening and XTEST in the negative case, including with the legitimate target `:19`.
The earlier native checks for selection, DND and cleanup remain in place.

## Limits

The policy is deliberately conservative: in XTEST mode, overrides are
rejected even when they repeat the approved target. It is not a sandbox against
malicious code with the same UID nor against tampered plugins/SDK. The native
integration depends on the X11 interface of the Qt in use; its absence results in rejection.
The credentials counter-proof and the mutant binaries are local evidence,
not new CTest targets. There was no VM, backend integration or new Windows
parity study in this round. Historical baselines must not be normalized.

## Contract C: environment and early termination (2026-11-13)

The `selection-wrapper-safety` suite does not require `TMPDIR`: each test allocates
an exclusive workspace under `.state/selection-wrapper-tests` of the worktree itself,
removed through `TemporaryDirectory`/`addCleanup`. CTest does not need to inherit
Hermes variables. For the common reservation, the runner uses the inherited `TMPDIR` or,
if absent, `.state/selection-x11-scratch` next to the source; only then does it create the
run's private `TMPDIR` in `<artifacts>/tmp`. `TEMP`/`TMP` are not
interpreted as the common reservation. Runners that share a display must
share the same reservation base; this is not a global reservation across independent
bases nor a sandbox against processes of the same UID.

The identity of an already dead Xephyr can fail because of a zombie (`Dead process`) or
because of a missing `/proc`. The local helper `server_identity` consults `Popen.poll()`
only when classifying this failure: if the death is confirmed, it uses the same
diagnostic `Xephyr exited before opening <display>` as the boundary after the
identity. If the child is still alive, it preserves the identity error.
Nothing in this classification authorizes a connection or relaxes PID/starttime, socket
peer, ancestry, Qt route or QtTest arguments.

The deterministic regression uses Python children without X11, controlled at the
`Popen`/identity seam: exit 7 observed with `waitid(WNOWAIT)` leaves a real zombie;
`wait()` forces the reaped variant; another child is terminated after obtaining the
identity; a sentinel error with a live child is the counter-proof. There is no fake
server, no race repeated until it passes and no connection to the personal desktop. The four
boundaries are crossed with `TMPDIR` present/absent, always with `TEMP`/`TMP`
in an authorized scratch. Each row requires exit 2, a specific diagnostic, zero
WM/session/Xlib openings/input, a reaped child and a lock that can be acquired again.
The XDG/tmp directories and `xephyr.log` are permitted persistent evidence;
`ownership.json`, `wm.log` and the session result must not exist in these
negative cases. The temporary workspaces of each row are removed; lock files
in the stable scratch remain intentionally, without changing inode.

Evidence from this round in `.state/infra-contract/ui/` (ignored by Git):

- RED without `TMPDIR`: six `KeyError` in seven tests; GREEN after an explicit base.
- Deterministic RED: four exact diagnostic failures, two per boundary
  before the identity; GREEN across the matrix of eight combinations. The
  live-child counter-proof preserves the sentinel error. The raw-identity mutant produces
  four failures; the mutant that ignores the target produces three, with no X11 side effects.
- Wrapper run twice in each environment and wrapper CTest in both;
  CTest UI/baseline/wrapper, plus a target build with two jobs and the
  physical loader of the private overlay checked.
- Dedicated Xephyr `:24`: ownership, routing, cleanup, selection, file
  gestures, alpha compositing, proxy lifetime and DND policy; `:19` and `:2`:
  ownership, routing and cleanup. Live proofs of PID/starttime/parent and
  `SO_PEERCRED`, followed by confirmation of reap/free socket. One driver at a
  time. No input on `:0`/`:1`; the inherited display only hosts the Xephyr.

The structured result records the logs, limits and SHAs. The round does not run
heavy transfers nor widen the scope to backend/build guards/VM. The specific
before/after snapshot must be compared separately from the historical
baseline; differences already present in the latter are neither erased nor fixed.
