# Oly — a global `oly`, a vendored `oly`, and `oly new` in any folder — design

Date: 2026-12-22. Written on `develop` at `7ffcd9d`.
Builds on `2026-11-23-repo-local-launcher-design.md`, which stays valid except for what §3 lists.

Marking: **[user decision]** was decided in the conversation; **[author decision]** was my choice during the design,
which the user may review; the rest follows from the two.

## 1. Intent

A game is created today by piping the launcher into `sh`:

```sh
curl -fsSL https://github.com/esliph/oly/releases/latest/download/oly | sh -s -- new <game> --environment native
```

The user finds this unprofessional as the way in. The goal is an `oly` command installed once per machine, and also an
`oly` downloaded into a project folder that creates the game in that same folder, or in another one
**[user decision]**.

## 2. Goals, non-goals, anti-goals

Goals:

- `oly` is installed globally by downloading one file into a folder on the `PATH`, as `spur` is **[user decision]**.
- The same file, downloaded into a folder, creates the game there: `sh oly new .`.
- `oly new` takes a name, `.` or a path.
- `oly self-update` updates the `oly` file that is running **[user decision]**.
- Inside a game, the global `oly` and `./oly` give the same result for the game's commands.

Non-goals:

- An `install.sh`, a package for a system package manager, or an uninstaller. Uninstalling is deleting the file.
- `oly self-update <version>`. The launcher is thin and runs the version each game pins, so an old one is rarely needed.
- A `--help` for the launcher outside a game. It is worth having once a global `oly` exists, but it is separate work.
- Moving `~/.oly/versions`, or changing local mode, `--docker` or the release assets.

Anti-goals (a failure even if it works):

- Any command that writes to a shell profile or to the `PATH`.
- A clone of a game that needs a step before `./oly` works.
- A game whose `./oly` and `OLY_VERSION` come from different releases after an `oly` command succeeds.
- `oly new` changing or deleting a file the user already had.

## 3. What this replaces

The November design removed the global install for two reasons: no change to the `PATH` or profile, and a clone that
works with no step before it. Both still hold here. What changes:

| November | Now |
|---|---|
| no global launcher | a global launcher, installed by hand with `curl -o` |
| `self-update` removed | `self-update` returns, for a launcher outside a game |
| "two ways to install" is an anti-goal | accepted: both ways are the same file at the same URL, so there is no second artefact to release |
| the pipe is the documented entry | the pipe keeps working, but the docs stop teaching it **[author decision]** |

## 4. Approaches

| | A. One file, downloaded with `curl` | B. `install.sh` that edits the profile | C. `install.sh` that only copies the file |
|---|---|---|---|
| Install command | longer: names the folder and runs `chmod` | shortest | short |
| Touches the profile | no | yes | no |
| Code to keep | none | a script with its own tests and release asset | the same, for a copy and a `PATH` check |
| `PATH` not set up | the docs show the line to add | handled | the script prints the line |

**Picked: A [user decision].** It is how `spur` is installed, and the release already publishes the file. B breaks an
anti-goal. C adds a script whose only gain over A is a shorter command.

**Revisit when** users outside the project often fail at the install step. C can be added later without changing
anything below.

## 5. What the user sees

Global, once per machine:

```sh
mkdir -p ~/.local/bin
curl -fsSL https://github.com/esliph/oly/releases/latest/download/oly -o ~/.local/bin/oly && chmod +x ~/.local/bin/oly
oly new my-game --environment native
```

On Git Bash the folder is `~/bin`. The docs show how to check that the folder is on the `PATH`, and the line to add when
it is not.

Vendored, with nothing installed:

```sh
mkdir my-game && cd my-game
curl -fsSLO https://github.com/esliph/oly/releases/latest/download/oly
sh oly new . --environment native
```

After that, `./oly` is the game's launcher, committed with it. With `sh oly new ../other-game` the downloaded file stays
where it is, and the new game gets its own copy.

## 6. Behaviour

### 6.1 `oly new <directory> --environment web|native [--name <name>] [--version <version>]`

`<directory>` is required: a name, `.`, or a relative or absolute path. A relative path starts at the folder where `oly`
was run. Missing parent folders are created.

**The game's name** is `--name`, or else the last part of the directory's absolute path. The existing rules apply to it
(`[a-z][a-z0-9-]*`, and no reserved target name). The error for a bad name taken from the folder suggests `--name`. The
name is checked before anything is created.

**A directory that exists** is accepted when no file `oly new` writes is already there:

- It lists every conflict, exits 64 and writes nothing. There is no `--force` **[author decision]**.
- In a web game, `package-lock.json` and `node_modules` count as conflicts, since `npm install` writes them.
- `oly` is not a conflict when it is a launcher, that is, a regular file whose last line is `# end of oly`. It is
  replaced by the launcher of the version the game pins. Any other `oly` is a conflict.
- A folder that is already a game always conflicts, on `oly.env`.
- This replaces today's `<name> already exists`, which refuses any existing folder.

