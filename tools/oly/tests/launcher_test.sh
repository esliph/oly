. "$(dirname "$0")/assert.sh"
. "$(dirname "$0")/fake_release.sh"

launcher=$repository/tools/oly/oly
work=$(mktemp -d)
home=$work/home
tree=$work/release
trap 'rm -rf "$logs" "$work"' EXIT

add_release "$tree" 0.1.0
set_latest "$tree" 0.1.0

# make_game <name> <version>: a folder with an oly.env, the way `oly new` leaves one.
make_game() {
  mkdir -p "$work/$1"
  printf 'OLY_VERSION=%s\nOLY_ENVIRONMENT=native\nOLY_GAME=%s\nOLY_RUNNER=host\n' "$2" "$1" > "$work/$1/oly.env"
}

# run_oly <directory> <arguments...>: runs the launcher from the directory; LOCAL_ENGINE turns local mode on.
run_oly() {
  directory=$1
  shift
  status=0

  if [ -n "${LOCAL_ENGINE:-}" ]; then
    (cd "$directory" && env OLY_ENGINE_DIR="$LOCAL_ENGINE" OLY_HOME="$home" OLY_RELEASE_URL="file://$tree" sh "$launcher" "$@") > "$logs/out" 2> "$logs/err" || status=$?
  else
    (cd "$directory" && env -u OLY_ENGINE_DIR OLY_HOME="$home" OLY_RELEASE_URL="file://$tree" sh "$launcher" "$@") > "$logs/out" 2> "$logs/err" || status=$?
  fi
}

versions_are() {
  [ "$(ls -A "$home/versions" 2> /dev/null | tr '\n' ' ')" = "$1" ]
}

mkdir "$work/empty"
run_oly "$work/empty" build

check "outside a game: exit 64" exit_is 64
check "outside a game: message" stderr_has "not inside an Oly game: no oly.env in $work/empty or above"

make_game game 0.1.0
mkdir -p "$work/game/a/b"
run_oly "$work/game/a/b" build --docker

check "nested folder: exit 0" exit_is 0
check "nested folder: tools, version and arguments" stdout_is "tools=$home/versions/0.1.0 version=0.1.0 args=-f $home/versions/0.1.0/Spurfile -C $work/game build --docker"
check "nested folder: only the version is installed" versions_are "0.1.0 "

rm "$tree/download/v0.1.0/oly-tools-0.1.0-linux-x64.tar.gz"
run_oly "$work/game" build

check "cached version: exit 0 without the archive" exit_is 0

make_game missing 9.9.9
run_oly "$work/missing" build

check "missing version: exit 1" exit_is 1
check "missing version: message names the URL" stderr_has "file://$tree/download/v9.9.9/oly-tools-9.9.9-linux-x64.tar.gz"
check "missing version: nothing is left behind" versions_are "0.1.0 "

mkdir -p "$tree/download/v0.3.0"
printf 'not an archive\n' > "$tree/download/v0.3.0/oly-tools-0.3.0-linux-x64.tar.gz"
make_game corrupt 0.3.0
run_oly "$work/corrupt" build

check "corrupt archive: exit 1" exit_is 1
check "corrupt archive: message" stderr_has "could not install oly-tools 0.3.0"
check "corrupt archive: nothing is left behind" versions_are "0.1.0 "

mkdir -p "$tree/download/v0.4.0"
tar -czf "$tree/download/v0.4.0/oly-tools-0.4.0-linux-x64.tar.gz" -C "$work/game" oly.env
make_game incomplete 0.4.0
run_oly "$work/incomplete" build

check "archive without spur: exit 1" exit_is 1
check "archive without spur: nothing is left behind" versions_are "0.1.0 "

make_game pinned-elsewhere 9.9.9
LOCAL_ENGINE=$repository
run_oly "$work/pinned-elsewhere" platform

check "local mode: exit 0" exit_is 0
check "local mode: runs the checkout's tasks" stdout_is linux-x64
check "local mode: installs nothing" versions_are "0.1.0 "

LOCAL_ENGINE=

run_oly "$work/empty" --version

check "version outside a game: exit 0" exit_is 0
check "version outside a game: one line" stdout_is "oly dev"

run_oly "$work/game" --version

