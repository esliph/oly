# oly_modes_run.sh <work> <engine package> <engine package archive> <SDL3 source> <imgui source> <stb source>: one game folder, built by the
# real oly from source, pinned, in local mode and pinned again, in the same build/cmake.
. "$(dirname "$0")/../../oly/tests/assert.sh"

work=$1
package=$2
archive=$3
sdl3_source=$4
imgui_source=$5
stb_source=$6
version=$(sed -n 's/^project(Oly VERSION \([0-9.]*\).*/\1/p' "$repository/CMakeLists.txt")
commit=$(git -C "$repository" rev-parse HEAD)
release=$work/release/download/v$version
game=$work/modes-game

mkdir -p "$release" "$work/release/latest/download"
sh "$repository/tools/release/package_tools.sh" "$version" linux-x64 "$package/bin/oly-schema" "$release" || exit 1
cp "$archive" "$release/"
printf '%s\n' "$version" > "$work/release/latest/download/VERSION"

export OLY_RELEASE_URL=file://$work/release OLY_HOME=$work/oly-home
unset OLY_ENGINE_DIR OLY_ENGINE_SOURCE_DIR OLY_PACKAGE_DIR

(cd "$work" && sh "$repository/tools/oly/oly" new modes-game --environment native) > "$work/modes-new.log" 2>&1
check "oly new makes a pinned game" test $? -eq 0

# The tag of this version is not published: the engine's source is the checkout's commit, and what the engine fetches is here.
sed -i -e "s|GIT_REPOSITORY .*|GIT_REPOSITORY file://$repository|" -e "s|GIT_TAG .*|GIT_TAG $commit|" -e '/GIT_SHALLOW/d' \
  -e "s|^include(FetchContent)|&\nset(FETCHCONTENT_SOURCE_DIR_SDL3 $sdl3_source)\nset(FETCHCONTENT_SOURCE_DIR_IMGUI $imgui_source)\nset(FETCHCONTENT_SOURCE_DIR_STB $stb_source)|" "$game/CMakeLists.txt"
cp "$game/CMakeLists.txt" "$work/modes-with-package.txt"
sed '/FIND_PACKAGE_ARGS/d; s|GIT_TAG .*|&)|' "$work/modes-with-package.txt" > "$work/modes-from-source.txt"

cache_is() {
  grep -qE "^$1:[A-Z]+=$2\$" "$game/build/cmake/CMakeCache.txt"
}

# test_mode <name> <CMakeLists.txt> <oly> <source> <package config>
test_mode() {
  name=$1

  cp "$2" "$game/CMakeLists.txt"
  (cd "$game" && sh "$3" test) > "$work/modes-$name.log" 2>&1
  status=$?

  check "$name: oly test passes" test "$status" -eq 0

  [ "$status" -eq 0 ] || tail -n 30 "$work/modes-$name.log"

  check "$name: the cache names the engine's source" cache_is FETCHCONTENT_SOURCE_DIR_OLY "$4"
  check "$name: the cache names the package" cache_is oly_DIR "$5"
  check "$name: CMake warns about nothing" sh -c "! grep -A 8 'CMake Warning' '$work/modes-$name.log'"
}

package_config=$OLY_HOME/versions/$version/package/linux-x64/lib/cmake/Oly

test_mode from-source "$work/modes-from-source.txt" ./oly "" ""
test_mode pinned "$work/modes-with-package.txt" ./oly "" "$package_config"
export OLY_ENGINE_DIR=$repository
test_mode local "$work/modes-with-package.txt" "$repository/tools/oly/oly" "$repository" ""
unset OLY_ENGINE_DIR
test_mode pinned-again "$work/modes-with-package.txt" ./oly "" "$package_config"

finish
