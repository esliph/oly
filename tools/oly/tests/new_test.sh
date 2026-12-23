. "$(dirname "$0")/assert.sh"

work=$(mktemp -d)
trap 'rm -rf "$logs" "$work"' EXIT

no_placeholder_left() {
  ! grep -rEq '@[A-Z_]+@' "$1"
}

has_line() {
  grep -qxF -- "$1" "$2"
}

run_task "$work" new meu-jogo --environment native

check "native game: exit 0" exit_is 0
check "native game: oly.env has the target" has_line OLY_GAME=meu_jogo "$work/meu-jogo/oly.env"
check "native game: oly.env has the environment" has_line OLY_ENVIRONMENT=native "$work/meu-jogo/oly.env"
check "native game: oly.env has the version" has_line OLY_VERSION=0.1.0 "$work/meu-jogo/oly.env"
check "native game: oly.env has the game's own version" has_line OLY_GAME_VERSION=0.1.0 "$work/meu-jogo/oly.env"
check "native game: .gitignore ignores dist/" has_line "dist/" "$work/meu-jogo/.gitignore"
check "native game: the schema is renamed" test -f "$work/meu-jogo/meu-jogo.oly"
check "native game: no placeholder is left" no_placeholder_left "$work/meu-jogo"
check "native game: .gitignore exists" test -f "$work/meu-jogo/.gitignore"
check "native game: the CI workflow exists" test -f "$work/meu-jogo/.github/workflows/ci.yml"
check "native game: ./oly is the checkout's launcher" cmp -s "$work/meu-jogo/oly" "$repository/tools/oly/oly"
check "native game: ./oly is executable" test -x "$work/meu-jogo/oly"
check "native game: .gitattributes pins the launcher to LF" has_line "oly text eol=lf" "$work/meu-jogo/.gitattributes"
check "native game: gitattributes is renamed" test ! -e "$work/meu-jogo/gitattributes"

created() {
  exit_is 0 && has_line "OLY_GAME=$2" "$1/oly.env" && no_placeholder_left "$1"
}

# snapshot <directory>: every path and the content of every file, to prove a refused `oly new` wrote nothing.
snapshot() {
  (cd "$1" && find . | LC_ALL=C sort && find . -type f -exec cksum {} + | LC_ALL=C sort)
}

wrote_nothing() {
  [ "$(snapshot "$1")" = "$before" ]
}

# refused <directory> <description>: the last run exited 64 and left the directory as `before` recorded it.
refused() {
  check "$2: exit 64" exit_is 64
  check "$2: writes nothing" wrote_nothing "$1"
}

listed() {
  grep -qxF -- "  $1" "$logs/err"
}

mkdir "$work/dot-game" "$work/from"
run_task "$work/dot-game" new . --environment native

check "dot: a game in the current folder" created "$work/dot-game" dot_game
check "dot: the schema takes the folder's name" test -f "$work/dot-game/dot-game.oly"

run_task "$work" new parents/deep/my-game --environment native

check "relative path: missing parents are created" created "$work/parents/deep/my-game" my_game

run_task "$work/from" new ../sibling-game --environment native

check "path through ..: the sibling folder" created "$work/sibling-game" sibling_game

run_task "$work" new slash-game/ --environment native

check "trailing slash: the game" created "$work/slash-game" slash_game

run_task "$work/from" new "$work/absolute-game" --environment native

check "absolute path: the game" created "$work/absolute-game" absolute_game

run_task "$work" new "$work/with space/my-game" --environment native

check "path with a space: the game" created "$work/with space/my-game" my_game

run_task "$work" new "$work/My Game" --environment native

check "bad folder name: exit 64" exit_is 64
check "bad folder name: message" stderr_has "game name must match [a-z][a-z0-9-]*: My Game"
check "bad folder name: suggests --name" stderr_has "--name"
check "bad folder name: no folder" test ! -e "$work/My Game"

run_task "$work" new "$work/My Game" --name my-game --environment native

check "--name: the game" created "$work/My Game" my_game
check "--name: the schema takes the name" test -f "$work/My Game/my-game.oly"

mkdir "$work/from/test"
before=$(snapshot "$work/from/test")
run_task "$work/from/test" new . --environment native

refused "$work/from/test" "reserved folder name"
check "reserved folder name: suggests --name" stderr_has "--name"

run_task "$work" new missing/parents/Bad_Name --environment native

check "bad name in a path: exit 64" exit_is 64
check "bad name in a path: no parent is created" test ! -e "$work/missing"

run_task "$work" new other-game --environment native --name

check "--name without a value: exit 64" exit_is 64
check "--name without a value: message" stderr_has "--name needs a value"

