# Publishing audit (before the repository becomes public)

Audit of the repository at the 0.2.0 release candidate, which replaces the audit made at the 0.1.0 candidate. The repository `Grekto-dev/ExplorerQt` is private today; its `main` is at `c8aa05de` (the tag `v0.1.0`), which is an ancestor of the 0.2.0 code (249 commits ahead). The owner wants it **public**, and wants all of its documentation in English. Scope: the complete history of every ref of the development repository (`git log --all`, 2,912 commits, 210 local branches, 14 remote-tracking branches and 34 tags) plus the tracked files at the release candidate. Tools: `git grep`, `git log -S/-G`, `git rev-list --objects | git cat-file --batch-check`, `git grep -I --files-without-match`, and manual inspection of images. `gitleaks` and `trufflehog` are not installed, so secret patterns were checked with `grep -E` equivalents (see "Secrets").

This is a technical inventory for the owner, **not legal advice**. Nothing in it was removed or softened since the previous audit; the decisions that are still open are collected in "Decision" below and are left as `TODO-DECISION` for the coordinator and the owner to fill in.

## Summary

| Area | Result | Decision |
|---|---|---|
| Secrets (tokens, keys, passwords, credentials in URLs) | none found in HEAD, in the 249 commits since `v0.1.0`, or in the earlier history (checked at 0.1.0) | publish |
| Author e-mail of the project's own commits | a personal mailbox (class: private, not a `noreply` address) is the author and committer address of 1,008 of the 1,020 project commits | owner decision (Decision b) |
| Local paths and machine names | the author's home path appears in 34 tracked files and in the history; no host name | keep (development notes); optional clean-up |
| Large blobs | none above 1 MB in the new commits; the largest tracked blob is 459 KB (a translation catalogue) | publish |
| Microsoft binaries | no `.ico`, `.cur`, `.dll`, `.exe` or Segoe/imageres/shell32 file in any commit, including the new ones; only the Selawik TTFs (SIL OFL 1.1) and Fluent SVGs (MIT) | publish |
| Screenshots with the real Windows UI | **28** PNGs in `docs/fidelity/` (22 present at `v0.1.0` plus 6 added since) | owner decision (Decision a) |
| Names of other file managers | none in tracked files (CTest `no-other-fm-names`); 2 upstream commit messages mention some | keep (upstream history) |
| Documentation language | README, CHANGELOG, release notes, ORIGIN and this audit are in English; the other documents are being translated in the same release lot | check the list at publication time |
| Licenses | consistent (details below) | publish, with the risks listed |

## What changed since the previous audit (0.1.0 candidate)

