# Global and Vendored `oly` Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** `oly` works as one file installed on the `PATH` or downloaded into a folder, and `oly new` creates a game in any folder without touching the user's files.

**Architecture:** `oly new` (a task of the version's `Spurfile`) prepares the whole game in a temporary folder, checks conflicts against that folder's own listing, then copies. The launcher gains `self-update`, `upgrade` with no version, and a hand-over to the game's `./oly`. No new file, script or release asset.

**Tech Stack:** POSIX sh (dash on Linux, Git Bash on Windows), curl, the repository's shell test helpers.

**Spec:** `docs/superpowers/specs/2026-12-22-global-and-vendored-cli-design.md`

## Decisions for you to review

The spec is silent on these; I picked an answer for each.

- `self-update` when the running file is newer than the latest release: it prints that and changes nothing. It never downgrades, like `upgrade`.
- `self-update <anything>` stops with 64 and `usage: oly self-update`, instead of ignoring the argument.
- When `npm install` fails in a web game, the files stay. `oly new` exits 1 and says to run `./oly sync` in the folder.
- The docs name `0.3.0` as the first version that accepts a path. The tree is at `0.2.0`, already released.
- The work happens in a worktree from `develop`. `fix/architecture-review` got a new commit while I was reading, so another session is using it.

## Global Constraints

- Branch `feat/global-cli`, in a worktree from `develop`. First copy this plan to `docs/superpowers/plans/2026-12-22-global-and-vendored-cli.md` and the spec (untracked in the main checkout) to its path; commit both as `docs(oly): the global and vendored cli`. Never push.
- Strict POSIX sh. Hosts are Linux and Git Bash only, so `readlink -f` and `sort -V` are allowed.
- `games/enxame/oly` stays byte-identical to `tools/oly/oly`: every task that edits the launcher runs `cp tools/oly/oly games/enxame/oly` and commits both.
- The launcher's last line stays `# end of oly`.
- Exit codes: 64 for wrong use, 1 for a failure. Launcher messages start with `oly: `, task messages with `oly new: `.
- No command writes to a shell profile or to the `PATH`.
- Every task updates `docs/` and `## Unreleased` of `CHANGELOG.md` in the same commit, following `docs/reference/contributor/docs-style.md`. All text in English.
- Shell tests run on the host while iterating: `sh tools/oly/tests/new_test.sh`, `sh tools/oly/tests/launcher_test.sh`. They take about 10 s. Each prints only `ok` lines and exits 0 when it passes.
- Make slow commands finish sooner without skipping a check: run independent parts at the same time in one tool call (the two test files above, for example). A check script you write finishes in about a minute, unless a reliable result needs more. Run one `./spur` engine build at a time (6 GiB of memory). Never damage the project or weaken a result to save time. Look inside anything you did not create before deleting it, and ask if it holds something the user did not mention.
- Blank lines separate steps: one before and after a multi-line `if`/`for`/`while`, one after a group of declarations, one before `return`/`exit` in a scope of three or more statements; consecutive guards stay together; no whitespace changes in untouched code.
- Default is no comment. Comment only a reason, an external constraint or a non-local invariant, in one or two lines.
- Commits end with `Co-Authored-By: Claude Opus 5.6 <noreply@anthropic.com>`.

## Review Focus

- A game's `./oly` that is a symbolic link to the global `oly`: commands run and do not loop (Task 4); `self-update` through it is refused (Task 2).
- `curl … | sh -s -- self-update`: `$0` is `sh` or `/bin/sh`. It must never replace a file that is not a launcher (Task 2).
- The target path is a file, or the user has a file named `native` where the template has a folder: refused, nothing written (Task 1).
- `npm install` fails in a web game: the message says how to continue (Task 1).
- The running `oly` is newer than the latest release: no downgrade (Task 2).

---

### Task 1: `oly new <directory>`

**Files:**
- Modify: `tools/oly/Spurfile` (helpers beside `_sed_replacement`; the `new` task)
- Test: `tools/oly/tests/new_test.sh`
- Docs: `docs/reference/cli.md` (command row, `### oly new`), `docs/reference/errors.md` (`## oly`), `docs/reference/game-template.md` (first paragraph), `CHANGELOG.md`

**Interfaces:**
- Consumes: `_asset`, `_npm`, `_platform`, `_fail`, `_sed_replacement`; the launcher passes the caller's folder as `OLY_GAME_DIR` and strips `--version`.
- Produces: `oly new <directory> --environment web|native [--name <name>]`, still printing `created <name> (<environment>, oly <version>)`.
- Helpers:
  - `_absolute_path <path>` prints the path. The folder may not exist.
  - `_is_launcher <file>`: a regular file, not a link, whose last line is `# end of oly`.
  - `_prepare_game <staging> <name> <environment>` writes the final tree, `oly` included.
  - `_new_conflicts <staging> <directory> <environment>` prints one relative path per line.

- [ ] **Step 1: Write the failing tests** in `new_test.sh`

Remove the three `existing folder` checks and add the cases below. Every case that writes also checks `no_placeholder_left` on the files `oly new` wrote. "Writes nothing" compares `find . | sort` and `cksum` of every file before and after.

  - `.` in a folder `dot-game`: exit 0, `OLY_GAME=dot_game`, schema `dot-game.oly`.
  - `parents/deep/my-game`, `../sibling-game`, `my-game/` (trailing slash), an absolute path, and `"$work/with space/my-game"`: exit 0 and the game is there.
  - `"$work/My Game" --name my-game`: exit 0, schema `my-game.oly`.
  - `"$work/My Game"` without `--name`: exit 64, stderr has `game name must match [a-z][a-z0-9-]*: My Game` and `--name`, no folder created.
  - A folder named `test`, with `.`: exit 64 and stderr has `--name`.
  - `missing/parents/Bad_Name`: exit 64 and `missing` does not exist.
  - `my-game --name`: exit 64, stderr has `--name needs a value`.
  - A folder with `notes.txt` and `native/notes.txt`, both holding `@GAME_NAME@`: exit 0 and both stay byte for byte.
  - A folder with `oly.env` and `native/systems.hpp`: exit 64, stderr names both, writes nothing.
  - A regular file named `native`: exit 64, stderr has `native`, writes nothing.
  - A dangling symbolic link named `CMakeLists.txt`: exit 64, writes nothing.
  - The target is a regular file: exit 64, stderr has `is not a directory`.
  - Web, a folder with `package-lock.json` and `node_modules/`: exit 64, stderr names both.
  - `oly` as a copy of `tools/oly/oly` plus an extra comment line above the last one: exit 0, and `oly` is `cmp`-equal to `tools/oly/oly` and executable.
  - `oly` as a file with the text `mine`, and `oly` as a folder: exit 64, stderr names `oly`, writes nothing.
  - Web with a stub `npm` on the `PATH` that exits 0: exit 0, and `node_modules/.oly-install` ends in ` pinned` (the stub makes `node_modules`).
  - Web with a stub `npm` that exits 1: exit 1, stderr has `./oly sync`, `oly.env` exists.
  - With `TMPDIR=$work/tmp`: the folder is empty after a success, after a conflict, and after a stub `cp` that runs `kill -TERM "$PPID"`. In the last case the game's folder does not exist.

- [ ] **Step 2: Run** `sh tools/oly/tests/new_test.sh`. Expected: `FAIL` on the new cases only.

- [ ] **Step 3: Implement** in `tools/oly/Spurfile`

  - Order: parse options, resolve the path, check name, environment and `OLY_VERSION`, prepare the staging folder, check conflicts, then `mkdir -p` and copy. Nothing is created in the user's tree before the last step.
  - `_absolute_path`: an existing folder resolves with `cd` and `pwd`; otherwise resolve the parent the same way (recursively) and append the last component.
  - Staging is `mktemp -d`. `trap 'rm -rf "$_staging"' EXIT` plus `trap 'exit 1' INT TERM HUP`: dash does not run the `EXIT` trap when a signal kills it.
  - One listing drives both the conflict check and the copy: `find . -mindepth 1 | LC_ALL=C sort`, run in the staging folder. A staged folder conflicts when the target exists and is not a folder. A staged file conflicts when the target exists or is a link (`-e` or `-L`). `oly` is exempt when `_is_launcher`. Web adds `package-lock.json` and `node_modules`.
  - Copy entry by entry (`mkdir -p` or `cp`), not `cp -R`: GNU `cp -R` refuses a target folder that is a symbolic link.
  - `oly` goes through `oly.oly-new`, `chmod 755` and `mv`, because it may be the file that is running.
  - Usage text: `usage: oly new <directory> --environment web|native [--name <name>]`. An empty `--name` counts as no value.

- [ ] **Step 4: Run** `sh tools/oly/tests/new_test.sh`. Expected: exit 0, no `FAIL`.

- [ ] **Step 5: Update the docs**

  - `cli.md`: the directory forms, `--name`, the conflict rule with the `oly` exception, and that a path needs version `0.3.0` or newer (`--version 0.2.0` fails with that version's name error).
  - `errors.md`: replace the `<name> already exists` and usage rows; add rows for the conflict list, `is not a directory`, `--name needs a value` and the npm failure.
  - `CHANGELOG.md`: `### Added` for the directory and `--name`; `### Changed` for the rule on an existing folder.

- [ ] **Step 6: Commit** as `feat(oly): create a game in any folder`

---

### Task 2: `oly self-update`

**Files:**
- Modify: `tools/oly/oly`, `games/enxame/oly`
- Test: `tools/oly/tests/launcher_test.sh`, `tools/oly/tests/fake_release.sh`
- Docs: `docs/reference/cli.md` (new row and section), `docs/reference/errors.md`, `CHANGELOG.md`

**Interfaces:**
- Produces, in the launcher:
  - `is_launcher <file>`: a regular file whose last line is `$launcher_end`; follows links.
  - `running_launcher`: prints the real path of `$0`, or nothing when that is not a launcher.
  - `place_launcher <temporary> <destination>`: checks with `sh -n` and `is_launcher`, then `chmod +x` and `mv`; returns non-zero and leaves the temporary file on failure. `replace_launcher` uses it too.
  - `is_newer <a> <b>`: true when `a` is a later version than `b`, with `sort -V`.
- Produces, in the tests:
  - `add_release` also writes `download/v<version>/oly` (cut when `truncated`, absent when `no-launcher`).
  - `install_global <path> <version>` writes a stamped, executable launcher at the path. Point `launcher` at it for the run, then restore it.

- [ ] **Step 1: Write the failing tests** in `launcher_test.sh`, replacing the two `self-update is gone` checks

  - Global 0.1.0, latest 0.2.0: exit 0, stdout `oly 0.1.0 -> 0.2.0`, file `cmp`-equal to `download/v0.2.0/oly`, executable, no `*.oly-new` left.
  - Already on the latest: exit 0, stdout `already on 0.2.0`, file unchanged.
  - Global 9.0.0, latest 0.2.0: exit 0, stdout has `newer than the latest release 0.2.0`, file unchanged.
  - Through a symbolic link in another folder: the real file is updated and the link is still a link.
  - Run from inside a game that has a stub `./oly`: the global file is updated and the game's `./oly` is unchanged.
  - Latest is a `truncated` release, and latest is a `no-launcher` one (download fails): exit 1, file unchanged, no temporary file.
  - Running a game's `./oly`: exit 64, stderr has `./oly upgrade`, file unchanged.
  - A game's `./oly` that links to the global: exit 64, global unchanged.
  - Piped, `sh -s -- self-update < launcher`: exit 64, stderr has `download oly`.
  - The same pipe from a folder that holds a file named `sh` with the text `mine`: exit 64, the file is unchanged.
  - The checkout's launcher (`dev`): exit 64, stderr has `Git`.
  - `self-update 0.2.0`: exit 64, stderr has `usage: oly self-update`.
  - A folder without write permission: exit 1, stderr names the file. Run it only when `id -u` is not 0, because root ignores the permission and the container runs as root.
  - `VERSION` holding `<html>`: exit 64, stderr has `is not a valid version`, file unchanged.

- [ ] **Step 2: Run** `sh tools/oly/tests/launcher_test.sh`. Expected: `FAIL` on the new cases only.

- [ ] **Step 3: Implement** `self_update_command` and its `case` entry

  - Refusals in this order: arguments, a game's `./oly`, no file, `dev`, not writable. Then read the version.
  - A game's `./oly` means `oly.env` is beside `$0` or beside the real file.
  - Never look `$0` up with `command -v`: for a pipe that finds `/bin/sh`. `is_launcher` is what makes a replacement safe.
  - `is_launcher` uses `tail -n 1 | grep -qxF`: bash warns about null bytes when `$(…)` reads a binary.
  - Download to `<real file>.oly-new` from `$release_url/download/v<version>/oly`. Remove it on failure and on `INT TERM HUP`, as `install_tools` does.

- [ ] **Step 4: Copy to enxame and run** `sh tools/oly/tests/launcher_test.sh`. Expected: exit 0, no `FAIL`.

- [ ] **Step 5: Update the docs.** `cli.md`: the row, a `### oly self-update` section with the refusals, and `self-update` among the commands that run outside a game. `errors.md`: one row per message. `CHANGELOG.md`: `### Added`.

- [ ] **Step 6: Commit** as `feat(oly): update the launcher that is running`

---

### Task 3: `oly upgrade` without a version

**Files:**
- Modify: `tools/oly/oly`, `games/enxame/oly`
- Test: `tools/oly/tests/launcher_test.sh`
- Docs: `docs/reference/cli.md`, `docs/reference/errors.md`, `docs/how-to/upgrade-the-engine.md`, `CHANGELOG.md`

**Interfaces:**
- Consumes: `is_newer` and `latest_version`.
- Produces: `oly upgrade [<version>]`.

- [ ] **Step 1: Write the failing tests** (latest is 0.2.0)

  - Game on 0.1.0: exit 0, `oly.env` pins 0.2.0, `./oly` is that version's launcher.
  - Game on 0.2.0 with its `./oly`: exit 0, stdout `already on 0.2.0`.
  - Game on 0.5.0: exit 64, stderr has `0.5.0`, `0.2.0` and `oly upgrade <version>`; `oly.env` and `./oly` unchanged.
  - The same game with `upgrade 0.2.0`: exit 0, so an explicit downgrade still works.
  - Outside a game: exit 64 with `not inside an Oly game`, even when the latest version cannot be read.

- [ ] **Step 2: Run** the launcher tests. Expected: `FAIL` on the new cases only.

- [ ] **Step 3: Implement** in `upgrade_command`. Find the game and its pin first, then read `latest_version` when there is no argument. Use the latest release in local mode too, not `default_version`. The rest of the function does not change.

- [ ] **Step 4: Copy to enxame and run** the launcher tests. Expected: exit 0, no `FAIL`.

- [ ] **Step 5: Update the docs.** Remove the `usage: oly upgrade <version>` row and add the newer-pin one. The how-to shows `./oly upgrade` first, then the form with a version. `CHANGELOG.md`: `### Added`.

- [ ] **Step 6: Commit** as `feat(oly): upgrade to the latest release by default`

---

### Task 4: The hand-over to the game's `./oly`

**Files:**
- Modify: `tools/oly/oly`, `games/enxame/oly`
- Test: `tools/oly/tests/launcher_test.sh`
- Docs: `docs/reference/cli.md` (`## The launcher`), `docs/explanation/architecture/publishing.md` (launcher section), `docs/explanation/architecture/decisions.md` (the two launcher rows), `docs/reference/glossary.md` (`launcher`), `CHANGELOG.md`

**Interfaces:**
- Produces: `is_game_launcher <game root>`, true when `$0` is `<game root>/oly`.

- [ ] **Step 1: Write the failing tests.** The game's `./oly` is a stub that prints `game-oly $0 | $*`; the global is `install_global`.

  - `build --docker "a b"` from a subfolder: stdout `game-oly <root>/oly | build --docker a b`.
  - No command, and `doctor`: both handed over. The stub exiting 7 makes the global exit 7.
  - `--version`: the global's version. `new demo --environment web`: run by the global. `upgrade 0.2.0`: run by the global, and the stub is replaced by the version's launcher.
  - Local mode: `platform` prints `linux-x64`, not the stub's line.
  - A game without `./oly`: the pinned version runs, as today.
  - A real `./oly` run as `sh ./oly`, as `sh oly`, and by absolute path from a subfolder: the pinned version's stub `spur` answers. Run each under `timeout 10`, so that a loop fails.
  - `./oly` as a symbolic link to the global, run through the global and through the link, under `timeout 10`: the pinned version answers.

- [ ] **Step 2: Run** the launcher tests. Expected: `FAIL` on the hand-over cases only.

- [ ] **Step 3: Implement.** After the `case` and `game_root=$(find_game_root)`, and before `pinned_version`: with a game root, no `OLY_ENGINE_DIR`, a file `<root>/oly` and not `is_game_launcher`, run `exec sh "$game_root/oly" "$@"`. `is_game_launcher` compares `${0##*/}` with `oly`, and `cd … && pwd -P` of `$0`'s folder with that of the root. It must not follow a link at `$0` itself: with `readlink -f`, a linked `./oly` never equals the game's and the hand-over loops. Record that reason in a comment.

- [ ] **Step 4: Copy to enxame and run** the launcher tests. Expected: exit 0, no `FAIL`.

- [ ] **Step 5: Update the docs** with the hand-over, its exceptions and their reasons (spec §6.2), and that the launcher keeps four commands of its own: `new`, `upgrade`, `self-update`, `--version`. `CHANGELOG.md`: `### Added`.

- [ ] **Step 6: Commit** as `feat(oly): run the game's own launcher from a global one`

---

### Task 5: The staged release test uses the new ways in

**Files:**
- Modify: `tools/release/staged_consumer_test.sh`, `.github/workflows/release.yml` (job `windows`)
- Docs: `docs/reference/contributor/commands.md` (`staged-test`), `docs/explanation/architecture/publishing.md` (consumer test)

- [ ] **Step 1: Change the script**

  - Main game: download `latest/download/oly` to `$work/bin/oly`, `chmod +x`, put `$work/bin` first on the `PATH`, and run `oly new "staged-$environment" --environment "$environment"` in `$work`. The existing `doctor`, `test`, `cmp` and repair checks stay on this game.
  - Inside that game, `oly platform` through the global exits 0. `oly self-update` from `$work` prints `already on $version`.
  - Vendored game: `mkdir "$work/vendored-$environment"`, `curl -fsSLO` the launcher there, `sh oly new . --environment "$environment"`. Its `oly` is `cmp`-equal to `$OLY_HOME/versions/$version/oly`, and `oly.env` exists.
  - The `pinned-$environment` game stays: it is the run through the pipe. Update the header comment.

- [ ] **Step 2: Add a step to the `windows` job**, before the consumer test. It creates `~/bin` and fails unless `bash -lc 'printf "%s\n" "$PATH"'` contains `$HOME/bin`. This settles spec §9 on a default Git Bash.

- [ ] **Step 3: Run** `./spur stage 0.2.0`, then `./spur staged-test 0.2.0 web` and `./spur staged-test 0.2.0 native`, one after the other: both use port 8766. Expected: both exit 0. The Windows job runs only in the release workflow; report it as not run.

- [ ] **Step 4: Update the docs and commit** as `test(release): create games with a global and a vendored oly`

---

### Task 6: The docs teach the install

**Files:**
- Modify: `README.md` (`## Create a game`), `docs/tutorials/1-create-the-game.md`, `docs/tutorials/web.md`, `docs/reference/cli.md` (`## The launcher`)

- [ ] **Step 1: Write the pages**

  - README and tutorial 1: the three commands of spec §5 (global), with `~/bin` on Git Bash. Show the check `command -v oly`, and the line `export PATH="$HOME/.local/bin:$PATH"` for the user to add when it prints nothing.
  - Then `oly doctor --environment native` and `oly new <game> --environment native`. Inside the game the pages keep `./oly`.
  - The vendored way (spec §5) comes after, as the alternative with nothing installed.
  - `web.md`: `oly doctor` and `oly new <game>-web`, with a link to the install in tutorial 1.
  - `cli.md`: both ways, uninstalling is deleting the file, and one sentence that the pipe still works. Remove "Nothing is installed first" from the README.

- [ ] **Step 2: Check.** `grep -rn "| sh -s" README.md docs --include='*.md' --exclude-dir=superpowers` prints only the line in `cli.md`. `./spur dev python3 -I tools/check_links.py --root .` exits 0; if git does not work in the worktree's container, run `python3 -I tools/check_links.py --root .` on the host.

- [ ] **Step 3: Final run.** In parallel on the host: every `tools/oly/tests/*_test.sh`. Then, one at a time: `./spur oly-tools-test`, `./spur release-test`, `./spur consumer-test native`, `./spur consumer-test web`. Expected: all exit 0. `cmp tools/oly/oly games/enxame/oly` prints nothing.

- [ ] **Step 4: Commit** as `docs: install oly once and create a game with it`
