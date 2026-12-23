. "$(dirname "$0")/assert.sh"

work=$(mktemp -d)
trap 'rm -rf "$logs" "$work"' EXIT

# A stub docker and cmake. The cmake fakes what a package build does: --install writes package/ and symbols/<build id>/ under its
# prefix, and -E tar writes the zip. STUB_FAIL=install or STUB_FAIL=zip makes that step fail; STUB_BUILD_ID names the symbols.
stubs=$work/stubs
mkdir "$stubs"

cat > "$stubs/docker" <<'STUB'
#!/bin/sh
echo "$*" >> "$DOCKER_LOG"
STUB

cat > "$stubs/cmake" <<'STUB'
#!/bin/sh
if [ "$1" = --version ]; then
  echo "cmake version 3.30.5"
  exit 0
fi

echo "$*" >> "$CMAKE_LOG"

if [ "$1" = --install ]; then
  [ "$STUB_FAIL" != install ] || { echo "install failed" >&2; exit 1; }

  while [ "$#" -gt 0 ]; do
    [ "$1" != --prefix ] || prefix=$2
    shift
  done

  mkdir -p "$prefix/package/assets" "$prefix/symbols/${STUB_BUILD_ID:-aaaa}"
  echo "exe ${STUB_BUILD_ID:-aaaa}" > "$prefix/package/game"
  echo licenses > "$prefix/package/LICENSES.txt"
  echo debug > "$prefix/symbols/${STUB_BUILD_ID:-aaaa}/game.debug"
fi

if [ "$1" = -E ] && [ "$2" = tar ]; then
  [ "$STUB_FAIL" != zip ] || { echo "zip failed" >&2; exit 1; }
  echo zip > "$4"
fi

exit 0
STUB

cat > "$stubs/ctest" <<'STUB'
#!/bin/sh
echo "$*" >> "$CTEST_LOG"
STUB
chmod +x "$stubs/docker" "$stubs/cmake" "$stubs/ctest"

printf '#!/bin/sh\necho 14.2.0\n' > "$stubs/g++"
chmod +x "$stubs/g++"
cp "$stubs/g++" "$stubs/x86_64-w64-mingw32-g++-posix"

export DOCKER_LOG=$work/docker.log
export CMAKE_LOG=$work/cmake.log
export CTEST_LOG=$work/ctest.log
export STUB_FAIL=
PATH=$stubs:$PATH

run_task "$work" new meu-jogo --environment native

project=$work/meu-jogo

mkdir "$work/web-game"
printf 'OLY_VERSION=0.1.0\nOLY_ENVIRONMENT=web\nOLY_GAME=web_game\nOLY_GAME_VERSION=1.0.0\nOLY_RUNNER=host\n' > "$work/web-game/oly.env"

cmake_has() {
  grep -qF -- "$1" "$CMAKE_LOG"
}

no_docker_call() {
  [ ! -s "$DOCKER_LOG" ]
}

no_staging_left() {
  [ -z "$(find "$project/dist" -name '.staging-*' 2> /dev/null)" ]
}

: > "$CMAKE_LOG"
: > "$CTEST_LOG"
run_task "$project" package

check "package: exit 0" exit_is 0
check "package: its own build directory" cmake_has "-B build/cmake-distribution "
check "package: Release" cmake_has "-DCMAKE_BUILD_TYPE=Release"
check "package: a distribution" cmake_has "-DOLY_DISTRIBUTION=ON"
check "package: -g reaches the C flags of Release" cmake_has "-DCMAKE_C_FLAGS_RELEASE=-O3 -DNDEBUG -g"
check "package: -g reaches the C++ flags of Release" cmake_has "-DCMAKE_CXX_FLAGS_RELEASE=-O3 -DNDEBUG -g"
check "package: the flags do not replace CMAKE_CXX_FLAGS" sh -c "! grep -q -- '-DCMAKE_CXX_FLAGS=' '$CMAKE_LOG'"
check "package: builds only the package target" cmake_has "--target meu_jogo_package"
check "package: installs the component" cmake_has "--component meu_jogo_package"
check "package: runs no test" test ! -s "$CTEST_LOG"
check "package: the folder" test -f "$project/dist/meu_jogo-0.1.0-linux-x64/game"
check "package: the zip" test -f "$project/dist/meu_jogo-0.1.0-linux-x64.zip"
check "package: the symbols under the build id" test -f "$project/dist/meu_jogo-0.1.0-linux-x64-symbols/aaaa/game.debug"
check "package: prints the three paths" sh -c "grep -qF 'dist/meu_jogo-0.1.0-linux-x64/' '$logs/out' && grep -qF 'dist/meu_jogo-0.1.0-linux-x64.zip' '$logs/out' && grep -qF 'dist/meu_jogo-0.1.0-linux-x64-symbols/aaaa/' '$logs/out'"
check "package: leaves no staging" no_staging_left

: > "$CMAKE_LOG"
run_task "$project" package --platform windows

check "windows: exit 0" exit_is 0
check "windows: its own build directory" cmake_has "-B build/cmake-distribution-windows "
check "windows: the MinGW toolchain file" cmake_has "-DCMAKE_TOOLCHAIN_FILE="
check "windows: its own folder" test -d "$project/dist/meu_jogo-0.1.0-windows-x64"
check "windows: the linux package is untouched" test -f "$project/dist/meu_jogo-0.1.0-linux-x64/game"

: > "$CMAKE_LOG"
OLY_IN_DOCKER=1
export OLY_IN_DOCKER
run_task "$project" package --host --platform windows
unset OLY_IN_DOCKER

