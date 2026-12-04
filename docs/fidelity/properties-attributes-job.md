# Recursive "Read-only" in Properties: worker, progress and report (w17a, finding M8 of the w12 review)

Before, "Confirmar Alterações de Atributo" (Confirm Attribute Changes) → "…subpastas e arquivos" (…subfolders and files) ran a recursive `chmod` **on the GUI thread** (`QDir::entryInfoList` + `lstat` + `chmod(path)`): the
window froze on large folders, the descent crossed mount points, there was no depth limit, there was an `lstat` → `chmod(path)` window in which the
entry could become a link, and a failure midway left half of the tree changed with a warning only for the last error.

## What happens now

* **One folder/selection + "Aplicar" (Apply) + "…subpastas e arquivos"** starts `ExplorerProps::AttributeRun` (`pcmanfm/explorerattrdialog.*`): an `AttributeJob` (`QThread`,
  `pcmanfm/explorerattrjob.*`) does the work; the GUI only receives queued progress signals (at most one every 40 ms). The worker **never touches a widget**.
* **"Apenas esta pasta" (This folder only)** remains non-recursive and synchronous (one `chmod`); no worker and no progress box.
* **Progress box** (`explorerAttrProgress`, a classic light `ExplorerFramedDialog` in both themes, like "Confirmar Alterações de Atributo", window-modal over
  Properties): "Aplicando atributos" (Applying attributes), what is being done, a bar, "N de M itens" (N of M items), the current item (elided in the middle, tooltip = full text), the fixed notice
  "Se você cancelar, o que já foi alterado continua alterado: as alterações não são desfeitas." (If you cancel, what has already been changed stays changed: the changes are not undone.) and **Cancelar** (Cancel) (Esc and the X also cancel; the box only closes on the
  report). A first pass **counts** the items (indeterminate bar, "N itens encontrados" (N items found)) so the bar has a total; the count is approximate if the tree changes.
* **Report** (the same box turns into the report): "**N itens alterados, M falhas**" (N items changed, M failures), how many already had the attribute, how many symbolic links were left aside,
  how many folders were not traversed, the list (limited to `kAttrMaxListed` = 100; the counters are exact and the list says "e mais K…" (and K more…)) of the failures and of the folders not
  traversed **with the path and the reason**, and, if it was cancelled or there was a failure, the statement "…continuam alterados; as alterações não são desfeitas." (…remain changed; the changes are not undone.) (title "Operação
  cancelada" (Operation cancelled) / "Atributos aplicados com falhas" (Attributes applied with failures)). There is no rollback; the UI says so.
* After a partial report (cancellation or failure) Properties stays open and the "Somente leitura" (Read-only) box **re-reads the disk**; "OK" does not close the window nor
  run "Executar" (Run)/rename. Only a clean run continues the "Aplicar" (Apply: run, rename) and, if it was "OK", closes the window.

## Descent safety

* Descriptor, not path: each entry is opened with `openat(parent, name, O_PATH|O_NOFOLLOW)`, type/mode/device/mount-id come from `statx` **on that descriptor**, and the
  mode is changed by `chmod("/proc/self/fd/N")` (it acts on the inode the descriptor holds; `fchmod` refuses `O_PATH`). To descend, the same descriptor is reopened through
  `/proc/self/fd/N` (`O_RDONLY|O_DIRECTORY`): it is the **same inode**, not "whatever the name points to now". So an entry swapped for a link between the check and the
  change redirects nothing (test with a `chmod` that swaps the entry for a link midway).
* **A symbolic link is never followed or changed** (not even as the root): it counts under "links left aside".
* **Mounts**: a folder whose `st_dev` **or** mount-id (`STATX_MNT_ID`, which catches a *bind mount* of the same filesystem) differs from the root's **is not traversed**
  (nor changed) and goes to "folders not traversed". The root may itself be a mount point. Real test: the test executable re-executes itself under
  `unshare -Urm`, *binds* a folder from `/dev/shm` (tmpfs) and a folder from the same filesystem into the tree (without `unshare` the test is skipped).
* **Depth**: at most `kAttrMaxDepth` = 64 levels below the root; the folder at the limit is not traversed and is reported with the reason.
* Failures **do not interrupt** the run: the item that failed is listed and the rest continues. A folder that does not open (`EACCES`) = failure with the system's reason; a `chmod` that
  the filesystem accepts but does not apply (vfat, ntfs, FUSE) is detected by re-reading the mode.
* `ExplorerProps::changeMode` (permissions editor, one item) uses the same descriptor-based path (`chmodNoFollow`); `setReadOnly(path, ro, recursive, err)` still
  exists (synchronous, no progress) on top of the same engine.

## Lifecycle

`AttributeRun` is a child of `qApp`; the box is a child of the Properties window. Closing Properties midway deletes the box; `AttributeRun` notices (`destroyed`),
**cancels** the worker and, when it finishes, shows the report in a window of its own (no parent): the partial state is never left undeclared. The Properties window keeps the
`AttributeRun` in a `QPointer` and connects `finished` with itself as the context (nothing runs after it is gone). On app shutdown the destructor cancels and waits for the thread.

## Tests

`tests/attrjob/tst_attrjob.cpp` (CTest `attrjob`, `attrjob-dpr-1.5|2`, `attrjob-textfit-dpr{1,1.5,2}-font{1.2,1.5}`): links (file target, folder target, loop, dangling),
swap for a link midway through the `chmod`, real mount (`/dev/shm` + bind of the same FS), depth, permission failure (000 folder and a `chmod` that returns `EPERM`), limited list with
exact counter, worker cancellation (< 500 ms), a folder with **20 000 files** with a 10 ms `QTimer` *heartbeat* (maximum gap < 500 ms) and the report
"20101 itens alterados, 0 falhas" (20101 items changed, 0 failures), Cancel from the box, failure list, closing Properties midway (including during the count), synchronous "only this folder",
legibility ≥ 4.5:1 measured in pixels (and bar ≥ 3:1) with the app's **real** stylesheet on the owner, light and dark, and the *text fit* audit (DPR 1/1.5/2 × font 100/120/150 %).
`tst_i18n` also sweeps the progress box and the report in en_US/en_GB with the real `.qm` files.
