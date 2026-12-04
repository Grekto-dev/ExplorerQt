# Properties › Security › "Executar" (Execute) (phase 8, wave 5, item A)

User request (2026-11-25): “na aba "segurança" das propriedades, criar uma opção chamada "Executar" e um checkbox "Permitir execução do arquivo como um programa"” (in the Properties "Security" tab, create an option called "Executar" (Execute) and a checkbox "Permitir execução do arquivo como um programa" (Allow the file to be executed as a program)).

Implementation: `pcmanfm/explorerproperties.{h,cpp}` (`execStateOf`, `execApply`, `execAggregate`, `execEligibility*`, `setExecutable`, the `propsExecute*` group of the
`PropertiesDialog`). Tests: `tests/properties/tst_explorerproperties.cpp` (`execute*`), `tests/textfit/tst_textfit.cpp` (`propertiesExecuteGroup`, DPR 1/1.5/2 × font
100/120/150 %, light/dark, Clean/Fluent).

## Semantics (a single definition)
Linux has no single "executable attribute": there are three `x` bits (owner, group, others). The box summarizes them as follows:

- **Who can read** = the classes (owner/group/others) with the `r` bit; if **nobody** can read the file, only the owner counts.
- **Checked (allow)** = turn on `x` for each class that can read. The `r`, `w` and sticky bits **do not change**; setuid/setgid only change as described below.
  E.g. `0644 → 0755`, `0640 → 0750`, `0600 → 0700`, `0444 → 0555`, `01640 → 01750`. Execute permission is not given to someone who could not read (and it does not depend on the umask).
- **The box never arms a new setuid/setgid for a class that could not execute before** (security review). Kernel semantics: `S_ISUID` takes effect for a class as soon as **its `x`**
  allows executing the file (`04050` runs as the owner for the group, even without the owner's `x`); `S_ISGID` only takes effect with the **group's** `x` (without it, it is a legacy lock marker). Turning on `x` with
  one click would **activate** these bits for whoever could not run the file (`04644 → 04755`, but also `04744 → 04755` and `04754 → 04755`: a binary that only the owner/group could execute would start running
  as the owner for any user; `02754 → 02755`: setgid would start to apply to others). The box "Permitir execução do arquivo como um programa" never promised that.
  A single rule, over the `x` bits **gained now** (`next & ~mode & 0111`): `S_ISUID` is **cleared** when the group or others gain `x` (the owner gaining `x` gives nobody privilege: running as the owner while being the owner);
  `S_ISGID` is **cleared** when any `x` is gained and the group's `x` will be present afterwards (group members, the owner or others would start running with the file's group).
  Examples: `04644 → 0755`, `04744 → 0755`, `04754 → 0755`, `04745 → 0755`, `04054 → 0055`, `04040 → 0050`, `04004 → 0005`, `04044 → 0055`, `02644 → 0755`, `02745 → 0755`, `02754 → 0755`, `06754 → 0755`.
  Preserved when nobody new starts to execute: `04755`, `02755`, `04050` (nothing to turn on), `04655 → 04755` (only the owner gains `x`; group and others already ran it).
  Accepted cost: `04054 → 0055` loses the setuid that the group already used; the bit set belongs to the whole file and there is no way to keep it only for "the same class" without arming it for the new one. Whoever wants the bit active
  for everyone uses "Editar…" (Edit…; an explicit choice). We chose to clear instead of asking for confirmation: the box is a one-click control. Forbidding (`x` off) never touches them.
  Tests: `executeStateTable` (rows `04644`, `02644`, `06644`, `02745`, `04755`, `04744`, `04754`, `04745`, `02754`, `06754`, `04655`, `02654`, `01644`, `04040`, `04004`, `04044`, `06040`, `04050`, `04054`),
  `executeAllowedOnAFileWithInertSetuidDoesNotArmIt` (real file, includes `04744`, `04754`, `02754`, `04655`).
- **Unchecked (forbid)** = turn off `x` for owner, group and others (`0755 → 0644`). The other bits stay.
- **Displayed state**: *Unchecked* when there is no `x` bit at all; *Checked* when every class that can read has `x` (what "Checked" produces);
  **Partial (tri-state)** in any other case (e.g. `0744`, only the owner executes but the group reads). Partial changes nothing by itself: the Apply button
  is only enabled when the user chooses Checked or Unchecked.
- It is idempotent: checking and reading back gives Checked; unchecking and reading gives Unchecked.

## Behavior in the window
- It reflects the file's **real** state (re-read from disk on opening, after Apply/OK, after "Editar…" and after renaming).
- It goes through the existing mechanism: **Apply/OK** (nothing is written when clicking the box); Cancel discards. `chmod` errors are shown with the path
  (`prompts().error`), the dialog **does not close** on OK and the box now shows what is actually on disk (after a partial failure on several items: Partial).
- **Does not follow symlinks**: the file is opened with `O_PATH|O_NOFOLLOW`, checked to be a regular file and changed through the descriptor; a link swapped after the
  check does not redirect the change. A symbolic link shows the box **disabled** ("Um link simbólico não tem permissões próprias…", A symbolic link has no permissions of its own…).
- **Disabled, with the reason in the tooltip**: folder ("Pastas não são executadas como programa…", Folders are not executed as a program…), symbolic link, special file (FIFO, socket…),
  read-only filesystem, file owned by someone else without being administrator ("Somente o dono ou o administrador pode alterar permissões.", Only the owner or the administrator can change permissions.).
- **Read-only file** (no write bit): the owner can still grant execute; no write bit appears (`0444 → 0555`).
- **Multiple selection**: the Security tab now also exists for several local items, with only this group (the per-class editor is for one item at a time).
  The state is the aggregate of the applicable items (all equal → Checked/Unchecked; different → tri-state). Folders, links and items owned by someone else **are
  ignored** and the tooltip says how many ("2 de 3 itens não serão alterados (…)", 2 of 3 items will not be changed (…)). With no applicable item the box is disabled.
- A choice not yet applied is discarded when "Editar…" writes the permissions (the box now shows the new real state).

## Layout
"Executar" caption + thin line + box, with the caption wrapping onto more than one line when needed (`ClassicCheck::setWrapWidth`; the 13 px box stays on the
first line). Nothing is clipped at any DPR/font scale (audit `tests/textfit` + `propertiesExecuteGroup`); the page scrolls when the window is
limited by the screen.

## Failures explained (security review)
- **No `/proc`**: the change is made through the descriptor (`/proc/self/fd/N`, so as not to follow a swapped link). On a system without `/proc` mounted the `chmod` error was
  "No such file or directory" (misleading: the file exists). Now: "não foi possível alterar a permissão: o /proc não está montado (ele é necessário para alterar o arquivo
  sem seguir links simbólicos)" (could not change the permission: /proc is not mounted (it is needed to change the file without following symbolic links)). Test `executeWithoutProcExplainsItInsteadOfSayingNoSuchFile` (hook `setProcFdDirForTest`).
- **`chmod` accepted with no effect** (vfat, ntfs, some FUSE, which have a fixed mode): after the `chmod` the mode is re-read and the `x` bits compared; if they did not change, the error
  "o sistema de arquivos aceitou a mudança mas não aplicou a permissão de execução (comum em vfat, ntfs e alguns sistemas FUSE…)" (the filesystem accepted the change but did not apply the execute permission (common on vfat, ntfs and some FUSE systems…)) appears (the dialog stays open and the box
  shows what is on disk). Test `executeWarnsWhenTheFilesystemAcceptsChmodButKeepsTheMode` (hook `setChmodForTest`).
