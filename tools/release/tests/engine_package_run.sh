# engine_package_run.sh <platform> <folder of the archive>: builds games against an engine package and against this checkout,
# runs both and compares them, and checks what the package holds. It runs where the package was built (./spur
# engine-package-test).
. "$(dirname "$0")/../../oly/tests/assert.sh"

platform=${1:-}
archives=$(cd "${2:-.}" 2> /dev/null && pwd)

[ "$#" -eq 2 ] || { echo "usage: engine_package_run.sh <platform> <folder of the archive>" >&2; exit 64; }

case $platform in
  linux-x64)
    toolchain=
    runner=
    executable_suffix=
    binutils=
    other_platform=windows-x64-msvcrt
    ;;
  windows-x64-ucrt)
    toolchain="-G Ninja"
    runner=
    executable_suffix=.exe
    binutils=
    other_platform=windows-x64-msvcrt
    export SDL_VIDEO_DRIVER=dummy
    ;;
  windows-x64-msvcrt)
    toolchain=-DCMAKE_TOOLCHAIN_FILE=$repository/cmake/toolchains/mingw-w64.cmake
    runner=wine
    executable_suffix=.exe
    binutils=x86_64-w64-mingw32-
    other_platform=linux-x64
    export WINEDEBUG=-all SDL_VIDEO_DRIVER=dummy
    # The first wine of a container makes its prefix, which programs that start together would make at the same time.
    wineboot --init > /dev/null 2>&1
    ;;
  *)
    echo "platform is linux-x64, windows-x64-msvcrt or windows-x64-ucrt: $platform" >&2
    exit 64
    ;;
esac

# Git Bash's /d/... means nothing to CMake, and no file of a package names it.
if command -v cygpath > /dev/null 2>&1; then
  repository=$(cygpath -m "$repository")
fi

case $repository in
  /*) repository_url=file://$repository ;;
  *) repository_url=file:///$repository ;;
esac

version=$(sed -n 's/^project(Oly VERSION \([0-9.]*\).*/\1/p' "$repository/CMakeLists.txt")
name=oly-$version-$platform
archive=$archives/$name.tar.gz

[ -f "$archive" ] || { echo "no archive at $archive" >&2; exit 1; }

builds=$repository/build/engine-package/$platform
work=$repository/build/engine-package/test-$platform
package=$work/$name
# Four builds run at the same time.
jobs=${OLY_BUILD_JOBS:-3}

rm -rf "$work"
mkdir -p "$work"

# From the standard input: tar takes D:/... for a remote host.
tar -xzf - -C "$work" < "$archive" || exit 1

# git reads the checkout, which belongs to another user in the container, for the engine's commit and to clone it. A file and not
# GIT_CONFIG_COUNT, which a clone does not hand to the side that serves it.
printf '[safe]\n\tdirectory = *\n' > "$work/gitconfig"
export GIT_CONFIG_GLOBAL="$work/gitconfig"

# configure <build> <project> <configuration> <source|package> [arguments...]
configure() {
  directory=$work/$1
  project=$2
  configuration=$3
  mode=$4
  shift 4

  if [ "$mode" = package ]; then
    source_directory=
    package_config=$package/lib/cmake/Oly
  else
    source_directory=$repository
    package_config=
  fi

  cmake -S "$project" -B "$directory" $toolchain "-DCMAKE_BUILD_TYPE=$configuration" "-DFETCHCONTENT_SOURCE_DIR_OLY=$source_directory" \
    "-Doly_DIR=$package_config" "-DFETCHCONTENT_SOURCE_DIR_SDL3=$builds/Debug/_deps/sdl3-src" \
    "-DFETCHCONTENT_SOURCE_DIR_IMGUI=$builds/Debug/_deps/imgui-src" "-DFETCHCONTENT_SOURCE_DIR_STB=$builds/Debug/_deps/stb-src" "$@" > "$directory.log" 2>&1
}

# build <build> <project> <configuration> <source|package> [arguments...]
build() {
  configure "$@" && cmake --build "$directory" -j "$jobs" >> "$directory.log" 2>&1
}

started=

# start_build <build> <project> <configuration> <source|package> [arguments...]: build, in the background.
start_build() {
  started="$started $1"
  rm -f "$work/$1.built"
  (build "$@" && touch "$work/$1.built") &
}

# start_both <build prefix> <project> <configuration> [arguments...]: from source and against the package.
start_both() {
  prefix=$1
  project=$2
  configuration=$3
  shift 3

  start_build "$prefix-source" "$project" "$configuration" source "$@"
  start_build "$prefix-package" "$project" "$configuration" package "$@"
}

# wait_builds: a failed build prints the end of its log.
wait_builds() {
  wait

  for started_build in $started; do
    check "$started_build builds" test -f "$work/$started_build.built"

    [ -f "$work/$started_build.built" ] || tail -n 40 "$work/$started_build.log"
  done

  started=
}