check "version in a game: launcher and engine" stdout_is "oly dev
engine 0.1.0 (oly.env)"

LOCAL_ENGINE=$repository
run_oly "$work/game" --version

check "version in a game, local mode: names the checkout" stdout_is "oly dev
engine $repository (local)"

LOCAL_ENGINE=

add_release "$tree" 0.2.0

run_oly "$work/empty" new demo --environment web

check "new: exit 0" exit_is 0
check "new: runs the latest version in the current folder" stdout_is "tools=$home/versions/0.1.0 version=0.1.0 args=-f $home/versions/0.1.0/Spurfile -C $work/empty new demo --environment web"

run_oly "$work/empty" new demo --environment web --version 0.2.0

check "new --version: exit 0" exit_is 0
check "new --version: runs that version without the option" stdout_is "tools=$home/versions/0.2.0 version=0.2.0 args=-f $home/versions/0.2.0/Spurfile -C $work/empty new demo --environment web"

# make_web_game <name> <version>: a game with package.json, the way a web game has it.
make_web_game() {
  make_game "$1" "$2"
  cat > "$work/$1/package.json" << JSON
{
  "dependencies": {
    "@oly/core": "$tree/download/v$2/oly-core-$2.tgz",
    "@oly/web-host": "$tree/download/v$2/oly-web-host-$2.tgz"
  }
}
JSON
}

make_web_game web 0.1.0
run_oly "$work/web" upgrade 0.2.0

check "upgrade web: exit 0" exit_is 0
check "upgrade web: oly.env pins the new version" grep -qxF OLY_VERSION=0.2.0 "$work/web/oly.env"
check "upgrade web: package.json names only the new version" grep -q 0.2.0 "$work/web/package.json"
check "upgrade web: package.json lost the old version" test -z "$(grep 0.1.0 "$work/web/package.json")"
check "upgrade web: both tarballs moved" test "$(grep -c "v0.2.0/oly-.*-0.2.0.tgz" "$work/web/package.json")" -eq 2
check "upgrade web: runs sync of the new version" stdout_is "tools=$home/versions/0.2.0 version=0.2.0 args=-f $home/versions/0.2.0/Spurfile -C $work/web sync"
check "upgrade web: ./oly is the version's launcher" cmp -s "$work/web/oly" "$home/versions/0.2.0/oly"
check "upgrade web: ./oly is executable" test -x "$work/web/oly"

make_game native 0.1.0
run_oly "$work/native" upgrade 0.2.0

check "upgrade native: exit 0" exit_is 0
check "upgrade native: oly.env pins the new version" grep -qxF OLY_VERSION=0.2.0 "$work/native/oly.env"
check "upgrade native: no package.json is created" test ! -e "$work/native/package.json"
check "upgrade native: no sync" test -z "$(grep sync "$logs/out")"
check "upgrade native: creates the missing ./oly" cmp -s "$work/native/oly" "$home/versions/0.2.0/oly"
check "upgrade native: ./oly prints its version" test "$(sh "$work/native/oly" --version | head -n 1)" = "oly 0.2.0"

make_web_game same 0.1.0
cp "$work/same/oly.env" "$work/same-oly.env"
cp "$work/same/package.json" "$work/same-package.json"
cp "$home/versions/0.1.0/oly" "$work/same/oly"
cp "$work/same/oly" "$work/same-oly"
run_oly "$work/same" upgrade 0.1.0

check "upgrade same version: exit 0" exit_is 0
check "upgrade same version: message" stdout_is "already on 0.1.0"
check "upgrade same version: oly.env unchanged" cmp -s "$work/same/oly.env" "$work/same-oly.env"
check "upgrade same version: package.json unchanged" cmp -s "$work/same/package.json" "$work/same-package.json"
check "upgrade same version: ./oly unchanged" cmp -s "$work/same/oly" "$work/same-oly"

run_oly "$work/empty" upgrade 0.2.0

check "upgrade outside a game: exit 64" exit_is 64

run_oly "$work/native" upgrade 9.9.9

check "upgrade to a missing version: exit 1" exit_is 1
check "upgrade to a missing version: oly.env unchanged" grep -qxF OLY_VERSION=0.2.0 "$work/native/oly.env"
check "upgrade to a missing version: ./oly unchanged" cmp -s "$work/native/oly" "$home/versions/0.2.0/oly"

