# The Enxame with the prebuilt engine: built from the checkout and against the engine package, in Debug and in Release. Every
# scenario must give the same worldHash on both builds, with 1 and with 8 threads. Run it in the dev or in the windows image,
# after ./spur engine-package:
#
#   ./spur dev sh games/enxame/tests/engine_package_gate.sh linux build/engine-package
#   ./spur windows sh games/enxame/tests/engine_package_gate.sh windows build/engine-package
platform=${1:-}
archives=${2:-}

[ "$#" -eq 2 ] || { echo "usage: engine_package_gate.sh linux|windows <folder of the archive>" >&2; exit 64; }

case $platform in
  linux)
    package_platform=linux-x64
    toolchain=
    runner=
    executable=enxame
    output_prefix=
    ;;
  windows)
    package_platform=windows-x64-msvcrt
    toolchain=cmake/toolchains/mingw-w64.cmake
    runner=wine
    executable=enxame.exe
    output_prefix=Z:
    export WINEDEBUG=-all
    ;;
  *)
    echo "platform is linux or windows: $platform" >&2
    exit 64
    ;;
esac

game=$(cd "$(dirname "$0")/.." && pwd)
repository=$(cd "$game/../.." && pwd)
version=$(sed -n 's/^project(Oly VERSION \([0-9.]*\).*/\1/p' "$repository/CMakeLists.txt")
name=oly-$version-$package_platform
archive=$archives/$name.tar.gz
[ -f "$archive" ] || { echo "no archive at $archive: run ./spur engine-package $package_platform" >&2; exit 1; }

work=$repository/build/engine-package/enxame-$platform
sources=$repository/build/engine-package/$package_platform/Debug/_deps
failures=0

rm -rf "$work"
mkdir -p "$work/results"
tar -xzf "$archive" -C "$work" || exit 1

# The first wine of a container makes its prefix, which runs that start together would make at the same time.
if [ "$platform" = windows ]; then
  wineboot --init > /dev/null 2>&1
fi

check() {
  description=$1
  shift

  if "$@"; then
    printf 'ok   %s\n' "$description"
  else
    printf 'FAIL %s\n' "$description"
    failures=$((failures + 1))
  fi
}

# build <configuration> <source|package>
build() {
  directory=$work/$1-$2
  engine_source=$repository
  package_config=

  if [ "$2" = package ]; then
    engine_source=
    package_config=$work/$name/lib/cmake/Oly
  fi

  cmake -S "$game" -B "$directory" "-DCMAKE_BUILD_TYPE=$1" ${toolchain:+"-DCMAKE_TOOLCHAIN_FILE=$repository/$toolchain"} -DOLY_BUILD_NATIVE_HOST=ON \
    "-DFETCHCONTENT_SOURCE_DIR_OLY=$engine_source" "-Doly_DIR=$package_config" \
    "-DFETCHCONTENT_SOURCE_DIR_SDL3=$sources/sdl3-src" "-DFETCHCONTENT_SOURCE_DIR_IMGUI=$sources/imgui-src" > "$directory.log" 2>&1 \
    && cmake --build "$directory" --target enxame enxame_assets -j "${OLY_BUILD_JOBS:-3}" >> "$directory.log" 2>&1 \
    && touch "$directory.built"
}

for configuration in Debug Release; do
  for engine in source package; do
    build "$configuration" "$engine" &
  done
done
wait

for configuration in Debug Release; do
  for engine in source package; do
    check "$configuration, engine from $engine: builds" test -f "$work/$configuration-$engine.built"
    [ -f "$work/$configuration-$engine.built" ] || tail -n 30 "$work/$configuration-$engine.log"
  done

  check "$configuration: the package build has no engine source" test ! -e "$work/$configuration-package/_deps/oly-src"
done

[ "$failures" -eq 0 ] || { printf '%s failed\n' "$failures"; exit 1; }

# One run per line: <configuration> <engine> <scenario> <size> <steps> <threads>. S4 compares two worlds itself and answers with
# its exit code.
runs() {
  for configuration in Debug Release; do
    for engine in source package; do
      for scenario in "S1 1000 120" "S2 50000 120" "S3 10000 120" "S5 2000 10000" "S6 1000 120" "S7 10000 1700" "S8 2000 50" "S8w 2000 100"; do
        printf '%s %s %s 1\n' "$configuration" "$engine" "$scenario"
        printf '%s %s %s 8\n' "$configuration" "$engine" "$scenario"
      done

      printf '%s %s S4 1000 0 1\n' "$configuration" "$engine"
    done
  done
}

# Runs one line of runs(): the exit code goes to <result>.exit and the worldHash to <result>.hash.
cat > "$work/measure.sh" << 'MEASURE'
result=$WORK/results/$1-$2-$3-$6
steps="--steps $5"

if [ "$3" = S4 ]; then
  steps=
fi

cd "$WORK/$1-$2/games" || exit 1
$RUNNER "./$EXECUTABLE" --headless --scenario "$3" --size "$4" $steps --threads "$6" --commit gate --out "$OUTPUT_PREFIX$result.json" > "$result.log" 2>&1
echo $? > "$result.exit"
sed -n 's/.*"worldHash": *"\([^"]*\)".*/\1/p' "$result.json" 2> /dev/null | head -n 1 > "$result.hash"
MEASURE

# Four at a time: a hash does not depend on the load.
runs | WORK=$work RUNNER=$runner EXECUTABLE=$executable OUTPUT_PREFIX=$output_prefix xargs -P 4 -L 1 sh "$work/measure.sh"

# same_hash <configuration> <scenario>
same_hash() {
  expected=$(cat "$work/results/$1-source-$2-1.hash")
  [ -n "$expected" ] || return 1

  for engine in source package; do
    for threads in 1 8; do
      [ "$(cat "$work/results/$1-$engine-$2-$threads.exit")" = 0 ] || return 1
      [ "$(cat "$work/results/$1-$engine-$2-$threads.hash")" = "$expected" ] || return 1
    done
  done
}

for configuration in Debug Release; do
  for scenario in S1 S2 S3 S5 S6 S7 S8 S8w; do
    check "$configuration $scenario: the same worldHash with both engines, with 1 and 8 threads" same_hash "$configuration" "$scenario"
  done

  check "$configuration S8 is not an empty world" test "$(cat "$work/results/$configuration-package-S8-1.hash")" != 0xcbf29ce484222325

  for engine in source package; do
    check "$configuration S4, engine from $engine: both worlds restore like the saved ones" test "$(cat "$work/results/$configuration-$engine-S4-1.exit")" = 0
  done
done

[ "$failures" -eq 0 ] || { printf '%s failed\n' "$failures"; exit 1; }