# run_game <build> <executable> [arguments...]: the output is in $work/run.out, with the \r of a Windows program removed.
run_game() {
  program=$work/$1/games/$2$executable_suffix
  shift 2

  $runner "$program" "$@" > "$work/run.raw" 2>&1
  code=$?

  tr -d '\r' < "$work/run.raw" > "$work/run.out"

  return "$code"
}

consumer_prints() {
  expected=$1
  shift

  run_game "$@" && [ "$(cat "$work/run.out")" = "$expected" ]
}

stops_on_the_contract() {
  ! run_game "$1" consumer --break-contract && grep -q 'advanceChangeTick count=0' "$work/run.out"
}

no_engine_source() {
  [ ! -e "$work/$1/_deps/oly-src" ] && [ ! -e "$work/$1/_deps/oly-build" ]
}

# links <build> <library>: the link line of the game names the library.
links() {
  grep -rqF --include=link.txt --include='*.rsp' --include=build.ninja "$2" "$work/$1"
}

consumer=$repository/cmake/tests/consumer
commit=$(git -C "$repository" rev-parse HEAD)

start_both consumer-Debug "$consumer" Debug
start_both consumer-Release "$consumer" Release
wait_builds

for configuration in Debug Release; do
  for mode in source package; do
    check "consumer $configuration $mode: prints consumer ok" consumer_prints "consumer ok" "consumer-$configuration-$mode" consumer
  done

  check "consumer $configuration package: no engine source" no_engine_source "consumer-$configuration-package"

  run_game "consumer-$configuration-source" consumer --info

  information=$(cat "$work/run.out")

  check "consumer $configuration: the build information names $version and the commit" sh -c "case '$information' in '$version $commit'*) ;; *) exit 1 ;; esac"
  check "consumer $configuration: both modes have the same build information" consumer_prints "$information" "consumer-$configuration-package" consumer --info
done

for mode in source package; do
  check "consumer Debug $mode: a broken contract stops in the compiled engine" stops_on_the_contract "consumer-Debug-$mode"
  check "consumer Release $mode: no contract is checked" consumer_prints "consumer ok" "consumer-Release-$mode" consumer --break-contract
done

check "Debug links liboly_appd.a" links consumer-Debug-package liboly_appd.a

configure consumer-RelWithDebInfo-package "$consumer" RelWithDebInfo package

check "RelWithDebInfo links liboly_app.a" links consumer-RelWithDebInfo-package liboly_app.a
check "RelWithDebInfo does not link liboly_appd.a" sh -c "! grep -rqF liboly_appd.a --include=link.txt --include='*.rsp' --include=build.ninja '$work/consumer-RelWithDebInfo-package'"

(cd "$work" && OLY_ENGINE_DIR=$repository sh "$repository/tools/oly/oly" new template-game --environment native --version "$version") > "$work/new.log" 2>&1
check "oly new makes the template game" test $? -eq 0

start_both template "$work/template-game" Debug -DOLY_BUILD_NATIVE_HOST=ON
start_build distribution "$repository/cmake/tests/package" Release package -DOLY_DISTRIBUTION=ON
start_build asserts "$consumer" Release package -DOLY_ENABLE_ASSERTS=1 "-DOLY_TEST_REPOSITORY=$repository_url" "-DOLY_TEST_TAG=$commit"
wait_builds

for mode in source package; do
  check "template $mode: ctest passes" ctest --test-dir "$work/template-$mode" --no-tests=error --output-on-failure -O "$work/template-$mode.ctest.log" -Q
done

check "template package: no engine source" no_engine_source template-package

cmake --build "$work/distribution" --target packaged_package > "$work/distribution.package.log" 2>&1
cmake --install "$work/distribution" --component packaged_package --prefix "$work/distribution/stage" > "$work/distribution.install.log" 2>&1
check "a distribution installs in package mode" test $? -eq 0

for notice in Oly SDL3 "GCC RUNTIME LIBRARY EXCEPTION"; do
  check "a distribution's LICENSES.txt holds $notice" grep -qF "$notice" "$work/distribution/stage/package/LICENSES.txt"
done

check "OLY_ENABLE_ASSERTS=1: the reason is printed" grep -qF -- "-- Oly $version: the prebuilt package is not used: OLY_ENABLE_ASSERTS=1 needs the engine compiled with it" "$work/asserts.log"
check "OLY_ENABLE_ASSERTS=1: the engine comes from source" test -d "$work/asserts/_deps/oly-src"
check "OLY_ENABLE_ASSERTS=1: a contract is checked in Release" stops_on_the_contract asserts

configure own-sdl3 "$consumer" Debug package -DOLY_TEST_OWN_SDL3=ON
check "a game with its own SDL3 target stops the configure" test $? -ne 0
check "a game with its own SDL3 target reads the way out" sh -c "tr '\n' ' ' < '$work/own-sdl3.log' | tr -s ' ' | grep -qF 'the game already has an SDL3 target, and the prebuilt Oly brings its own: configure with -DOLY_USE_SYSTEM_SDL3=ON to build the engine against yours'"

