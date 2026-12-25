# History: what each phase was, and where it is

Panero's branches were cleaned up on 2026-12-25 (D-074). Every commit of a finished branch
is in `main` and stays there; only the branch names are gone. This file says where to find
something. The reasons are in `dev/DECISIONS.md`, the work day by day in
`dev/archive/LOG-history.md` and `dev/LOG.md`, the finished plans in `dev/archive/`.

- `git log --first-parent main` shows one line for each merged branch.
- `git log <merge>^1..<merge>^2` shows the commits that a merge brought.
- `git show v0.9.0-dev.1:<file>` shows a file as it was in a test build.

## Phases

"Merge" is the commit in `main` that brought the branch.

| Phase | What | When | Branches | Merge | Builds |
|---|---|---|---|---|---|
| 0–9 | The fork: identity, marks and cursor as in Total Commander, look, packages, CI | 2026-11-17 to 18 | `feature/identity`, `commander-input`, `appearance`, `packaging`, `release-prep`, `backports-final`, `ui-tweaks` | pull requests 1–7 | previews 1, 2 |
| 10 | Preview 3: drive row, tree, pins | 2026-11-19 | `feature/preview3` | `ba2685226` (8) | preview 3 |
| 11 | Preview 4: clouds and servers in the sidebar | 2026-11-20 | `feature/preview4` | `b0e89cc95` (9) | preview 4 |
| 12 | Safe cloud sign-in, Panero's own rclone (D-016) | 2026-11-21 to 22 | `feature/preview5` to `preview8` | pull requests 10–13 | previews 5–8 |
| 13, 14 | Smooth cloud browsing, the freeze fix | 2026-11-22 | `feature/preview9`, `fix/cloud-freeze` | `ef284a136` (14), `1099ea025` (15) | previews 9, 10 |
| 15, 16 | Windows from `main` (D-020), Explorer's menu | 2026-11-22 to 23 | `experiment/windows`, `feature/windows-main`, `preview11`, `preview12`, `preview12-windows`, `explorer-menu` | `6e82a2bfe` (16), `e98c4f8b7` (18) | previews 11, 12 |
| 17 | Preview 13, the last one for Windows (D-022) | 2026-11-25 | `feature/preview13`, `p13-quickview`, `p13-settings`, `p13-jobs`, `p13-windows` | `3c882dd80` (20) | preview 13 |
| 19 | 0.1.1, Linux only (D-024) | 2026-11-29 | `feature/0.1.1` with `-help`, `-panel`, `-look` | `5cb5abcab` (22) | `v0.1.1` |
| 20 | 0.1.2: Jobs, Date Taken | 2026-11-30 | `feature/0.1.2`, `date-taken` | `a7847cac5` (24) | `v0.1.2` |
| 18, 21 | The image viewer and the photo editor (D-023, D-034 to D-043) | 2026-11-30 to 12-03 | `feature/image-viewer`, `0.2.0-image-viewer`, `0.3.0-image-editor`, `viewer-redesign`, `release/0.2.0`, `release/0.3.0` | `dab7ae79f`, `98a90a7e8` | `v0.2.0`, `v0.3.0` |
| 22 | 0.4.0, the first public beta (D-045, D-050) | 2026-12-04 | `feature/public-beta` | `0f7bbf440` | `v0.4.0` |
| 23 | Print and Photo Sheet (D-051 to D-054, D-058) | 2026-12-08 | `feature/print-photos` | `1593f4cbe` | `v0.5.0-dev.1` to `dev.5` |
| 25A, 25B | Pop-ups, the common tool kit, Panero Photos (D-059 to D-061) | 2026-12-07 to 18 | `feature/p25a-base`, `p25b-toolkit` | `e76978d47` | `v0.6.0-dev.1` to `dev.4` |
| 26, 27 | Panero PDF and Panero Player (D-062, D-063) | 2026-12-18 to 19 | `feature/p26-pdf`, `p27-player` | `e76978d47` | `v0.8.0-dev.1`, `dev.2` |
| 28 | Photo work, the Cloud button (D-064, D-065) | 2026-12-19 to 21 | `feature/p28-photos`, `p28-photo-work` | `e76978d47` | `v0.9.0-dev.1` |
| 29 | Fill & Sign, Trim, tabs (D-066) | 2026-12-21 to 22 | `feature/p29-trim`, `p29-work` | `e76978d47` | `v0.10.0-dev.1` |
| 30, 31 | Files, phones, Panero Text (D-067, D-068) | 2026-12-22 | `feature/p30-files`, `p30-work` | `e76978d47` | `v0.11.0-dev.1`, `v0.12.0-dev.1` |
| after 31 | The full review and its 182 findings (D-069 to D-074) | 2026-12-22 to 25 | `feature/fixes-0.12-dev2` | the merge commit of `v0.5.0` | `v0.12.0-dev.2`, `dev.3`, `v0.5.0-rc.1`, `rc.2`, `v0.5.0` |

Test builds up to 0.12.0~dev.3 have higher numbers than the release after them, 0.5.0
(D-073).

## Kept under archive tags

These were never meant for `main`. Look at one with `git log main..archive/fm11`; work on
from it with `git switch -c <new name> archive/fm11`.

| Tag | What only it has |
|---|---|
| `archive/linux-desktop-cloud` | A try (2026-11-21) to show the desktop's own cloud mounts read-only on Linux; rclone was chosen instead (D-016) |
| `archive/backports` | The first round of upstream fixes; 39 of its 40 commits are in `main` as copies (pull request 6) |
| `archive/fm11` | The design tries for the file manager's look (FM-11), a build that shows them |
| `archive/round2` | The second round of design pictures, made from the real viewer |
| `archive/txt` | The design tries for Panero Text |
| `archive/image-viewer-plan` | The first plan of the image viewer (D-023), with notes that D-025 keeps |
| `archive/integration-rehearsal` | The merge of all prepared branches, tried on 2026-12-17 |

One more branch, a copy of the cloud part of preview 4 that is in `main` line by line, was
deleted without a tag.