run_task "$work" new other-game --environment native --name ""

check "empty --name: exit 64" exit_is 64
check "empty --name: message" stderr_has "--name needs a value"
check "--name without a value: no folder" test ! -e "$work/other-game"

mkdir -p "$work/notes-game/native"
printf 'mine @GAME_NAME@\n' > "$work/notes-game/notes.txt"
printf 'mine @GAME_NAME@ too\n' > "$work/notes-game/native/notes.txt"
cp "$work/notes-game/notes.txt" "$work/notes.kept"
cp "$work/notes-game/native/notes.txt" "$work/native-notes.kept"
run_task "$work" new notes-game --environment native

check "folder with files: exit 0" exit_is 0
check "folder with files: the user's file is unchanged" cmp -s "$work/notes-game/notes.txt" "$work/notes.kept"
check "folder with files: the user's nested file is unchanged" cmp -s "$work/notes-game/native/notes.txt" "$work/native-notes.kept"
check "folder with files: no placeholder is left" test -z "$(grep -rlE --exclude=notes.txt '@[A-Z_]+@' "$work/notes-game")"

mkdir -p "$work/taken-game/native"
printf 'mine\n' > "$work/taken-game/oly.env"
printf 'mine\n' > "$work/taken-game/native/systems.hpp"
before=$(snapshot "$work/taken-game")
run_task "$work" new taken-game --environment native

refused "$work/taken-game" "two conflicts"
check "two conflicts: oly.env is listed" listed oly.env
check "two conflicts: native/systems.hpp is listed" listed native/systems.hpp

mkdir "$work/flat-game"
printf 'mine\n' > "$work/flat-game/native"
before=$(snapshot "$work/flat-game")
run_task "$work" new flat-game --environment native

refused "$work/flat-game" "a file where the template has a folder"
check "a file where the template has a folder: listed" listed native

mkdir "$work/dangling-game"
ln -s "$work/nowhere" "$work/dangling-game/CMakeLists.txt"
before=$(snapshot "$work/dangling-game")
run_task "$work" new dangling-game --environment native

refused "$work/dangling-game" "dangling link"

printf 'mine\n' > "$work/a-file"
run_task "$work" new a-file --environment native

check "target is a file: exit 64" exit_is 64
check "target is a file: message" stderr_has "is not a directory"

mkdir -p "$work/locked-game/node_modules"
printf 'mine\n' > "$work/locked-game/package-lock.json"
before=$(snapshot "$work/locked-game")
run_task "$work" new locked-game --environment web

refused "$work/locked-game" "web leftovers"
check "web leftovers: package-lock.json is listed" listed package-lock.json
check "web leftovers: node_modules is listed" listed node_modules

mkdir "$work/vendored-game"
sed '$i # an older copy' "$repository/tools/oly/oly" > "$work/vendored-game/oly"
run_task "$work/vendored-game" new . --environment native

check "a launcher in the folder: exit 0" exit_is 0
check "a launcher in the folder: replaced by the version's" cmp -s "$work/vendored-game/oly" "$repository/tools/oly/oly"
check "a launcher in the folder: executable" test -x "$work/vendored-game/oly"

mkdir "$work/own-oly-game" "$work/folder-oly-game" "$work/linked-oly-game"
printf 'mine\n' > "$work/own-oly-game/oly"
mkdir "$work/folder-oly-game/oly"
ln -s "$repository/tools/oly/oly" "$work/linked-oly-game/oly"

# Not "game": run_task sets that name.
for target in own-oly-game folder-oly-game linked-oly-game; do
  before=$(snapshot "$work/$target")
  run_task "$work" new "$target" --environment native

  refused "$work/$target" "$target"
  check "$target: oly is listed" listed oly
done

mkdir "$work/stub-ok" "$work/stub-fail" "$work/stub-kill" "$work/tmp"
printf '#!/bin/sh\nmkdir -p node_modules\n' > "$work/stub-ok/npm"
printf '#!/bin/sh\nexit 1\n' > "$work/stub-fail/npm"
printf '#!/bin/sh\nkill -TERM "$PPID"\n' > "$work/stub-kill/cp"
chmod +x "$work/stub-ok/npm" "$work/stub-fail/npm" "$work/stub-kill/cp"

# run_stubbed <stub folder> <task arguments...>: run_task from $work with the stubs first on PATH and its own TMPDIR.
run_stubbed() {
  saved_path=$PATH
  PATH=$1:$PATH
  shift
  export TMPDIR="$work/tmp"
  run_task "$work" "$@"
  unset TMPDIR
  PATH=$saved_path
}