make_game nested-clean 0.1.0
mkdir -p "$work/nested-clean/build" "$work/nested-clean/a/b/build"
LOCAL_ENGINE=$repository
run_oly "$work/nested-clean/a/b" clean
LOCAL_ENGINE=

check "task from a subfolder: exit 0" exit_is 0
check "task from a subfolder: runs at the game root" test ! -e "$work/nested-clean/build"
check "task from a subfolder: leaves the subfolder alone" test -d "$work/nested-clean/a/b/build"

make_game quoted-pin '"0.1.0"'
run_oly "$work/quoted-pin" build

check "quoted pin: exit 64" exit_is 64
check "quoted pin: message" stderr_has "is not a valid version"

run_oly "$work/quoted-pin" --version

check "quoted pin, --version: exit 64" exit_is 64

mkdir "$work/no-pin"
printf 'OLY_ENVIRONMENT=native\n' > "$work/no-pin/oly.env"
run_oly "$work/no-pin" build

check "no pin: exit 64" exit_is 64

run_oly "$work/no-pin" --version

check "no pin, --version: exit 64" exit_is 64

add_release "$tree" 0.5.0
make_game half-installed 0.5.0
mkdir -p "$home/versions/0.5.0"
run_oly "$work/half-installed" build

check "version folder without spur: exit 0" exit_is 0
check "version folder without spur: reinstalled" test -f "$home/versions/0.5.0/spur"

make_web_game out-of-step 0.2.0
sed -i 's/0\.2\.0/0.1.0/g' "$work/out-of-step/package.json"
run_oly "$work/out-of-step" upgrade 0.2.0

check "upgrade with package.json behind oly.env: exit 0" exit_is 0
check "upgrade with package.json behind oly.env: package.json follows" test "$(grep -c "v0.2.0/oly-.*-0.2.0.tgz" "$work/out-of-step/package.json")" -eq 2
check "upgrade with package.json behind oly.env: runs sync" stdout_is "tools=$home/versions/0.2.0 version=0.2.0 args=-f $home/versions/0.2.0/Spurfile -C $work/out-of-step sync"

make_game local-upgrade 0.1.0
LOCAL_ENGINE=$repository
run_oly "$work/local-upgrade" upgrade 9.9.9
LOCAL_ENGINE=

check "local-mode upgrade to a missing version: exit 1" exit_is 1
check "local-mode upgrade to a missing version: oly.env unchanged" grep -qxF OLY_VERSION=0.1.0 "$work/local-upgrade/oly.env"

mkdir "$work/engine-without-version"
LOCAL_ENGINE=$work/engine-without-version
run_oly "$work/empty" new demo --environment native
LOCAL_ENGINE=

check "local-mode new without a checkout version: exit 1" exit_is 1
check "local-mode new without a checkout version: message" stderr_has "could not read the version"

make_game repair 0.1.0
cp "$home/versions/0.1.0/oly" "$work/repair/oly"
printf '# edited\n' >> "$work/repair/oly"
launcher=$work/repair/oly
run_oly "$work/repair" upgrade 0.1.0
launcher=$repository/tools/oly/oly

check "repair from the game's own launcher: exit 0" exit_is 0
check "repair from the game's own launcher: not reported as current" test "$(cat "$logs/out")" != "already on 0.1.0"
check "repair from the game's own launcher: ./oly is the version's launcher" cmp -s "$work/repair/oly" "$home/versions/0.1.0/oly"
check "repair from the game's own launcher: no temporary file is left" test ! -e "$work/repair/oly.oly-new"

make_game lost 0.1.0
run_oly "$work/lost" upgrade 0.1.0

check "lost launcher, same version: exit 0" exit_is 0
check "lost launcher, same version: ./oly is back" cmp -s "$work/lost/oly" "$home/versions/0.1.0/oly"

add_release "$tree" 0.6.0 truncated
make_game cut 0.1.0
cp "$home/versions/0.1.0/oly" "$work/cut/oly"
cp "$work/cut/oly" "$work/cut-oly"
run_oly "$work/cut" upgrade 0.6.0

