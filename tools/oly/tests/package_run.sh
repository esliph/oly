# Packages a game made by oly new and runs the package as a player would: extracted into a folder with a space and an accent in its
# name, started from another working folder. Needs the engine build tools (run it with ./spur consumer-package).
#
#   sh tools/oly/tests/package_run.sh linux|windows
. "$(dirname "$0")/assert.sh"

platform=${1:-}

case $platform in
  linux | windows) ;;
  *)
    echo "usage: package_run.sh linux|windows" >&2
    exit 64
    ;;
esac

version=$(sed -n 's/^project(Oly VERSION \([0-9.]*\).*/\1/p' "$repository/CMakeLists.txt")
launcher=$repository/tools/oly/oly
directory=$repository/build/consumer/package-$platform
extracted="/tmp/João jogo"
outputs=/tmp/oly-package-out
packagePlatform=$platform-x64
game=$directory/packaged-game
target=packaged_game
name=$target-0.1.0-$packagePlatform
package_arguments=

if [ "$platform" = windows ]; then
  package_arguments="--platform windows"
  buildDirectory=build/cmake-distribution-windows
  toolchain="-DCMAKE_TOOLCHAIN_FILE=$repository/cmake/toolchains/mingw-w64.cmake"
  runner=wine
  executable=$target.exe
  outputPrefix=Z:
else
  runner=
  buildDirectory=build/cmake-distribution
  toolchain=
  executable=$target
  outputPrefix=
fi

export OLY_ENGINE_DIR=$repository

rm -rf "$directory" "$extracted" "$outputs"
mkdir -p "$directory" "$outputs"

oly() {
  (cd "$game" && sh ./oly "$@")
}

# run_package <folder> <environment...>: runs the game of an extracted package from /, with its output in $outputs.
run_package() {
  folder=$1
  shift

  (cd / && env SDL_VIDEO_DRIVER=dummy "OLY_TEST_OUTPUT=$outputPrefix$outputs/greeting.txt" "$@" $runner "$folder/$executable" --frames 30 > "$outputs/run.log" 2>&1)
}

latest_log() {
  ls -t "$1"/crash-*.log 2> /dev/null | head -n 1
}

symbolize_names_the_crash() {
  oly symbolize "$1" > "$outputs/symbolized.txt" 2> "$outputs/symbolize.err" && grep -q crashOnPurpose "$outputs/symbolized.txt" && grep -q 'main.cpp:' "$outputs/symbolized.txt"
}

(cd "$directory" && sh "$launcher" new packaged-game --environment native --version "$version") > /dev/null || exit 1
cp -R "$repository/tools/oly/tests/fixture/package_game/." "$game/"
echo "asset Greeting" >> "$game/packaged-game.oly"

for file in "$game/cmake/game.cmake" "$game/desktop/main.cpp"; do
  sed -e 's|@GAME_NAME@|packaged-game|g' -e "s|@GAME_TARGET@|$target|g" "$file" > "$file.tmp"
  mv "$file.tmp" "$file"
done

# oly test builds Debug, where the development plugin is on: the Config set inside #if OLY_DEV_PLUGINS has to compile and the
# headless test has to pass.
oly test $package_arguments > "$outputs/test.log" 2>&1
check "oly test passes with a development plugin" test $? -eq 0

oly package $package_arguments > "$outputs/package.log" 2>&1
check "oly package passes with a development plugin left out" test $? -eq 0

[ -f "$game/dist/$name.zip" ] || { cat "$outputs/package.log"; finish; exit 1; }

check "the package has the executable" test -f "$game/dist/$name/$executable"
check "the package has its assets" test -f "$game/dist/$name/assets/greeting.txt"
check "the package has its licenses" grep -q "Oly" "$game/dist/$name/LICENSES.txt"
check "the licenses name SDL" grep -q "SDL" "$game/dist/$name/LICENSES.txt"
check "the executable has no development plugin" sh -c "! grep -aq 'oly::profiler' '$game/dist/$name/$executable'"
check "the symbols folder has one build" test "$(ls "$game/dist/$name-symbols" | wc -l)" -eq 1

firstId=$(ls "$game/dist/$name-symbols" | head -n 1)