tmp_is_empty() {
  [ -z "$(ls -A "$work/tmp")" ]
}

run_stubbed "$work/stub-ok" new web-game --environment web

check "web game: exit 0" exit_is 0
check "web game: npm install is recorded" grep -q ' pinned$' "$work/web-game/node_modules/.oly-install"
check "web game: no placeholder is left" no_placeholder_left "$work/web-game"
check "temporary folder: removed after a success" tmp_is_empty

run_stubbed "$work/stub-fail" new broken-web-game --environment web

check "npm fails: exit 1" exit_is 1
check "npm fails: says how to continue" stderr_has "./oly sync"
check "npm fails: the files stay" test -f "$work/broken-web-game/oly.env"

run_stubbed "$work/stub-ok" new notes-game --environment native

check "temporary folder: removed after a conflict" tmp_is_empty

run_stubbed "$work/stub-kill" new killed-game --environment native

check "interrupted: exit 1" exit_is 1
check "interrupted: no game folder" test ! -e "$work/killed-game"
check "temporary folder: removed after an interruption" tmp_is_empty

mkdir "$work/spare-game" "$work/linked-spare-game"
printf 'mine\n' > "$work/spare-game/oly.oly-new"
printf 'mine\n' > "$work/outside"
ln -s "$work/outside" "$work/linked-spare-game/oly.oly-new"

run_task "$work" new spare-game --environment native

check "a file named oly.oly-new: exit 0" exit_is 0
check "a file named oly.oly-new: unchanged" has_line mine "$work/spare-game/oly.oly-new"
check "a file named oly.oly-new: no temporary file is left" test -z "$(find "$work/spare-game" -name '.oly-new.*')"

run_task "$work" new linked-spare-game --environment native

check "a link named oly.oly-new: exit 0" exit_is 0
check "a link named oly.oly-new: the linked file is unchanged" has_line mine "$work/outside"
check "a link named oly.oly-new: ./oly is a file" test ! -L "$work/linked-spare-game/oly"

# Root writes into a folder without write permission.
if [ "$(id -u)" -ne 0 ]; then
  mkdir -p "$work/shut-game/desktop"
  chmod a-w "$work/shut-game/desktop"
  run_task "$work" new shut-game --environment native
  chmod u+w "$work/shut-game/desktop"

  check "a file cannot be copied: exit 1" exit_is 1
  check "a file cannot be copied: message" stderr_has "could not copy the game into $work/shut-game"
  check "a file cannot be copied: says to clean up" stderr_has "delete what oly new wrote there"
  check "a file cannot be copied: not reported as created" test ! -s "$logs/out"
fi

tools=$work/tools
work_pinned=$work/pinned
mkdir -p "$tools" "$work_pinned"
cp -R "$repository/templates/game" "$tools/template"
sed "s/^OLY_LAUNCHER_VERSION=.*/OLY_LAUNCHER_VERSION=0.1.0/" "$repository/tools/oly/oly" > "$tools/oly"

TEST_ENGINE_DIR= TEST_TOOLS_DIR=$tools run_task "$work_pinned" new pinned-game --environment native

check "pinned game: exit 0" exit_is 0
check "pinned game: ./oly is the version's launcher" cmp -s "$work_pinned/pinned-game/oly" "$tools/oly"
check "pinned game: ./oly is executable" test -x "$work_pinned/pinned-game/oly"

work_bad=$(mktemp -d)
trap 'rm -rf "$logs" "$work" "$work_bad"' EXIT

run_task "$work_bad" new Meu_Jogo --environment native

check "bad name: exit 64" exit_is 64
check "bad name: message" stderr_has "game name must match [a-z][a-z0-9-]*: Meu_Jogo"
check "bad name: no folder" test -z "$(ls "$work_bad")"

for reserved in test all clean help install package oly oly-ecs; do
  run_task "$work_bad" new "$reserved" --environment native

  check "reserved name $reserved: exit 64" exit_is 64
  check "reserved name $reserved: message" stderr_has "is a CMake or engine target name"
  check "reserved name $reserved: no folder" test -z "$(ls "$work_bad")"
done

run_task "$work_bad" new meu-jogo

check "no environment: exit 64" exit_is 64
check "no environment: message" stderr_has "--environment is web or native"
check "no environment: no folder" test -z "$(ls "$work_bad")"

TEST_VERSION=
run_task "$work_bad" new meu-jogo --environment native
unset TEST_VERSION

check "no version: exit 64" exit_is 64
check "no version: message" stderr_has "OLY_VERSION is not set"
check "no version: no folder" test -z "$(ls "$work_bad")"

run_task "$work_bad" platform

check "platform on Linux" stdout_is linux-x64

finish