check "truncated launcher: exit 1" exit_is 1
check "truncated launcher: message" stderr_has "could not replace"
check "truncated launcher: the old ./oly stays" cmp -s "$work/cut/oly" "$work/cut-oly"
check "truncated launcher: oly.env unchanged" grep -qxF OLY_VERSION=0.1.0 "$work/cut/oly.env"
check "truncated launcher: no temporary file is left" test ! -e "$work/cut/oly.oly-new"

add_release "$tree" 0.7.0 no-launcher
make_game old 0.1.0
cp "$home/versions/0.1.0/oly" "$work/old/oly"
cp "$work/old/oly" "$work/old-oly"
cp "$work/old/oly.env" "$work/old-oly.env"
run_oly "$work/old" upgrade 0.7.0

check "version without a launcher: exit 1" exit_is 1
check "version without a launcher: message" stderr_has "has no launcher"
check "version without a launcher: ./oly unchanged" cmp -s "$work/old/oly" "$work/old-oly"
check "version without a launcher: oly.env unchanged" cmp -s "$work/old/oly.env" "$work/old-oly.env"

global=$work/bin/oly

# run_as <launcher> <directory> <arguments...>: run_oly with another launcher than the checkout's.
run_as() {
  launcher=$1
  shift
  run_oly "$@"
  launcher=$repository/tools/oly/oly
}

# run_piped <directory> <launcher> <arguments...>: the launcher arrives on stdin, as from `curl | sh`.
run_piped() {
  directory=$1
  script=$2
  shift 2
  status=0
  (cd "$directory" && env -u OLY_ENGINE_DIR OLY_HOME="$home" OLY_RELEASE_URL="file://$tree" sh -s -- "$@" < "$script") > "$logs/out" 2> "$logs/err" || status=$?
}

keep() {
  cp "$1" "$work/kept"
}

# unchanged <file>: the file is what `keep <file>` recorded.
unchanged() {
  cmp -s "$1" "$work/kept" && no_temporary "$(dirname "$1")"
}

# no_temporary <folder>: the launcher left no temporary file in it, whether oly.oly-new or a mktemp .oly-new.XXXXXX.
no_temporary() {
  [ -z "$(find "$1" -maxdepth 1 -name '*.oly-new*')" ]
}

set_latest "$tree" 0.2.0

install_global "$global" 0.1.0
run_as "$global" "$work/empty" self-update

check "self-update: exit 0" exit_is 0
check "self-update: names both versions" stdout_is "oly 0.1.0 -> 0.2.0"
check "self-update: the file is the latest launcher" cmp -s "$global" "$tree/download/v0.2.0/oly"
check "self-update: the file is executable" test -x "$global"
check "self-update: no temporary file is left" no_temporary "$work/bin"

keep "$global"
run_as "$global" "$work/empty" self-update

check "self-update on the latest: exit 0" exit_is 0
check "self-update on the latest: message" stdout_is "already on 0.2.0"
check "self-update on the latest: unchanged" unchanged "$global"

install_global "$global" 9.0.0
keep "$global"
run_as "$global" "$work/empty" self-update

check "self-update of a newer launcher: exit 0" exit_is 0
check "self-update of a newer launcher: message" grep -qF "newer than the latest release 0.2.0" "$logs/out"
check "self-update of a newer launcher: unchanged" unchanged "$global"

install_global "$work/real/oly" 0.1.0
mkdir "$work/links"
ln -s "$work/real/oly" "$work/links/oly"
run_as "$work/links/oly" "$work/empty" self-update

check "self-update through a link: exit 0" exit_is 0
check "self-update through a link: the real file is updated" cmp -s "$work/real/oly" "$tree/download/v0.2.0/oly"
check "self-update through a link: the link stays" test -L "$work/links/oly"

make_game stubbed 0.1.0
printf '#!/bin/sh\necho game-oly\n' > "$work/stubbed/oly"
keep "$work/stubbed/oly"
install_global "$global" 0.1.0
run_as "$global" "$work/stubbed" self-update

check "self-update inside a game: the running file is updated" cmp -s "$global" "$tree/download/v0.2.0/oly"
check "self-update inside a game: ./oly unchanged" unchanged "$work/stubbed/oly"