- **Size of the history.** 249 commits were added after `v0.1.0`; they are all by the project's accounts. Upstream commits still come first, so their hashes do not change.
- **Icons.** The system drive of the optional Windows icon theme is a Tux drawing supplied by the project owner (`icons/clean/source/tux-drive-owner.svg`, under the project's license). The Windows-logo file left the download manifest (40 files instead of 41). 7 small test-reference PNGs of that drawing are tracked in `tests/icons/data/tux-reference/`, rendered from the owner's SVG; no Microsoft material. See `docs/fidelity/icon-themes.md`.
- **Neutral interface texts.** 25 interface messages that called the user's system "Windows" or named Microsoft products were reworded, in every language (`docs/fidelity/brand-text.md`; guarded by the CTest `brand-text`). The trademark notice, the credits and the name of the optional "Windows" icon theme stay on purpose. The application is called "ExplorerQt" in every language, including the desktop entry.
- **New code that writes outside the application's own folders, both opt-in.** (1) The *Default file manager* button of Preferences writes the user's `~/.config/mimeapps.list` (and a 0600 record of the previous state in `~/.local/state/explorerqt/`), after a confirmation whose default is Cancel, and puts the old state back on request; it never uses root and never touches `/etc` or `/usr` (`docs/fidelity/default-file-manager.md`). (2) The file chooser portal: the `.deb` ships two inert files under `/usr/share`; turning it on edits only `~/.config/xdg-desktop-portal/portals.conf`; for a per-user install a button installs the two system files through `pkexec` running a fixed script (a security review of this path is recorded in `docs/fidelity/file-dialog-portal.md`, section 10.1). Neither the installer nor the `.deb` changes any default application; the app does not implement `org.freedesktop.FileManager1`.
- **Four more libfm-qt patches** (10 in total, `patches/libfm-qt/`), under the library's LGPL-2.1-or-later.
- **Translations.** The catalogues grew from 1,312 to 1,571 messages per language; 52 machine translations (49 complete, 3 partial) remain **unreviewed**, as disclosed in the README and the release notes.
- **New screenshots.** 6 side-by-side comparison PNGs (`docs/fidelity/file-dialog-compare/*.png`, 0.6 MB) were added after `v0.1.0`: the left half is a capture of the real Windows 11 Open/Save dialog. They join the 22 already known (Decision a). Other new PNGs (header colour, first breadcrumb, window corners, the Tux references) show only ExplorerQt.
- **Documentation.** README, CHANGELOG, release notes, `docs/ORIGIN.md` and this file were rewritten in English, with an updated list of features, known limitations and numbers (`docs/perf/release-0.2.0-bench.md`). `docs/ORIGIN.md` and `tools/origin_stats.py` now generate and check their tables in English.
- **Origin statistics** were measured again (69.1 % of the original PCManFM-Qt lines still present; see `docs/ORIGIN.md`).
- **Dead code** inherited from PCManFM-Qt's desktop-manager mode was deleted (it was never compiled); the files stay in the upstream history.

## History

- **Author identity.** Of the project's 1,020 commits (since the upstream base), 1,008 use the identity `Grekto` with a **personal mailbox at a public mail provider that contains the owner's name**, as author and committer; a few auxiliary identities also exist (4 with a GitHub `noreply` address, 4 with a `localhost` placeholder address, 1 with a mixed pair) and 3 commits by the tool account `Hermes Agent` (GitHub `noreply` address). The mailbox is private data, not a `noreply` address. Upstream authors' addresses are those they published upstream (PCManFM-Qt) and stay as they are. Consequences: (1) after the push the address is public in the history; (2) if the GitHub account has "Keep my email addresses private" with "Block command line pushes that expose my email" enabled, the push is rejected. Options: accept it; or, **before the first public push**, rewrite only the project's own commits with a mailmap (`git filter-repo --mailmap`) to the account's `users.noreply.github.com` address. Upstream commits come first in the history, so their hashes do not change and attribution is preserved; the rewrite changes the hash of every project commit including the tag `v0.1.0` and `main`. Rewriting is **not** recommended unless the owner wants the address hidden. Decision b records the outcome.
- **Local paths.** The author's home path (`/home/<user>`) is present in 34 tracked files: development notes (`docs/TESTING_BY_HAND.md`, `docs/TRANSFER_PAUSE_TEST_RELIABILITY.md`, `docs/fidelity/*.md`), measurement and spike scripts (`tools/perf/`, `tools/fidelity/`, `tools/portal-spike/`, `scripts/fidelity/reference/`) and tests (fixtures and a naming guard). It reveals the Linux user name only; no host name (`hostname` was searched in the whole history: no hit). It is harmless and kept; the public files (README, CHANGELOG, CONTRIBUTING, SECURITY, release notes, INSTALL, ARCHITECTURE) contain none, which `tests/test_public_docs.py` enforces.
- **Secrets.** Patterns searched in HEAD and in every commit since `v0.1.0` (`git log -G`; the earlier history was searched for the 0.1.0 audit): AWS access keys, GitHub tokens (`ghp_`, `gho_`, `github_pat_`), Slack tokens, Google API keys, `sk-` keys, PEM/SSH private keys, JWTs, credentials embedded in URLs, `password=`/`token=`/`api_key=` assignments, and file names (`.env`, `id_rsa`, `*.pem`, `*.p12`, `*.key`, `.netrc`, `.npmrc`, `.pypirc`, `credentials*`). No hit. The only private-network address is a documentation example of a virtual-machine bridge.
- **Large blobs.** No blob above 1 MB in the 249 new commits, none above 5 MB in any commit (checked at 0.1.0). The top blobs are the `pcmanfm/translations/pcmanfm-qt_*.ts` catalogues (up to 459 KB) and `icons/clean/provenance.json` (about 295 KB).
- **Binaries and Microsoft material.** The only tracked binary files are PNG images (97, all under `docs/` and `tests/icons/data/`) and the 3 TTF files of `fonts/selawik/` (Selawik 1.01, SIL OFL 1.1, as released). `*.ico` and `*.cur` are in `.gitignore` and were never tracked in any commit. Three PNGs that existed once and were deleted (`docs/fidelity/icons-clean-contrast/*`, 4-23 KB) are rasters of the project's own icons. The 7 PNGs in `tests/icons/data/tux-reference/` are renders by `rsvg-convert` of the SVG the project owner supplied.
- **Windows UI screenshots (decision needed, see Decision a).** 28 PNGs (2.7 MB) in `docs/fidelity/` are side-by-side comparisons or reference captures that contain the real Windows 11 interface (and therefore Microsoft's icons and artwork): `address-bar-behavior/compare-*` (6), `address-bar-start/hover-windows-vs-app.png` and `rest-windows-vs-app.png` (2), `home-page/cmp-*` (5), `this-computer-page/cmp-*` (9) and, added after `v0.1.0`, `file-dialog-compare/*.png` (6). They are not binaries of Microsoft software, but they are screenshots of its UI; the file dialog ones show a Windows disk name ("Windows (C:)") and a share name in the left half. Several other captures show the author's Linux user name, a scratch path under the home directory and the labels of the author's disks (`this-computer-page/ours-*-linux.png`, `delete-prompts/*`, `properties/*`, `home-page/*`). Options: (a) keep, accepting the risk (they are used as evidence in `docs/fidelity/*.md`); (b) `git rm` the 28 comparison files in a new commit (the notes that cite them lose their images; history, including `v0.1.0`, keeps them); (c) drop them from the history too, which is only worth it if the owner considers the risk unacceptable. Recommended: (b) or (a); (c) only for personal data, and attribution does not require touching upstream commits.
- **Other file managers.** No tracked file names another file manager (guarded by CTest `no-other-fm-names`). Two upstream commit messages (`d4f99d25`, `5fd3eb96`) mention such programs in technical prose; they are upstream history and are not rewritten.
- **Tool names.** The tool account `Hermes Agent` authored 3 commits; `docs/ORIGIN.md` and `tools/origin_stats.py` name it as one of the project's accounts (needed by the origin measurement). The `.hermes` directory appears in a few lines of tests and measurement scripts as a scratch path.
- **Language of the history.** Many commit messages and older documents are in Portuguese and use the former name of the application; the history is not rewritten.

## Licenses

- `LICENSE` is the GPL v2 text (verified by `tests/test_licenses.py`); source headers are GPL-2.0-or-later (upstream files keep their original headers; new files carry SPDX). `AUTHORS` credits the LXQt team and Hong Jen Yee (PCMan), and states the fork. `README.upstream.md` and the upstream `CHANGELOG` are preserved.
- `packaging/THIRD_PARTY_NOTICES.md` and `packaging/debian-copyright` list ExplorerQt (GPL-2+), libfm-qt (LGPL-2.1+), Qt 6.8.3 (LGPL-3.0, replaceable shared objects, source offer), ICU 73.2, Qt translations (BSD-3-Clause option), Fluent UI System Icons (MIT, Copyright Microsoft; subset of 66 SVGs, commit pinned), Selawik (OFL 1.1, Reserved Font Name "Selawik", unmodified TTFs), libmenu-cache (user prefix only) and the owner's Tux drawing (GPL-2.0-or-later with the project). They match the files that are bundled. The `.deb` build refuses to run without the license texts.
- Combination: GPL-2.0-or-later application with LGPL-3.0 Qt is distributed under the "or later" option (GPL-3.0 for the combined binary); this is stated in the notices.

### Risks for the owner

1. **Trademark.** "Windows" and "Explorer" are Microsoft trademarks. The README and the notices say that the project is independent and not endorsed, and use the names only to describe the imitated look; 25 interface texts that named them were reworded. Using the Windows 11 Explorer's layout, colors and iconography so closely may still attract a takedown or trademark/trade-dress complaint; it cannot be ruled out here.
2. **On-demand download of the Hayden icon package.** The optional Windows icon theme downloads 40 `.ico` files from a third-party repository that declares **no license**, so those files are Microsoft's property and the uploader had no visible right to grant anything. The project does not host or redistribute them (pinned commit, sha256 table, consent notice, user's own risk), which lowers but does not remove the risk (for example inducement or contributory claims, or a GitHub notice against the third-party repository that breaks the download).
3. **Redrawn icons ("layer 2").** `icons/clean` (300+ SVGs) is hand-drawn from screenshots in the style of the Windows 11 icons, with a clean-room process and a provenance file (colors measured from references). A drawing very close to Microsoft's art can be considered derivative or confusingly similar even without copying files. The owner accepted this risk explicitly (see `docs/fidelity/icons-clean.md`, end). The icons ship in every binary and are used only by the optional Windows theme.
4. **Fluent and Selawik** are Microsoft releases under open licenses (MIT, OFL); the attribution and license texts are shipped. The OFL reserved name "Selawik" is respected (no modified font).
5. **Windows UI screenshots** in `docs/fidelity/` (28 files, see Decision a).
6. **Machine-generated translations.** 52 translations (49 complete, 3 partial) are unreviewed; this is disclosed in the README and the release notes.
7. **Opt-in features that write outside the application's folders** (default file manager button, portal setup through `pkexec`). They are explicit, reversible and covered by tests, but a bug in them would touch the user's `mimeapps.list` or `~/.config/xdg-desktop-portal/portals.conf`; the portal was proven only in private sessions (release notes, known limitations).
8. **Personal e-mail address** in 1,008 commits (Decision b).
9. **Unreviewed security surface of a young project.** The application runs `pkexec` on a fixed script, opens URLs, downloads icons over HTTPS with pinned checksums and starts external programs on request; each was reviewed and tested by the project itself, but no third-party security review exists. `SECURITY.md` explains how to report a problem, and works only once private vulnerability reporting is enabled on GitHub.

## Public-facing checks

- The project page is fixed to `https://github.com/Grekto-dev/ExplorerQt` (README, notices, `debian-copyright`, `SECURITY.md`, issue template links). The links to `/releases` and `/security/advisories/new` work only once the repository exists with Releases and private vulnerability reporting enabled.
- The git remote named `origin` of the development repository points to a repository with the former name; it must not be reused for the push.
- Which refs to push: the 210 local branches are internal work branches (`phase*/…`); the upstream `master` mirror is 16 commits ahead of tag 2.4.1 and is not an ancestor of the release line. Recommended: push only the release branch (as `main`; it is a plain fast-forward of the current `main` at `v0.1.0`, no force needed unless Decision b rewrites the history), the upstream tags (they carry the history of the fork base), `v0.1.0` and `v0.2.0`.
- The release notes carry a placeholder, `@DEB_SHA256@`, for the SHA-256 of the `.deb`; it must be replaced by the value of the file that is attached to the release before the release is published.

## Decision

Fill in before the first public push. Nothing below has been decided yet; the markers `TODO-DECISION` must not remain when the repository is made public.

### (a) Screenshots of the real Windows interface in `docs/fidelity/` (28 PNGs)

- Chosen option (a keep / b remove from the tree in a new commit / c remove from the history too): TODO-DECISION
- Files affected, if not all 28: TODO-DECISION
- Decided by and date: TODO-DECISION
- Commit that applies it (or "none"): TODO-DECISION
- Notes (for example which documents lose their images): TODO-DECISION

### (b) Personal e-mail address in the project's commits

- Chosen option (accept / rewrite the project's commits to the account's `noreply` address with a mailmap / other): TODO-DECISION
- If rewritten: tool and mailmap used, tags and branches rewritten, and the hash that `main` and `v0.1.0` have afterwards (`main` then needs a forced update): TODO-DECISION
- GitHub setting "Block command line pushes that expose my email" checked: TODO-DECISION
- Decided by and date: TODO-DECISION
- Notes: TODO-DECISION
