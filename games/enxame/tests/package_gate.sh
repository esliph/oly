# The Enxame as a player gets it: built --release and packaged, extracted outside the checkout and run from another folder. Every
# scenario must give the same worldHash on both builds, with 1 and with 8 threads, and the package must hold no development plugin.
# Run it in the dev or in the windows image:
#
#   ./spur dev sh games/enxame/tests/package_gate.sh linux
#   ./spur windows sh games/enxame/tests/package_gate.sh windows
platform=${1:-}

case $platform in
  linux | windows) ;;
  *)
    echo "usage: package_gate.sh linux|windows" >&2
    exit 64
    ;;
esac

game=$(cd "$(dirname "$0")/.." && pwd)
repository=$(cd "$game/../.." && pwd)
work=/tmp/enxame-gate
extracted="/tmp/Enxame jogo"
failures=0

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

if [ "$platform" = windows ]; then
  options="--platform windows"
  runner=wine
  executable=enxame.exe
  releaseDirectory=build/cmake-release-windows-docker
  outputPrefix=Z:
  nm=x86_64-w64-mingw32-nm
else
  options=
  runner=
  executable=enxame
  releaseDirectory=build/cmake-release-docker
  outputPrefix=
  nm=nm
fi

export OLY_ENGINE_DIR=$repository OLY_IN_DOCKER=1
rm -rf "$work" "$extracted"
mkdir -p "$work" "$extracted"

oly() {
  (cd "$game" && sh ./oly "$@")
}

oly build --release $options || exit 1
oly package $options || exit 1

name=enxame-$(sed -n 's/^OLY_GAME_VERSION=//p' "$game/oly.env")-$platform-x64

[ -f "$game/dist/$name.zip" ] || { echo "FAIL no dist/$name.zip" >&2; exit 1; }

(cd "$extracted" && cmake -E tar xf "$game/dist/$name.zip")

release=$game/$releaseDirectory/games/$executable
package=$extracted/$name/$executable

# measure <executable> <scenario> <size> <steps> <threads>: prints the worldHash of the run, or nothing when it fails.
measure() {
  output=$work/$2-$5-$$.json

  rm -f "$output"
  (cd / && $runner "$1" --headless --scenario "$2" --size "$3" --steps "$4" --threads "$5" --commit gate --out "$outputPrefix$output" > /dev/null 2>&1) || return 1
  sed -n 's/.*"worldHash": *"\([^"]*\)".*/\1/p' "$output" | head -n 1
}

same_hash() {
  scenario=$1
  size=$2
  steps=$3
  expected=$(measure "$release" "$scenario" "$size" "$steps" 1)

  [ -n "$expected" ] || return 1

  for threads in 1 8; do
    for built in "$release" "$package"; do
      [ "$(measure "$built" "$scenario" "$size" "$steps" "$threads")" = "$expected" ] || return 1
    done
  done

  printf '%s\n' "$expected" > "$work/$scenario.hash"
}

for run in "S1 1000 120" "S2 50000 120" "S3 10000 120" "S5 2000 10000" "S6 1000 120" "S7 10000 1700" "S8 2000 50" "S8w 2000 100"; do
  set -- $run
  check "$1 at $2 for $3 steps: the same worldHash on both builds, with 1 and 8 threads" same_hash "$1" "$2" "$3"
done

check "S8 is not an empty world" test "$(cat "$work/S8.hash" 2> /dev/null)" != 0xcbf29ce484222325

s4_restores() {
  (cd / && $runner "$package" --headless --scenario S4 --size 1000 --commit gate --out "$outputPrefix$work/S4.json" > /dev/null 2>&1)
}

check "S4: both worlds restore like the saved ones" s4_restores

symbols=$(ls "$game/dist/$name-symbols"/*/*.debug | head -n 1)

check "the symbols file exists" test -n "$symbols"
check "the symbols name the game's own code" sh -c "$nm -C '$symbols' | grep -q 'enxame::'"
check "no development plugin is in the symbols" sh -c "! $nm -C '$symbols' | grep -Eq 'oly::inspector|oly::profiler|ImGui'"

trace_refused() {
  (cd / && $runner "$package" --headless --scenario S1 --size 1000 --commit gate --out "$outputPrefix$work/trace.json" --trace "$outputPrefix$work/trace.json" > /dev/null 2> "$work/trace.err")
  [ $? -eq 64 ] && grep -q "this build has no profiler" "$work/trace.err"
}

check "--trace exits 64 with 'this build has no profiler'" trace_refused

if [ "$platform" = linux ]; then
  window_runs() {
    (cd / && SDL_VIDEO_DRIVER=offscreen "$package" --frames 120 --frame-report "$work/frame.json" > /dev/null 2>&1)
  }

  check "--frames 120 from / exits 0" window_runs
  check "--frame-report writes its file" test -s "$work/frame.json"
fi

[ "$failures" -eq 0 ] || { printf '%s failed\n' "$failures"; exit 1; }
