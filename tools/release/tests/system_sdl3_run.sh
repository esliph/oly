# system_sdl3_run.sh <work> <engine package> <SDL3 source> <imgui source> <stb source>: builds the template game that engine_package_run.sh
# made in <work> with OLY_USE_SYSTEM_SDL3, against a static and against a shared SDL3.
. "$(dirname "$0")/../../oly/tests/assert.sh"

work=$1
package=$2
sdl3_source=$3
imgui_source=$4
stb_source=$5
game=$work/template-game
jobs=${OLY_BUILD_JOBS:-3}

# The SDL3 of the engine package is an installed static SDL3; without the rest of the package, find_package has only it to find.
static_prefix=$work/sdl3-static

mkdir -p "$static_prefix/lib/cmake" "$static_prefix/include" "$static_prefix/share/licenses"
cp "$package"/lib/libSDL3*.a "$static_prefix/lib/"
cp -R "$package/lib/cmake/SDL3" "$static_prefix/lib/cmake/"
cp -R "$package/include/SDL3" "$static_prefix/include/"
cp -R "$package/share/licenses/SDL3" "$static_prefix/share/licenses/"

shared_prefix=$work/sdl3-shared

{
  cmake -S "$sdl3_source" -B "$work/sdl3-shared-build" -DCMAKE_BUILD_TYPE=Release -DSDL_SHARED=ON -DSDL_STATIC=OFF -DSDL_TEST_LIBRARY=OFF \
    -DSDL_AUDIO=OFF -DSDL_CAMERA=OFF -DSDL_JOYSTICK=OFF -DSDL_HAPTIC=OFF -DSDL_HIDAPI=OFF -DSDL_SENSOR=OFF -DSDL_POWER=OFF \
    && cmake --build "$work/sdl3-shared-build" -j "$jobs" \
    && cmake --install "$work/sdl3-shared-build" --prefix "$shared_prefix"
} > "$work/sdl3-shared.log" 2>&1
check "a shared SDL3 is installed" test $? -eq 0

# build_game <build> <SDL3 prefix> <configuration> [arguments...]: with no network, so a build that fetches SDL3 fails.
build_game() {
  directory=$work/$1
  prefix=$2
  configuration=$3
  shift 3

  cmake -S "$game" -B "$directory" "-DCMAKE_BUILD_TYPE=$configuration" "-DFETCHCONTENT_SOURCE_DIR_OLY=$repository" \
    "-DFETCHCONTENT_SOURCE_DIR_IMGUI=$imgui_source" "-DFETCHCONTENT_SOURCE_DIR_STB=$stb_source" -DFETCHCONTENT_FULLY_DISCONNECTED=ON -DOLY_BUILD_NATIVE_HOST=ON -DOLY_USE_SYSTEM_SDL3=ON "-DCMAKE_PREFIX_PATH=$prefix" "$@" \
    > "$directory.log" 2>&1 && cmake --build "$directory" --target template_game -j "$jobs" >> "$directory.log" 2>&1 && touch "$directory.built"
}

build_game system-static "$static_prefix" Debug &
build_game system-shared "$shared_prefix" Debug &
build_game system-distribution "$shared_prefix" Release -DOLY_DISTRIBUTION=ON &
wait

for build in system-static system-shared system-distribution; do
  check "$build builds" test -f "$work/$build.built"

  [ -f "$work/$build.built" ] || tail -n 30 "$work/$build.log"
done

for build in system-static system-shared; do
  check "$build: ctest passes" ctest --test-dir "$work/$build" --no-tests=error -Q
done

needs_shared_sdl3() {
  objdump -p "$1" | grep -q 'NEEDED *libSDL3\.so\.0'
}

check "system-shared links the shared SDL3" needs_shared_sdl3 "$work/system-shared/games/template_game"
check "system-static links the static SDL3" sh -c "objdump -p '$work/system-static/games/template_game' > '$work/system-static.objdump' && ! grep -q libSDL3 '$work/system-static.objdump'"

cmake --build "$work/system-distribution" --target template_game_package > "$work/system-distribution.install.log" 2>&1 \
  && cmake --install "$work/system-distribution" --component template_game_package --prefix "$work/system-distribution/stage" >> "$work/system-distribution.install.log" 2>&1
check "a distribution against a shared SDL3 installs" test $? -eq 0

stage=$work/system-distribution/stage/package

check "the package holds libSDL3.so.0" test -f "$stage/libSDL3.so.0"
check "the package's LICENSES.txt holds SDL3" grep -qF "= SDL3 =" "$stage/LICENSES.txt"

mv "$shared_prefix" "$shared_prefix.away"

moved=$(mktemp -d)

cp -R "$stage" "$moved/game"
(cd / && env SDL_VIDEO_DRIVER=dummy "$moved/game/template_game" --frames 30) > "$work/system-distribution.run.log" 2>&1
check "the package starts with the SDL3 it holds" test $? -eq 0

rm -rf "$moved"
mv "$shared_prefix.away" "$shared_prefix"

rm "$shared_prefix/share/licenses/SDL3/LICENSE.txt"
build_game system-no-license "$shared_prefix" Release -DOLY_DISTRIBUTION=ON
check "a distribution stops with no license of SDL3" test $? -ne 0
check "it names OLY_SDL3_LICENSE_FILE" grep -q OLY_SDL3_LICENSE_FILE "$work/system-no-license.log"

cmake -S "$game" -B "$work/system-no-license" "-DOLY_SDL3_LICENSE_FILE=$sdl3_source/LICENSE.txt" > "$work/system-license-file.log" 2>&1
check "OLY_SDL3_LICENSE_FILE gives the license" test $? -eq 0

finish