for bad in 0.6.0 0.7.0; do
  set_latest "$tree" "$bad"
  install_global "$global" 0.1.0
  keep "$global"
  run_as "$global" "$work/empty" self-update

  check "self-update to the broken $bad: exit 1" exit_is 1
  check "self-update to the broken $bad: message" stderr_has "could not replace $global"
  check "self-update to the broken $bad: unchanged" unchanged "$global"
done

printf '<html>\n' > "$tree/latest/download/VERSION"
install_global "$global" 0.1.0
keep "$global"
run_as "$global" "$work/empty" self-update

check "self-update with a bad VERSION: exit 64" exit_is 64
check "self-update with a bad VERSION: message" stderr_has "is not a valid version"
check "self-update with a bad VERSION: unchanged" unchanged "$global"

set_latest "$tree" 0.2.0

run_as "$global" "$work/empty" self-update 0.2.0

check "self-update with an argument: exit 64" exit_is 64
check "self-update with an argument: usage" stderr_has "usage: oly self-update"
check "self-update with an argument: unchanged" unchanged "$global"

make_game own 0.1.0
install_global "$work/own/oly" 0.1.0
keep "$work/own/oly"
run_as "$work/own/oly" "$work/own" self-update

check "self-update of a game's ./oly: exit 64" exit_is 64
check "self-update of a game's ./oly: points to upgrade" stderr_has "./oly upgrade"
check "self-update of a game's ./oly: unchanged" unchanged "$work/own/oly"

make_game linked 0.1.0
ln -s "$global" "$work/linked/oly"
keep "$global"
run_as "$work/linked/oly" "$work/linked" self-update

check "self-update of a ./oly linked to the global: exit 64" exit_is 64
check "self-update of a ./oly linked to the global: global unchanged" unchanged "$global"

run_piped "$work/empty" "$global" self-update

check "self-update through a pipe: exit 64" exit_is 64
check "self-update through a pipe: message" stderr_has "download oly"

mkdir "$work/pipe-folder"
printf 'mine\n' > "$work/pipe-folder/sh"
keep "$work/pipe-folder/sh"
run_piped "$work/pipe-folder" "$global" self-update

check "piped beside a file named sh: exit 64" exit_is 64
check "piped beside a file named sh: unchanged" unchanged "$work/pipe-folder/sh"

run_oly "$work/empty" self-update

check "self-update of a checkout: exit 64" exit_is 64
check "self-update of a checkout: message" stderr_has "Git"

# Root writes into a folder without write permission.
if [ "$(id -u)" -ne 0 ]; then
  install_global "$work/locked/oly" 0.1.0
  keep "$work/locked/oly"
  chmod a-w "$work/locked"
  run_as "$work/locked/oly" "$work/empty" self-update
  chmod u+w "$work/locked"

  check "self-update in a locked folder: exit 1" exit_is 1
  check "self-update in a locked folder: names the file" stderr_has "$work/locked/oly"
  check "self-update in a locked folder: unchanged" unchanged "$work/locked/oly"
fi

