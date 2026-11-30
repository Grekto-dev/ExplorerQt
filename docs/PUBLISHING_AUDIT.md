# Publishing audit (before the first public push)

Audit of the repository at the 0.1.0 publication candidate. Scope: the complete history of every ref (`git log --all`, 2,570 commits, 184 branches, local and remote-tracking, and 33 tags) plus the tracked files. Tools: `git grep`, `git log -S/-G`, `git rev-list --objects | git cat-file --batch-check`, `file`, and manual inspection of images. `gitleaks` and `trufflehog` are not installed, so secret patterns were checked with `grep -E` equivalents (see "Secrets").

This is a technical inventory for the owner, **not legal advice**.

## Summary

| Area | Result | Decision |
|---|---|---|
| Secrets (tokens, keys, passwords, credentials in URLs) | none found in HEAD or history | publish |
| Author e-mail of the project's own commits | a personal mailbox (class: private, not a `noreply` address) appears in author and committer fields | owner decision (see below) |
| Local paths and machine names | the author's home path appears in 24 tracked files and 62 commits; no host name | keep (development notes); optional clean-up |
| Large blobs | none above 5 MB (largest blob: 320 KB, a translation catalogue); bare clone 25 MB | publish |
| Microsoft binaries | no `.ico`, `.cur`, `.dll`, `.exe` or Segoe/imageres/shell32 file ever tracked; only the Selawik TTFs (SIL OFL 1.1) and Fluent SVGs (MIT) | publish |
| Screenshots with the real Windows UI | 22 side-by-side comparison PNGs (2.1 MB) in `docs/fidelity/` | owner decision (see below) |
| Names of other file managers | none in tracked files; 2 upstream commit messages mention some | keep (upstream history) |
| Licenses | consistent (details below) | publish, with the risks listed |

## History

