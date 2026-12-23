. "$(dirname "$0")/assert.sh"
. "$(dirname "$0")/fake_release.sh"

work=$(mktemp -d)
trap 'rm -rf "$logs" "$work"' EXIT

stubs=$work/stubs
mkdir "$stubs"

# One argument per line, so that a path with a space shows as one.
cat > "$stubs/cmake" << 'STUB'
#!/bin/sh
if [ "$1" = --version ]; then
  echo "cmake version 3.30.5"
  exit 0
fi

if [ "$1" = -S ]; then
  printf '%s\n' "$@" > "$CMAKE_LOG"
fi
STUB

cat > "$stubs/g++" << 'STUB'
#!/bin/sh
case $1 in
  -dumpmachine) echo x86_64-w64-mingw32 ;;
  -dumpversion) echo 14.2.0 ;;
  *) printf '#define _WIN32 1\n%s\n' "$RUNTIME_MACRO" ;;
esac
STUB

printf '#!/bin/sh\necho 1.12.1\n' > "$stubs/ninja"
printf '#!/bin/sh\necho 14.2.0\n' > "$stubs/x86_64-w64-mingw32-g++-posix"
chmod +x "$stubs"/*

export CMAKE_LOG=$work/cmake.log
PATH=$stubs:$PATH

release=$work/release
export OLY_RELEASE_URL=file://$release
add_engine_package "$release" 0.1.0 linux-x64

# new_tools <folder>: the part of an extracted oly-tools that a build reads.
new_tools() {
  mkdir -p "$1/cmake"
  cp "$repository/toolchain.env" "$1/"
  cp "$repository/cmake/toolchains/mingw-w64.cmake" "$1/cmake/"
  TEST_TOOLS_DIR=$1
}

run_task "$work" new my-game --environment native

game_directory=$work/my-game
TEST_ENGINE_DIR=
export OLY_ENGINE_SOURCE_DIR=

build() {
  : > "$CMAKE_LOG"
  run_task "$game_directory" build "$@"
}

# engine_is <source> <package config>
engine_is() {
  [ "$(grep '^-DFETCHCONTENT_SOURCE_DIR_OLY=' "$CMAKE_LOG")" = "-DFETCHCONTENT_SOURCE_DIR_OLY=$1" ] \
    && [ "$(grep '^-Doly_DIR=' "$CMAKE_LOG")" = "-Doly_DIR=$2" ]
}

no_download_folder() {
  [ -z "$(find "$TEST_TOOLS_DIR" -name '.download-*')" ]
}

new_tools "$work/tools"
run_task "$game_directory" doctor

check "doctor before a build: the next build downloads the package" grep -qxF "ok       engine package linux-x64 0.1.0 (the next build downloads it)" "$logs/out"
check "doctor before a build: exit 0" exit_is 0

build

check "pinned: build succeeds" exit_is 0
check "pinned: the engine is the package" engine_is "" "$work/tools/package/linux-x64/lib/cmake/Oly"
check "pinned: no download folder stays" no_download_folder

run_task "$game_directory" doctor

check "doctor after a build: the package is present" grep -qxF "ok       engine package linux-x64 0.1.0 (present)" "$logs/out"

OLY_RELEASE_URL=file:///nowhere
build

check "second build: downloads nothing" exit_is 0
check "second build: the same package" engine_is "" "$work/tools/package/linux-x64/lib/cmake/Oly"

OLY_RELEASE_URL=file://$release

TEST_ENGINE_DIR=/x
build

check "local mode: the engine is the checkout" engine_is /x ""

TEST_ENGINE_DIR=$repository
run_task "$game_directory" doctor

check "doctor in local mode: nothing about the package" sh -c "! grep -q 'engine package' '$logs/out'"

TEST_ENGINE_DIR=

OLY_ENGINE_SOURCE_DIR=/staged
build

check "staged source: the engine is that folder" engine_is /staged ""

OLY_ENGINE_SOURCE_DIR=

cp "$game_directory/CMakeLists.txt" "$work/CMakeLists.txt"
sed 's/^  FIND_PACKAGE_ARGS/  # FIND_PACKAGE_ARGS/' "$work/CMakeLists.txt" > "$game_directory/CMakeLists.txt"
build

check "no FIND_PACKAGE_ARGS: build succeeds" exit_is 0
check "no FIND_PACKAGE_ARGS: both arguments are empty" engine_is "" ""
check "no FIND_PACKAGE_ARGS: says why" grep -qxF 'this game builds the engine from source: see "Use the prebuilt engine" in upgrade-the-engine.md' "$logs/out"

cp "$work/CMakeLists.txt" "$game_directory/CMakeLists.txt"

new_tools "$work/joão silva/tools"
build

check "a folder with a space: build succeeds" exit_is 0
check "a folder with a space: one argument" engine_is "" "$work/joão silva/tools/package/linux-x64/lib/cmake/Oly"

new_tools "$work/cut"
add_engine_package "$release" 0.1.0 linux-x64 cut
build

check "a cut archive: exit 1" exit_is 1
check "a cut archive: names the URL" stderr_has "file://$release/download/v0.1.0/oly-0.1.0-linux-x64.tar.gz"
check "a cut archive: no package folder" test ! -e "$work/cut/package/linux-x64"
check "a cut archive: no download folder stays" no_download_folder
check "a cut archive: nothing is configured" test ! -s "$CMAKE_LOG"

add_engine_package "$release" 0.1.0 linux-x64
mkdir -p "$work/cut/package/linux-x64/lib"
build

check "a good archive after it: build succeeds" exit_is 0
check "a good archive after it: replaces a half folder" engine_is "" "$work/cut/package/linux-x64/lib/cmake/Oly"

add_engine_package "$release" 0.1.0 windows-x64-msvcrt
build --platform windows

check "--platform windows on Linux: the MSVCRT package" engine_is "" "$work/cut/package/windows-x64-msvcrt/lib/cmake/Oly"

fake_engine_package "$work/image"
new_tools "$work/image-tools"
export OLY_PACKAGE_DIR=$work/image
build

check "OLY_PACKAGE_DIR: the package of the image" engine_is "" "$work/image/lib/cmake/Oly"

OLY_PACKAGE_DIR=$work/nothing
build

check "an empty OLY_PACKAGE_DIR: exit 1" exit_is 1
check "an empty OLY_PACKAGE_DIR: names the folder" stderr_has "$work/nothing"
check "an empty OLY_PACKAGE_DIR: downloads nothing" test ! -e "$work/image-tools/package"

unset OLY_PACKAGE_DIR

add_engine_package "$release" 0.1.0 windows-x64-ucrt
printf '#!/bin/sh\necho MINGW64_NT-10.0-22631\n' > "$stubs/uname"
chmod +x "$stubs/uname"
new_tools "$work/windows"
export RUNTIME_MACRO='#define _UCRT '
build

check "Windows host with UCRT: the UCRT package" engine_is "" "$work/windows/package/windows-x64-ucrt/lib/cmake/Oly"

RUNTIME_MACRO='#define __MSVCRT__ 1'
build

check "Windows host with MSVCRT: the MSVCRT package" engine_is "" "$work/windows/package/windows-x64-msvcrt/lib/cmake/Oly"

rm "$stubs/uname"

mkdir "$work/web-game"
printf 'OLY_VERSION=0.1.0\nOLY_ENVIRONMENT=web\nOLY_GAME=web_game\nOLY_RUNNER=host\n' > "$work/web-game/oly.env"
run_task "$work/web-game" doctor

check "doctor of a web game: nothing about the package" sh -c "! grep -q 'engine package' '$logs/out'"

mkdir "$work/no-game"
run_task "$work/no-game" doctor

check "doctor outside a game: nothing about the package" sh -c "! grep -q 'engine package' '$logs/out'"

finish