mkdir -p "$extracted"
(cd "$extracted" && cmake -E tar xf "$game/dist/$name.zip")

package=$extracted/$name

if [ "$platform" = windows ]; then
  check "no MinGW DLL is imported" sh -c "! x86_64-w64-mingw32-objdump -p '$package/$executable' | grep -E 'DLL Name' | grep -Eiq 'libgcc|libstdc|libwinpthread'"
else
  check "no libstdc++ or libgcc at run time" sh -c "! ldd '$package/$executable' | grep -Eq 'libstdc|libgcc'"
fi

rm -f "$outputs/greeting.txt"
run_package "$package"
check "--frames 30 exits 0" test $? -eq 0
check "the asset loads from another working folder" grep -qx "hello from the assets folder" "$outputs/greeting.txt"

for mode in main pool abort; do
  rm -f "$package"/crash-*.log
  run_package "$package" "OLY_TEST_CRASH=$mode"

  log=$(latest_log "$package")

  check "crash $mode: leaves a log" test -n "$log"

  if [ -n "$log" ]; then
    check "crash $mode: oly symbolize names the function and the file" symbolize_names_the_crash "$log"

    cp "$log" "$outputs/first-$mode.log"
  fi
done

if [ "$platform" = linux ]; then
  if [ "$(id -u)" = 0 ] && command -v setpriv > /dev/null 2>&1; then
    rm -rf "$outputs/data" "$outputs/home" "$package"/crash-*.log
    mkdir "$outputs/data" "$outputs/home"
    chmod 777 "$outputs" "$outputs/data" "$outputs/home"
    (cd / && setpriv --reuid=65534 --regid=65534 --clear-groups env SDL_VIDEO_DRIVER=dummy HOME="$outputs/home" XDG_DATA_HOME="$outputs/data" OLY_TEST_CRASH=main OLY_TEST_OUTPUT="$outputs/other.txt" "$package/$executable" --frames 30 > "$outputs/readonly.log" 2>&1)

    check "a read-only folder: the log is in the data folder" test -n "$(latest_log "$outputs/data/oly/packaged_game")"
    check "a read-only folder: no log beside the executable" test -z "$(latest_log "$package")"
  else
    printf 'skip a read-only folder: needs root and setpriv\n'
  fi
fi

sed -i 's/did not load/did not load (second build)/' "$game/desktop/main.cpp"
oly package $package_arguments > "$outputs/package2.log" 2>&1
check "a second package of the same version passes" test $? -eq 0
check "the symbols folder keeps both builds" test "$(ls "$game/dist/$name-symbols" | wc -l)" -eq 2
check "a log of the first build is still readable" symbolize_names_the_crash "$outputs/first-main.log"

rm -rf "$game/dist/$name-symbols/$firstId"
oly symbolize "$outputs/first-main.log" > "$outputs/missing.txt" 2> "$outputs/missing.err"
check "without its symbols the log is refused" test $? -eq 1
check "the refusal names the build id" grep -q "$firstId" "$outputs/missing.err"

# The configure rules, on a copy of the game that never builds.
bad=$directory/bad-game

cp -R "$game" "$bad"
rm -rf "$bad/build" "$bad/dist"

configure_fails() {
  sed "$1" "$game/cmake/game.cmake" > "$bad/cmake/game.cmake"
  (cd "$bad" && cmake -S . -B build/cmake -DOLY_DISTRIBUTION=ON -DCMAKE_BUILD_TYPE=Release -DOLY_BUILD_NATIVE_HOST=ON $toolchain "-DFETCHCONTENT_SOURCE_DIR_OLY=$repository" "-DFETCHCONTENT_BASE_DIR=$game/$buildDirectory/_deps" > "$outputs/configure.log" 2>&1)
  [ $? -ne 0 ] && grep -q "$2" "$outputs/configure.log"
}

check "a plugin in both lists stops the configure" configure_fails 's/PLUGINS sdl_renderer/PLUGINS sdl_renderer profiler/' "development plugin"
check "a PLUGINS entry that needs a development plugin stops the configure" configure_fails 's/PLUGINS sdl_renderer/PLUGINS sdl_renderer inspector_imgui/; s/DEV_PLUGINS profiler/DEV_PLUGINS profiler inspector/' "development plugin"

finish