if [ "$platform" = linux-x64 ]; then
  glibc_minimum=$(sed -n 's/^GLIBC_PACKAGE_MINIMUM=//p' "$repository/toolchain.env")
  glibc_needed=$(objdump -T "$work/template-package/games/template_game" | grep -o 'GLIBC_[0-9.]*' | sed 's/GLIBC_//' | sort -V | tail -n 1)

  check "the template game needs glibc $glibc_needed, not above $glibc_minimum" test "$(printf '%s\n%s\n' "$glibc_needed" "$glibc_minimum" | sort -V | tail -n 1)" = "$glibc_minimum"
fi

if [ "$platform" = linux-x64 ]; then
  sdl3_source=$builds/Debug/_deps/sdl3-src
  imgui_source=$builds/Debug/_deps/imgui-src
  stb_source=$builds/Debug/_deps/stb-src
  tests=$repository/tools/release/tests

  sh "$tests/system_sdl3_run.sh" "$work" "$package" "$sdl3_source" "$imgui_source" "$stb_source" > "$work/system-sdl3.log" 2>&1 &
  system_sdl3_run=$!
  sh "$tests/oly_modes_run.sh" "$work" "$package" "$archive" "$sdl3_source" "$imgui_source" "$stb_source" > "$work/oly-modes.log" 2>&1 &
  oly_modes_run=$!

  wait "$system_sdl3_run"
  system_sdl3_status=$?
  cat "$work/system-sdl3.log"

  check "a game builds against an installed SDL3" test "$system_sdl3_status" -eq 0

  wait "$oly_modes_run"
  oly_modes_status=$?
  cat "$work/oly-modes.log"

  check "a game changes the mode of its engine" test "$oly_modes_status" -eq 0
fi

release_game=$work/consumer-Release-package/games/consumer$executable_suffix
address=$("${binutils}nm" -C "$release_game" | sed -n 's/^\([0-9a-f]*\) T oly::app::Engine::frame(.*/\1/p' | head -n 1)

check "addr2line names engine.cpp for Engine::frame in Release" sh -c "'${binutils}addr2line' -e '$release_game' 0x$address | grep -Eq 'engine\.cpp:[0-9]+'"

# names_folder <folder>: some file of the package holds an absolute path under <folder>. The character before it tells /app/
# from the oly/app/ of an include.
names_folder() {
  folder_pattern=$(printf '%s/' "$1" | sed 's|/|[/\\\\]|g')

  LC_ALL=C grep -rlaE "(^|[^A-Za-z0-9_.-])$folder_pattern" "$package" > "$work/paths.txt"
}

names_no_build_folder() {
  ! names_folder "$1" || { cat "$work/paths.txt"; return 1; }
}

printf 'a\0%s/engine/x.cpp\0' "$repository" > "$package/planted"

check "the search for paths finds a planted one" names_folder "$repository"

rm "$package/planted"

for folder in "$repository" "$builds/Debug" "$builds/Release"; do
  check "no file of the package names $folder" names_no_build_folder "$folder"
done

mkdir "$work/components"
cat > "$work/components/CMakeLists.txt" << 'EOT'
cmake_minimum_required(VERSION 3.25)
project(Components LANGUAGES CXX C)
find_package(Oly CONFIG REQUIRED COMPONENTS ${OLY_TEST_COMPONENT})
find_package(Oly CONFIG REQUIRED)
EOT

# find_component <plugin> [package]: a bare find_package, with no oly and no FetchContent.
find_component() {
  cmake -S "$work/components" -B "$work/components-$1" $toolchain "-DOly_DIR=${2:-$package}/lib/cmake/Oly" "-DOLY_TEST_COMPONENT=$1" > "$work/components-$1.log" 2>&1
}

check "find_package(Oly COMPONENTS render2d), and a second find_package, configure" find_component render2d
check "a bare find_package warns about nothing" sh -c "! grep -A 8 'CMake Warning' '$work/components-render2d.log'"

find_component nope
check "find_package(Oly COMPONENTS nope) fails" test $? -ne 0
check "find_package(Oly COMPONENTS nope) says why" grep -qF "Oly has no plugin nope" "$work/components-nope.log"

other_name=oly-$version-$other_platform

if [ -f "$archives/$other_name.tar.gz" ]; then
  tar -xzf - -C "$work" "$other_name/lib/cmake" < "$archives/$other_name.tar.gz"

  find_component essentials2d "$work/$other_name"
  check "the $other_platform package is refused" test $? -ne 0
  check "the $other_platform package says why" grep -qF "the prebuilt package is not used: it is built for $other_platform" "$work/components-essentials2d.log"
else
  echo "skip the $other_platform package is refused: no $archives/$other_name.tar.gz"
fi

finish