- **Author identity.** Of the commit authors, 763 commits use the identity `Grekto`; a few auxiliary identities (a local placeholder address, a `noreply.local` address, one GitHub `noreply` address) and 3 commits by the tool account `Hermes Agent` (GitHub `noreply` address) also exist. The address used by `Grekto` for both author and committer is a **personal mailbox at a public mail provider that contains the owner's name**, i.e. private data, not a `noreply` address. Upstream authors' addresses are those they published upstream (PCManFM-Qt) and stay as they are. Consequences: (1) after the push the address is public in the history; (2) if the GitHub account has "Keep my email addresses private" with "Block command line pushes that expose my email" enabled, the push is rejected. Options: accept it; or, **before the first push**, rewrite only the project's own commits with a mailmap (`git filter-repo --mailmap`) to the account's `users.noreply.github.com` address. Upstream commits come first in the history, so their hashes do not change and attribution is preserved. Rewriting is **not** recommended unless the owner wants the address hidden.
- **Local paths.** The author's home path (`/home/<user>`) is present in 24 tracked files: development notes (`docs/TESTING_BY_HAND.md`, `docs/TRANSFER_PAUSE_TEST_RELIABILITY.md`, `docs/fidelity/*.md`), measurement scripts (`tools/perf/`, `tools/fidelity/`, `scripts/fidelity/reference/`) and tests (fixtures and a naming guard). It reveals the Linux user name only; no host name (`hostname` was searched in the whole history: no hit). It is harmless and kept; the public files (README, CHANGELOG, CONTRIBUTING, SECURITY, release notes, INSTALL, ARCHITECTURE) contain none, which `tests/test_public_docs.py` enforces.
- **Secrets.** Patterns searched in HEAD and in every commit (`git log --all -G`): AWS access keys, GitHub tokens (`ghp_`, `gho_`, `github_pat_`), Slack tokens, Google API keys, `sk-` keys, PEM/SSH private keys, JWTs, `Authorization:` headers, credentials embedded in URLs, `password=`/`token=`/`api_key=` assignments, and file names (`.env`, `id_rsa`, `*.pem`, `*.p12`, `*.key`, `.netrc`, `.npmrc`, `.pypirc`, `credentials*`). No hit. The only private-network address is a documentation example of a virtual-machine bridge.
- **Large blobs.** No blob above 5 MB in any commit. The top blobs are `pcmanfm/translations/pcmanfm-qt_en.ts` and `_en_GB.ts` (about 320 KB) and `icons/clean/provenance.json` (about 295 KB). Tracked tree: about 22 MB (7 MB in `docs/fidelity`); the pack of a bare clone of all refs is 25 MB.
- **Binaries and Microsoft material.** Tracked binaries: 75 PNG files (all under `docs/fidelity/`, 6.3 MB) and 3 TTF files (`fonts/selawik/`, Selawik 1.01, SIL OFL 1.1, as released). `*.ico` and `*.cur` are in `.gitignore` and were never tracked in any commit. Three PNGs that existed once and were deleted (`docs/fidelity/icons-clean-contrast/*`, 4-23 KB) are rasters of the project's own icons.
- **Windows UI screenshots (decision needed).** 22 PNGs (2.1 MB) in `docs/fidelity/` are side-by-side comparisons or reference captures that contain the real Windows 11 interface (and therefore Microsoft's icons and artwork): `address-bar-behavior/compare-*` (6), `address-bar-start/hover-windows-vs-app.png` and `rest-windows-vs-app.png`, `home-page/cmp-*` (5), `this-computer-page/cmp-*` (9). They are not binaries of Microsoft software, but they are screenshots of its UI. Several other captures show the author's Linux user name, a scratch path under the home directory and the labels of the author's disks (`this-computer-page/ours-*-linux.png`, `delete-prompts/*`, `properties/*`, `home-page/*`). Options: (a) keep, accepting the risk (they are used as evidence in `docs/fidelity/*.md`); (b) `git rm` the 22 comparison files in a new commit (the notes that cite them lose their images; history keeps them); (c) drop them from the history too, which is only worth it if the owner considers the risk unacceptable. Recommended: (b) or (a); (c) only for personal data, and attribution does not require touching upstream commits.
- **Other file managers.** No tracked file names another file manager (guarded by CTest `no-other-fm-names`). Two upstream commit messages (`66b6471b`, `5fd3eb96`) mention such programs in technical prose; they are upstream history and are not rewritten.
- **Tool names.** The tool account `Hermes Agent` authored 3 commits; `docs/ORIGIN.md` and `tools/origin_stats.py` name it as one of the project's accounts (needed by the origin measurement). The `.hermes` directory appears in 7 lines of tests and measurement scripts as a scratch path.

## Licenses

- `LICENSE` is the GPL v2 text (verified by `tests/test_licenses.py`); source headers are GPL-2.0-or-later (upstream files keep their original headers; new files carry SPDX). `AUTHORS` credits the LXQt team and Hong Jen Yee (PCMan), and states the fork. `README.upstream.md` and the upstream `CHANGELOG` are preserved.
- `packaging/THIRD_PARTY_NOTICES.md` and `packaging/debian-copyright` list ExplorerQt (GPL-2+), libfm-qt (LGPL-2.1+), Qt 6.8.3 (LGPL-3.0, replaceable shared objects, source offer), ICU 73.2, Qt translations (BSD-3-Clause option), Fluent UI System Icons (MIT, Copyright Microsoft; subset of 66 SVGs, commit pinned), Selawik (OFL 1.1, Reserved Font Name "Selawik", unmodified TTFs), libmenu-cache (user prefix only). They match the files that are bundled. The `.deb` build refuses to run without the license texts.
- Combination: GPL-2.0-or-later application with LGPL-3.0 Qt is distributed under the "or later" option (GPL-3.0 for the combined binary); this is stated in the notices.

### Risks for the owner

1. **Trademark.** "Windows" and "Explorer" are Microsoft trademarks. The README and the notices say that the project is independent and not endorsed, and use the names only to describe the imitated look. Using the Windows 11 Explorer's layout, colors and iconography so closely may still attract a takedown or trademark/trade-dress complaint; it cannot be ruled out here.
2. **On-demand download of the Hayden icon package.** The optional Windows icon theme downloads about 40 `.ico` files from a third-party repository that declares **no license**, so those files are Microsoft's property and the uploader had no visible right to grant anything. The project does not host or redistribute them (pinned commit, sha256 table, consent notice, user's own risk), which lowers but does not remove the risk (for example inducement or contributory claims, or a GitHub notice against the third-party repository that breaks the download).
3. **Redrawn icons ("layer 2").** `icons/clean` (300+ SVGs) is hand-drawn from screenshots in the style of the Windows 11 icons, with a clean-room process and a provenance file (colors measured from references). A drawing very close to Microsoft's art can be considered derivative or confusingly similar even without copying files. The owner accepted this risk explicitly (see `docs/fidelity/icons-clean.md`, end). The icons ship in every binary and are used only by the optional Windows theme.
4. **Fluent and Selawik** are Microsoft releases under open licenses (MIT, OFL); the attribution and license texts are shipped. The OFL reserved name "Selawik" is respected (no modified font).
5. **Windows UI screenshots** in `docs/fidelity/` (see above).
6. **Machine-generated translations.** 52 translations (48 complete, 4 partial) are unreviewed; this is disclosed in the README and release notes.

## Public-facing checks

- The project page is fixed to `https://github.com/Grekto-dev/ExplorerQt` (README, notices, `debian-copyright`, `SECURITY.md`, issue template links). The links to `/releases` and `/security/advisories/new` work only once the repository exists with Releases and private vulnerability reporting enabled.
- The git remote named `origin` of the development repository points to a repository with the former name; it must not be reused for the push.
- Which refs to push: the 184 local branches are internal work branches (`phase*/…`); the upstream `master` mirror is 16 commits ahead of tag 2.4.1 and is not an ancestor of the release line. Recommended: push only the release branch (as `main`), the upstream tags (they carry the history of the fork base) and `v0.1.0`.
- The history is Portuguese and contains the former name in many messages; this is not rewritten.
