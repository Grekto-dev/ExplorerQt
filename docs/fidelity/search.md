# Search of the address-row box: this folder and every sub-folder, by name and by the text of documents

Status: p12 (0.3.x). Code: `pcmanfm/explorersearch.{h,cpp}` (engine, QtCore only), `pcmanfm/explorersearchmodel.{h,cpp}` (results model,
per-tab session, idle refresh), `TabPage::setSearchText`, `ExplorerFolderProxy` (search mode). Tests: `tests/search`
(`explorer-search-engine`, `explorer-search-ui`).

## What it was before

The "Search in <folder>" box filtered the items of the current folder by name (substring, case-insensitive, accents significant), nothing
recursive. A recursive search existed only as libfm's separate "Find Files" dialog (Ctrl+F, `search://`): name/content by regular expression,
results in arrival order, plain-text content only.

## What it does now

In a **local folder** the box searches the folder and **every sub-folder**, by **name** and by the **text inside documents**, and shows the
results instead of the folder's items while the box is not empty. On This PC, Home, the Recycle Bin and network locations (`trash:`,
`sftp:`, `smb:`, `search:`, `menu:`...) the box keeps filtering the shown items by name, as before.

* **When**: 300 ms after the last key (Explorer's pause). A new key cancels the running search at once; Esc, an empty box, another folder or
  closing the tab end it. F5 runs it again.
* **Matching**: case and accents are ignored (NFD, combining marks dropped, Unicode case folding; `ß` = `ss`); punctuation separates words
  (`relatório_anual-2024.pdf` = "relatorio anual 2024 pdf"); several words must **all** be found (AND, like Explorer), in the name or in the
  text.
* **Results**: streamed (they appear while the search runs), with the status bar saying `Searching… N items`, then `N items`, or
  **No items match your search.** (the file dialog's string) both in the status bar and over the empty list.
* **Columns**: the folder's Details columns plus **Folder** (`Pasta`), written `<folder name> (<path of its parent>)` as Explorer writes it
  (`Trabalho (/home/ana/Documentos)`: the useful part survives a narrow column; the format is from memory of Explorer, not measured on the VM),
  in the column the Recycle Bin uses for "Original Location". The default order is the relevance below; a click on any column sorts by it (folders first, as in a folder);
  that click is NOT remembered as the folder's sort. Open, drag, copy, cut, rename, delete and the details pane work as in a folder (the
  results are ordinary `Fm::FileInfo` rows). The context menu of one result has **Open file location**: the SAME window goes to the item's
  folder (the search ends) and selects it, as Explorer does (libfm's "show in new window" of `search://` opened another window).
* **Hidden items** are found, and hidden folders entered, only when the view shows hidden items (Explorer's rule).

## Relevance (best first)

| Tier | What | Example for `relatorio` |
|---|---|---|
| 0 | **Exact name**, with or without the extension (folders and files) | `Relatório.pdf`, `relatorio` (folder) |
| 1 | Folder whose name **starts** with the query | `Relatorios antigos` |
| 2 | Folder whose name has the query as **whole word(s)** | `Meu relatorio` |
| 3 | Folder whose name **contains** every word | `meus relatorios` |
| 4 | File whose name **starts** with the query | `relatorio-final.odt` |
| 5 | File, query as **whole word(s)** | `meu_relatorio.txt` |
| 6 | File, name **contains** every word | `xrelatorio2.txt` |
| 7 | **Text**: the query as whole word(s), in that order (the phrase) | a `.txt` saying "o relatório de março" |
| 8 | **Text**: every word within 80 characters of each other | "contrato de aluguel" for `contrato aluguel` |
| 9 | **Text**: every word somewhere (some may be in the name) | |

Inside a tier: **nearer the searched folder first** (depth), then **the order in which the search found them** (folder by folder). The
coordinator's proposal had "newest first" as the last rule; it was dropped after measuring it: with a date tie-break every late result went to
a random place in the list, so each batch was inserted at hundreds of places of Qt's sorted proxy (100 000 results: GUI thread 3x busier
and stalls of 250 ms on one core). With the arrival order a batch goes to the end of a few (tier, depth) blocks and a row already shown never
moves, which also keeps the user's selection and scroll position still while results arrive. Sorting by "Date modified" is one click away.

This follows the owner's request ("exact name first, then folders, then the content of the texts"). Explorer's own ranking is not documented
and was **not measured** on the reference VM (see "Explorer" below).

## Where it looks, and what it never does

* One **name thread** walks the tree with `openat`/`fdopendir`/`readdir` (`d_type`; `fstatat(AT_SYMLINK_NOFOLLOW)` only when the type is
  unknown): it **never follows a symbolic link**, **never enters another file system** (the mount points below the searched folder are known
  from `/proc/self/mountinfo` and are not even opened; every folder's `st_dev` is checked too), skips unreadable folders, and checks a cancel
  flag at every entry. nice 10, best-effort I/O at its lowest level (the user waits for names).
* One **content thread** reads the documents the name thread queued, **one file at a time** (so at most one external extractor process),
  nice 19 and the idle I/O class (the extractor inherits both). Decision: one content thread even on big machines; the name thread already
  runs beside it, and a second extractor would compete with the user's own work on the machines the owner cares about.
* A search whose folder is on a **remote or FUSE** file system (CIFS/SMB, NFS, sshfs, rclone `/mnt/google-drive`, gvfs-fuse...) searches
  **names only** (checked from the mount table on the GUI side and with `fstatfs` in the engine; fuseblk disks such as ntfs-3g are local).
  The text of a remote file is never read: it would download it. Pseudo file systems (`/proc`, `/sys`...) keep the name filter.
* No index, no daemon, no file monitor, nothing when the app is closed. At rest (no search) there is no search thread and no timer.

## Text extraction

| Kind | How | Limits |
|---|---|---|
| Plain text (`.txt .md .csv .json .xml .html .py .c ...`, ~80 suffixes), files without a suffix or with an unknown one | read directly; UTF-8 (BOM or valid), UTF-16 (BOM), otherwise Windows-1252; a file with NUL bytes in its first 8 KiB is binary and skipped; HTML/XML/SVG lose their tags (and `<script>`/`<style>`) | first 4 MiB; unknown suffixes only below 8 MiB |
| PDF | `pdftotext -q -l 200 -enc UTF-8 <file> -` (poppler-utils) through `posix_spawn`, argv only, no shell, stdin/stderr `/dev/null` | 256 MiB file, 200 pages, 4 MiB of text, **5 s** per file (then killed); a cancel kills it at once |
| `.docx .docm .dotx .xlsx .xlsm .pptx .pptm .odt .ods .odp .odg .ott .epub` | ZIP read with Qt's own `QZipReader` (private QtCore API, already shipped with Qt; no new dependency): `word/document.xml` (+ footnotes), `xl/sharedStrings.xml`, `ppt/slides/slide*.xml`, `content.xml`, the `.xhtml` of an EPUB; tags dropped (paragraph-like tags become a space, Word runs are joined) | 256 MiB file, 32 MiB per XML part, 4 MiB of text |
| RTF | own parser: control words and `{\*...}`/font/colour/style/info/picture groups dropped, `\'hh` (Windows-1252), `\uN` | 4 MiB |
| Pictures, audio, video, archives, executables, old binary Office (`.doc .xls .ppt`) | not read (by suffix) | |

**pdftotext is optional**: the package recommends `poppler-utils`; without it PDFs are found by name only, and when a search met PDFs it
could not read, the status bar says so once at the end: `N items  —  Content of PDFs not searched: install poppler-utils`.
A FIFO, a device or a socket is never opened (`O_NONBLOCK` + a regular-file check).

## Between searches: the middle ground between an index and searching every time

The owner asked for something between a permanent index and a search from scratch, without a daemon, without recursive inotify and with
nothing running while the app is closed.

1. **Text cache** (`Folder Options > Search > Keep the text of documents for faster searches`, on by default; maximum size, 256 MB by
   default; `Clear`). The folded text of every PDF/Office/OpenDocument/EPUB/RTF document read by a search is kept in
   `$XDG_CACHE_HOME/explorerqt/search/` (folder 0700, entries 0600; the folder is refused when it is a link or not the user's), one entry per
   document named by (device, inode), with (size, mtime ns) in its header: a document that changed (size, mtime or inode) misses, is read
   again and its old entry is replaced. `qCompress`ed UTF-8, written to a temporary name and renamed (atomic); a damaged entry is a miss and
   is deleted. Least recently used entries go first when the folder passes the limit (a hit touches the entry's mtime). Unticking the
   option and applying deletes the cache (only its own `*.txz` / `.tmp-*` regular files, never through a link, on a low-priority thread),
   then the `search` folder itself when that left it empty (`rmdir`: a file that is not ours keeps the folder, and the parent
   `explorerqt` folder is never touched); the same for the **Clear** button. The next stored document creates the folder again.
   **Plain text is not cached** (decision by measurement: reading a small text file costs about what a cache hit costs, and the cache would
   then hold a second copy of the user's text files).
2. **Tree snapshot** (memory only, this session, the 10 most recent searched folders, 600 000 names at most). A search remembers the folders
   it listed with their mtime. The next search of the same folder judges every remembered name AT ONCE (the first results come from memory),
   then checks every folder with one `fstat`; only the folders whose mtime or inode changed are read again: new names are judged, vanished
   ones are reported gone and leave the list, a renamed file is one of each, a new sub-folder is walked. Not polling: it happens only when the
   user searches. Not kept on disk (decision: a disk copy would have to be revalidated the same way and is not needed inside a session).
3. **Idle refresh** (`Update searched folders in the background when the computer is idle`, **off** by default). With it on and the app
   open, after 5 minutes without keyboard/mouse input and with no search running, the folders searched recently (the snapshots above) are
   revalidated and the documents that are new or changed there are read into the text cache, one file at a time, nice 19 / idle I/O. The
   first input event cancels it at once. It never walks anything the user did not search. With the option off nothing is installed (no
   event filter, no timer).

## Measurements

Debug build, everything pinned to ONE core (`taskset -c 5`), warm page cache (the fixture is written just before; cold cache cannot be
produced without root), machine shared with other agents (load average 8-20 during the runs: wall times are noisy, CPU times less so).
Fixture: 100 000 files in 5 000 folders (`tests/search` `benchmark` slot, `SEARCH_BENCH=<dir>`): 2 000 `.txt` (2 KiB), 200 `.pdf`, 200
`.docx`, the rest empty `.jpg`.

Engine (`tst_searchengine benchmark`, process CPU, children = pdftotext):

| Scenario | First result | Complete | CPU app | CPU pdftotext | Read / cache hits |
|---|---|---|---|---|---|
| names only, fresh walk (105 050 entries) | 36 ms | 282 ms | 282 ms | 0 | 0 / 0 |
| 1st search, names + content, no cache, no snapshot | 272 ms | 3.58 s | 623 ms | 2 719 ms | 2 400 / 0 |
| 2nd search (text cache + snapshot) | 2 ms | 322 ms | 326 ms | 0 | 2 000 txt / 400 |
| 3rd search, another word | 3 ms | 295 ms | 296 ms | 0 | 2 000 txt / 400 |
| names only, snapshot revalidated (nothing changed) | 10 ms | 143 ms | 147 ms | 0 | 0 / 0 |

Text cache after the first search: 1.6 MiB for 400 documents (4 KiB blocks dominate: the fixture's documents are tiny).

Real window (`tst_searchui benchmarkWindow`, `SEARCH_BENCH_UI=<tree>`; the box typed, 150 ms pause in the test). Before = the first version of
this lot (1 000-row batches); after = the current code:

| Query | Results | Complete | GUI thread CPU | Worst delay of a 16 ms timer (wall gap) | RSS |
|---|---|---|---|---|---|
| `img 5`, before | 39 442 | 9.5-14 s | 1.5-2.5 s | 48-63 ms | 61 -> 180 MiB |
| `img 5`, after | 39 442 | 5.6 s | 0.62 s | 27 ms | 61 -> 175 MiB |
| `img`, before | 97 600 | 9-18 s | 3.1-6.7 s | 80-144 ms | +150 MiB |
| `img`, after | 97 600 | 5.0 s | 1.01 s | 43 ms | +145 MiB |

`explorer-search-ui` `hundredThousandResultsNeverHoldTheGui` (100 000 results, process pinned to one core, 2 000 text files read meanwhile)
asserts the CPU the GUI thread spends inside one gap of the 16 ms timer (the wall gap also grows when other processes take the core):
before 47-54 ms (fails at 50 ms in one run out of two) and 2.1-2.3 s of GUI CPU; after 33-37 ms and 0.84-1.1 s.

Where the GUI time went (a sampling profile of the GUI thread, 97 600 results, one core): 57 % in `QTreeView::doItemsLayout`. Qt lays out
EVERY row again after any insertion of rows at the top level of a QTreeView, whatever the model, so the cost of streaming results is
(number of batches) x (rows shown); 59 % of that relayout was `flags()` (through `mapToSource`) and `hasChildren()` per row. The sorted proxy's
insertion was not among the costs, so replacing it with a bucket model would not have removed the stall. What was done instead:

* `ExplorerFolderProxy::flags()` answers libfm's constant flags without `mapToSource` and with `Qt::ItemNeverHasChildren` (a flat list): the
  relayout skips `hasChildren()`. This also makes the relayout of an ordinary big folder cheaper.
* Batches are sized by time, not rows: a batch takes everything that waits (up to 8 000 rows in relevance order; 1 000 when the user sorted by
  a column, whose comparisons collate text), and the next batch waits 3x the cost of the whole previous turn (insertion + relayout + paint,
  measured by a queued call that runs after them), between 100 ms and 1 s. The GUI thread is at least 3/4 free while results stream in.
* The model's path index is a hash of 64-bit path hashes: a `QHash<QByteArray>` re-hashed every path when it grew (20-40 ms at ~65 000 rows).
* Relevance order is still kept by the proxy (one integer per row, insertion by binary search): late rows land at the end of their
  (tier, depth) block, nothing shown moves. A click on a column sorts once (Qt's own sort); later rows are inserted in that order.

* At rest after a search: 0 search threads (asserted), no timer.

## Explorer (Windows 11) and where we differ

NOT MEASURED on the reference VM for this lot (no capture of the search exists in `.state/p5`, `.state/p7`, `.state/p8`): what follows is
the general behaviour of Explorer, to be confirmed by a VM round if the owner wants fidelity here.

* Explorer searches the folder and its sub-folders from the box, shows results while it searches with a green progress bar in the address
  bar, and ends with "No items match your search." Here: status bar text + the same sentence over the list; **no progress bar in the address
  bar** (not done).
* Explorer uses the Windows Search index where the folder is indexed and a slow crawl elsewhere; it shows a "Folder" column and, in Content
  view, snippets of the text. Here: no index (the cache + snapshot above instead), a "Folder" column, **no text snippets**.
* Explorer's result ranking is its own; ours is the table above.
* Explorer's search updates live when files change; ours only when the user searches again (or F5).

## Tests

`tests/search/tst_searchengine.cpp` (QtCore only, `explorer-search-engine`): folding (case, accents, `ß`, Cyrillic, punctuation), the relevance
table (15 cases), content tiers, sort key, every extractor (UTF-8, Windows-1252, UTF-16, binary, RTF, HTML, DOCX with split runs, ODT,
XLSX, PPTX, EPUB, PDF through pdftotext with a hand-made PDF: skipped with a clear message when pdftotext is missing), extractor timeout
and cancel (a fake hanging `pdftotext`), the text limit, a FIFO, the order of a real tree (exact > folders > files > text, hidden folders,
a symbolic-link loop, a name with invalid UTF-8 bytes handed over with its real bytes, AND), another file system (`/dev/shm`), a FUSE server
(`tests/live/fuse_ns.py` in `unshare -Urm`: names found, text never read), cancel of both threads <= 50 ms with their nice values (10/19),
the text cache (0700/0600, key = inode/size/mtime, corruption, LRU limit, clear never follows a link), cache hits on the second search and
re-extraction of a changed or replaced file, the snapshot revalidated (new, deleted, renamed, removed folder, new deep folder), and a
`benchmark` slot (`SEARCH_BENCH`). 15 mutations of the engine (follow links, no tiers, keep accents, cache ignores mtime, cross devices,
slow cancel, no revalidation, content at normal priority, read remote text, OR instead of AND, read binaries, no eviction, hidden always,
no text limit, no timeout): each one fails at least one test.

`tests/search/tst_searchui.cpp` (the real main window, `explorer-search-ui`): typing in the real box (nothing before the pause), the final
order and the Folder column, sort by Name, Esc ends it and the folder comes back, "No items match your search." over the list, another
folder ends it, Open file location (same window, item selected), 8 000 streamed results on a slow disk with a selection made while they
arrive kept in place and a 16 ms timer never late by more than 50 ms, a new key cancels and a later search sees a new file, Folder
Options > Search (defaults, untick + Apply deletes the cache, off writes nothing), idle refresh never runs while input arrives every 100 ms
and runs once input stops; `benchmarkWindow` (`SEARCH_BENCH_UI`) and `screenshots` (`SEARCH_SHOTS`) slots.

## Limitations

* A click on a column while 100 000 results are shown sorts them on the GUI thread (Qt's own sort with text collation), as in a folder of that
  size.
* Results of a search do not follow later file changes (a deleted result stays until the next search).
* Old binary Office formats (`.doc`, `.xls`, `.ppt`) and scanned PDFs (images) are searched by name only.
* Cancel of a ZIP document is checked between XML parts (one part of at most 32 MiB is inflated before the cancel is seen).
* A search from `/` stays on the root file system (other mounts, also a separate `/home`, are not entered): the rule that keeps network and
  removable disks out.