for permissions in 077:755 022:700; do
  mode=${permissions#*:}
  install_global "$global" 0.1.0
  chmod "$mode" "$global"
  previous_umask=$(umask)
  umask "${permissions%:*}"
  run_as "$global" "$work/empty" self-update
  umask "$previous_umask"

  check "self-update of a $mode launcher: exit 0" exit_is 0
  check "self-update of a $mode launcher: keeps its permissions" test "$(stat -c %a "$global")" = "$mode"
done

install_global "$global" 0.1.0
printf 'mine\n' > "$global.oly-new"
run_as "$global" "$work/empty" self-update

check "self-update beside a file named oly.oly-new: exit 0" exit_is 0
check "self-update beside a file named oly.oly-new: updated" cmp -s "$global" "$tree/download/v0.2.0/oly"
check "self-update beside a file named oly.oly-new: that file is unchanged" test "$(cat "$global.oly-new" 2> /dev/null)" = mine

rm -f "$global" "$global.oly-new"

install_global "$global" 0.1.0
printf 'mine\n' > "$work/outside"
ln -s "$work/outside" "$global.oly-new"
run_as "$global" "$work/empty" self-update

check "self-update beside a link named oly.oly-new: exit 0" exit_is 0
check "self-update beside a link named oly.oly-new: the linked file is unchanged" test "$(cat "$work/outside")" = mine
check "self-update beside a link named oly.oly-new: the launcher is a file" test ! -L "$global"
check "self-update beside a link named oly.oly-new: the link stays" test -L "$global.oly-new"

rm -f "$global" "$global.oly-new"

# This curl sends TERM to the launcher once the download is on disk, so the launcher stops with the temporary file there.
mkdir "$work/interrupting"
cat > "$work/interrupting/curl" << STUB
#!/bin/sh
"$(command -v curl)" "\$@" || exit
[ "\${3:-}" != -o ] || kill -TERM "\$PPID"
STUB
chmod +x "$work/interrupting/curl"
install_global "$global" 0.1.0
keep "$global"
previous_path=$PATH
PATH=$work/interrupting:$PATH
run_as "$global" "$work/empty" self-update
PATH=$previous_path

check "interrupted self-update: exit 1" exit_is 1
check "interrupted self-update: unchanged" unchanged "$global"

make_game behind 0.1.0
run_oly "$work/behind" upgrade

check "upgrade to the latest: exit 0" exit_is 0
check "upgrade to the latest: oly.env pins it" grep -qxF OLY_VERSION=0.2.0 "$work/behind/oly.env"
check "upgrade to the latest: ./oly is its launcher" cmp -s "$work/behind/oly" "$home/versions/0.2.0/oly"

run_oly "$work/behind" upgrade

check "upgrade on the latest: exit 0" exit_is 0
check "upgrade on the latest: message" stdout_is "already on 0.2.0"

make_game ahead 0.5.0
cp "$home/versions/0.5.0/oly" "$work/ahead/oly"
keep "$work/ahead/oly"
cp "$work/ahead/oly.env" "$work/ahead.env"
run_oly "$work/ahead" upgrade

check "upgrade of a newer pin: exit 64" exit_is 64
check "upgrade of a newer pin: names the pin" stderr_has "pins 0.5.0"
check "upgrade of a newer pin: names the latest release" stderr_has "0.2.0"
check "upgrade of a newer pin: asks for a version" stderr_has "oly upgrade <version>"
check "upgrade of a newer pin: oly.env unchanged" cmp -s "$work/ahead/oly.env" "$work/ahead.env"
check "upgrade of a newer pin: ./oly unchanged" unchanged "$work/ahead/oly"

run_oly "$work/ahead" upgrade 0.2.0

check "explicit downgrade: exit 0" exit_is 0
check "explicit downgrade: oly.env pins it" grep -qxF OLY_VERSION=0.2.0 "$work/ahead/oly.env"

add_release "$tree" 0.8.0
set_latest "$tree" 0.8.0
install_global "$global" 0.8.0-rc.1
run_as "$global" "$work/empty" self-update

check "self-update from a pre-release: exit 0" exit_is 0
check "self-update from a pre-release: moves to the release" stdout_is "oly 0.8.0-rc.1 -> 0.8.0"

make_game candidate 0.8.0-rc.1
run_oly "$work/candidate" upgrade

check "upgrade from a pre-release: exit 0" exit_is 0
check "upgrade from a pre-release: moves to the release" grep -qxF OLY_VERSION=0.8.0 "$work/candidate/oly.env"

set_latest "$tree" 0.8.0-rc.1
install_global "$global" 0.8.0
keep "$global"
run_as "$global" "$work/empty" self-update

check "self-update from a release to its pre-release: exit 0" exit_is 0
check "self-update from a release to its pre-release: message" grep -qF "newer than the latest release 0.8.0-rc.1" "$logs/out"
check "self-update from a release to its pre-release: unchanged" unchanged "$global"

make_game released 0.8.0
run_oly "$work/released" upgrade

check "upgrade from a release to its pre-release: exit 64" exit_is 64
check "upgrade from a release to its pre-release: names the pin" stderr_has "pins 0.8.0"

set_latest "$tree" 0.2.0

make_game folder-launcher 0.1.0
mkdir "$work/folder-launcher/oly"
cp "$work/folder-launcher/oly.env" "$work/folder-launcher.env"
run_oly "$work/folder-launcher" upgrade 0.2.0

check "./oly is a folder: exit 1" exit_is 1
check "./oly is a folder: message" stderr_has "could not replace $work/folder-launcher/oly with the launcher of 0.2.0"
check "./oly is a folder: oly.env unchanged" cmp -s "$work/folder-launcher/oly.env" "$work/folder-launcher.env"
check "./oly is a folder: nothing is put in it" test -z "$(ls -A "$work/folder-launcher/oly")"
check "./oly is a folder: no temporary file is left" no_temporary "$work/folder-launcher"

# No release tree: the latest version cannot be read.
released=$tree
tree=$work/nowhere
run_oly "$work/empty" upgrade
tree=$released

check "upgrade to the latest outside a game: exit 64" exit_is 64
check "upgrade to the latest outside a game: message" stderr_has "not inside an Oly game"

# stub_game <name>: a game on 0.1.0 whose ./oly only says how it was called; doctor exits 7.
stub_game() {
  make_game "$1" 0.1.0
  cat > "$work/$1/oly" << 'STUB'
#!/bin/sh
printf 'game-oly %s | %s\n' "$0" "$*"
[ "${1:-}" != doctor ] || exit 7
STUB
}

# from_version <version> <game root> <arguments>: what the stub spur prints when that version runs the task.
from_version() {
  printf 'tools=%s/versions/%s version=%s args=-f %s/versions/%s/Spurfile -C %s %s' "$home" "$1" "$1" "$home" "$1" "$2" "$3"
}

stub_game hand
mkdir -p "$work/hand/a/b"
install_global "$global" 0.1.0

run_as "$global" "$work/hand/a/b" build --docker "a b"

check "hand-over: exit 0" exit_is 0
check "hand-over: the game's ./oly gets the arguments" stdout_is "game-oly $work/hand/oly | build --docker a b"

run_as "$global" "$work/hand"

check "hand-over without a command" stdout_is "game-oly $work/hand/oly | "

run_as "$global" "$work/hand" doctor

check "hand-over of doctor" stdout_is "game-oly $work/hand/oly | doctor"
check "hand-over: the exit code of ./oly" exit_is 7

run_as "$global" "$work/hand" --version

check "no hand-over of --version" stdout_is "oly 0.1.0
engine 0.1.0 (oly.env)"

run_as "$global" "$work/hand" new demo --environment web

check "no hand-over of new" stdout_is "$(from_version 0.2.0 "$work/hand" "new demo --environment web")"

run_as "$global" "$work/hand" upgrade 0.2.0

check "no hand-over of upgrade: exit 0" exit_is 0
check "no hand-over of upgrade: ./oly is replaced" cmp -s "$work/hand/oly" "$home/versions/0.2.0/oly"

stub_game hand-local
LOCAL_ENGINE=$repository
run_as "$global" "$work/hand-local" platform
LOCAL_ENGINE=

check "no hand-over in local mode" stdout_is linux-x64

make_game bare 0.1.0
run_as "$global" "$work/bare" build

check "a game without ./oly: the pinned version runs" stdout_is "$(from_version 0.1.0 "$work/bare" build)"

# run_timed <directory> <script> <arguments...>: a hand-over that loops fails instead of hanging.
run_timed() {
  directory=$1
  shift
  status=0
  (cd "$directory" && env -u OLY_ENGINE_DIR OLY_HOME="$home" OLY_RELEASE_URL="file://$tree" timeout 10 sh "$@") > "$logs/out" 2> "$logs/err" || status=$?
}

make_game vendored 0.1.0
mkdir -p "$work/vendored/a"
install_global "$work/vendored/oly" 0.1.0

for script in ./oly oly; do
  run_timed "$work/vendored" "$script" build

  check "sh $script: the pinned version answers" stdout_is "$(from_version 0.1.0 "$work/vendored" build)"
done

run_timed "$work/vendored/a" "$work/vendored/oly" build

check "./oly by absolute path: the pinned version answers" stdout_is "$(from_version 0.1.0 "$work/vendored" build)"

make_game linked-run 0.1.0
ln -s "$global" "$work/linked-run/oly"

for script in "$global" ./oly; do
  run_timed "$work/linked-run" "$script" build

  check "./oly linked to the global, run as $script: the pinned version answers" stdout_is "$(from_version 0.1.0 "$work/linked-run" build)"
done

finish