check "in the container: its own build directory" cmake_has "-B build/cmake-distribution-windows-docker "

for invalid in --release --bogus; do
  for runner in --host --docker; do
    : > "$DOCKER_LOG"
    run_task "$project" package $runner $invalid

    check "package $runner $invalid: exit 64" exit_is 64
    check "package $runner $invalid: no container" no_docker_call
  done
done

run_task "$project" package --release

check "--release: message" stderr_has "a package is always a release"

run_task "$work/web-game" package --docker

check "web game: exit 64" exit_is 64
check "web game: message" stderr_has "oly package is for native games"
check "web game: no container" no_docker_call

mkdir "$work/no-version"
printf 'OLY_VERSION=0.1.0\nOLY_ENVIRONMENT=native\nOLY_GAME=no_version\nOLY_RUNNER=host\n' > "$work/no-version/oly.env"
: > "$DOCKER_LOG"
run_task "$work/no-version" package --docker

check "no OLY_GAME_VERSION: exit 64" exit_is 64
check "no OLY_GAME_VERSION: message" stderr_has "oly.env has no OLY_GAME_VERSION"
check "no OLY_GAME_VERSION: no container" no_docker_call

mkdir "$work/bad-version"
printf 'OLY_VERSION=0.1.0\nOLY_ENVIRONMENT=native\nOLY_GAME=bad_version\nOLY_GAME_VERSION=../../x\nOLY_RUNNER=host\n' > "$work/bad-version/oly.env"
: > "$DOCKER_LOG"
run_task "$work/bad-version" package --docker

check "invalid OLY_GAME_VERSION: exit 64" exit_is 64
check "invalid OLY_GAME_VERSION: message" stderr_has "OLY_GAME_VERSION must match [0-9A-Za-z][0-9A-Za-z.+-]*: ../../x"
check "invalid OLY_GAME_VERSION: no container" no_docker_call

: > "$DOCKER_LOG"
run_task "$project" package --docker

check "--docker: runs in the dev image, with --host" sh -c "grep -qF ' dev sh ' '$DOCKER_LOG' && grep -qF 'package --host' '$DOCKER_LOG'"
check "--docker: does not pass --release" sh -c "! grep -qF -- '--release' '$DOCKER_LOG'"

export STUB_BUILD_ID=bbbb
run_task "$project" package
unset STUB_BUILD_ID

check "a second package: exit 0" exit_is 0
check "a second package: keeps the symbols of the first build" test -f "$project/dist/meu_jogo-0.1.0-linux-x64-symbols/aaaa/game.debug"
check "a second package: adds the symbols of the second build" test -f "$project/dist/meu_jogo-0.1.0-linux-x64-symbols/bbbb/game.debug"
check "a second package: replaces the folder" grep -q "exe bbbb" "$project/dist/meu_jogo-0.1.0-linux-x64/game"

sed -i 's/^OLY_GAME_VERSION=.*/OLY_GAME_VERSION=0.2.0/' "$project/oly.env"
run_task "$project" package

check "another version: its own folder" test -d "$project/dist/meu_jogo-0.2.0-linux-x64"
check "another version: the first version is untouched" grep -q "exe bbbb" "$project/dist/meu_jogo-0.1.0-linux-x64/game"

sed -i 's/^OLY_GAME_VERSION=.*/OLY_GAME_VERSION=0.1.0/' "$project/oly.env"

echo "marker" > "$project/dist/meu_jogo-0.1.0-linux-x64/marker"
echo "old zip" > "$project/dist/meu_jogo-0.1.0-linux-x64.zip"

export STUB_FAIL=install
run_task "$project" package
export STUB_FAIL=

check "a failed install: exit 1" exit_is 1
check "a failed install: keeps the old folder" test -f "$project/dist/meu_jogo-0.1.0-linux-x64/marker"
check "a failed install: keeps the old zip" grep -q "old zip" "$project/dist/meu_jogo-0.1.0-linux-x64.zip"
check "a failed install: leaves no staging" no_staging_left

export STUB_FAIL=zip
run_task "$project" package
export STUB_FAIL=

check "a failed zip: exit 1" exit_is 1
check "a failed zip: keeps the old folder" test -f "$project/dist/meu_jogo-0.1.0-linux-x64/marker"
check "a failed zip: keeps the old zip" grep -q "old zip" "$project/dist/meu_jogo-0.1.0-linux-x64.zip"
check "a failed zip: leaves no staging" no_staging_left

# Windows will not remove a folder whose executable runs; a stub rm makes this one fail the same way anywhere.
cat > "$stubs/rm" <<'STUB'
#!/bin/sh
case "$*" in
  *meu_jogo-0.1.0-linux-x64) echo "rm: cannot remove: the file is in use" >&2; exit 1 ;;
esac
exec /bin/rm "$@"
STUB
chmod +x "$stubs/rm"

run_task "$project" package
rm -f "$stubs/rm"

check "an old folder in use: exit 1" exit_is 1
check "an old folder in use: message" stderr_has "could not remove dist/meu_jogo-0.1.0-linux-x64"
check "an old folder in use: keeps the old zip" grep -q "old zip" "$project/dist/meu_jogo-0.1.0-linux-x64.zip"
check "an old folder in use: leaves no staging" no_staging_left

run_task "$project" clean

check "clean: exit 0" exit_is 0
check "clean: removes build/" test ! -e "$project/build"
check "clean: keeps dist/" test -d "$project/dist/meu_jogo-0.1.0-linux-x64"

finish