**The template is prepared in a temporary folder** and copied into the directory only after the conflict check. Today
the placeholder pass rewrites every file under the game's folder; in a folder that already has files, that would rewrite
the user's own. The temporary folder is removed on success, failure and interruption.

`./oly` is replaced through a temporary file and `mv`, as `upgrade` does, because it may be the file that is running.

The path is handled by the `new` task, which belongs to a version. `oly new . --version 0.2.0` therefore runs the task
of 0.2.0 and fails with that version's name error. The docs state the first version that accepts a path.

### 6.2 The global `oly` inside a game

When the running file is not the game's `./oly` and that file exists, the launcher runs
`exec sh <game root>/oly "$@"`. Exceptions:

| Case | What happens | Why |
|---|---|---|
| `self-update` | the running file handles it | it is about that file |
| `new` | the running file handles it | it does not act on the current game |
| `--version` | the running file handles it | it answers which launcher is running |
| `upgrade` | the running file handles it **[author decision]** | it can repair a broken `./oly`, and an older `./oly` does not accept `upgrade` without a version |
| local mode (`OLY_ENGINE_DIR`) | no hand-over **[author decision]** | the checkout's launcher is the one being developed |
| the game has no `./oly` | the running file runs the pinned version, as today | a game made before `./oly` existed still works |

"The running file is the game's `./oly`" compares the resolved folder of `$0` with the resolved game root, and the file
name with `oly`. The hand-over always passes `<game root>/oly` as `$0`, so it cannot loop.

### 6.3 `oly self-update`

It replaces the running file with the launcher of the latest release:

1. Find the running file from `$0`, following a symbolic link to the real file.
2. Refuse the cases in the table below.
3. Read the latest version. When it is the running version, print `already on <version>` and stop.
4. Download `download/v<version>/oly` to a temporary file in the same folder. Using the versioned URL keeps the file and
   the version just read on the same release.
5. Check that the copy parses and ends with `# end of oly`, make it executable, and `mv` it over the running file.
6. Print `oly <old> -> <new>`.

A failure at any step leaves the running file as it was and removes the temporary one.

| Refused | Exit | Message says |
|---|---|---|
| the running file is a game's `./oly` (`oly.env` beside it) **[author decision]** | 64 | use `./oly upgrade`, which moves the launcher and the engine together |
| there is no file: `curl … \| sh` | 64 | download `oly` to a file first |
| the running file is version `dev`, from a checkout | 64 | update the checkout with Git |
| the folder is not writable | 1 | the path that could not be written |

The first row exists because `upgrade` treats a `./oly` that differs from the pinned version's launcher as damaged and
restores it. Updating only `./oly` would be undone by the next `./oly upgrade <pinned version>`.

### 6.4 `oly upgrade [<version>]`

Without a version, it uses the latest release. When the game pins a version newer than the latest, it stops with exit 64
and asks for an explicit version, so it never downgrades silently. The comparison uses `sort -V`, as `release.yml` does.
With a version, nothing changes.

## 7. Where it changes

| Where | Change |
|---|---|
| `tools/oly/oly` | the hand-over, `self-update`, `upgrade` without a version. The download check is shared by `self-update` and `replace_launcher` |
| `tools/oly/Spurfile`, `new` | the directory, `--name`, the conflict check, the temporary folder |
| `games/enxame/oly` | the same launcher as `tools/oly/oly` |
| `README.md`, `docs/tutorials/1-create-the-game.md`, `docs/tutorials/web.md` | the global install, then `oly new`; the vendored way as the alternative |
| `docs/reference/cli.md`, `docs/reference/errors.md` | the new forms, options and messages |
| `docs/how-to/upgrade-the-engine.md` | `upgrade` without a version |
| `docs/explanation/architecture/publishing.md` | the launcher's own commands and the hand-over |
| `CHANGELOG.md`, `## Unreleased` | the additions, and the changed rule for an existing folder |

The release assets and the template do not change.

## 8. Validation

`tools/oly/tests/new_test.sh`:

- a name, `.`, a relative path, an absolute path, and a path with a space;
- `--name`, and a bad folder name with and without it;
- a folder with unrelated files, one of them holding the text `@GAME_NAME@`: every file stays byte for byte the same;
- a folder with two conflicts: both are listed and nothing is written;
- `oly` as a launcher is replaced; any other `oly` is a conflict.

`tools/oly/tests/launcher_test.sh`:

- the hand-over, each exception of §6.2, and no loop when `./oly` runs itself;
- `self-update`: success, already on the latest, through a symbolic link, a cut download, and each refusal of §6.3;
- `upgrade` without a version: to the latest, already on it, and a game that pins a newer one.

`tools/release/staged_consumer_test.sh` creates one game with a launcher downloaded into a folder on the `PATH`, and one
with `sh oly new .`. It keeps one run through the pipe, which still works. It runs on Linux and in the `windows` job.

## 9. Left to the builder

- The exact wording of messages, following `docs/reference/errors.md`.
- How the list of files `oly new` writes is built, as long as it comes from the template and is not a second list to
  keep in step.
- To confirm on Windows: `~/bin` is on the `PATH` of a default Git Bash.
