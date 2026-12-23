#!/bin/sh
# Runs in the wasm container, where the checkout is mounted at /app. s5.sh starts it; it never runs on the host.
# Builds enxame_s5 for web with asserts on (Release would turn them off), checks the flags of its build and runs the
# web tests. When the S5 hash differs, it writes the web trace of S5 and compares it with the native trace in
# ENXAME_NATIVE_TRACE (a path relative to /app), if set.
set -eu

cd /app

directory=games/enxame/build/web-s5
webTrace="$directory/trace_web_S5.txt"

fail() {
  echo "s5: $1" >&2
  exit 1
}

# An incremental build does not recompile or relink, so the lines the checks below look for would be missing.
rm -rf "$directory"

cmake -S games/enxame -B "$directory" \
  -DCMAKE_TOOLCHAIN_FILE=/emsdk/upstream/emscripten/cmake/Modules/Platform/Emscripten.cmake \
  -DCMAKE_BUILD_TYPE=Release \
  -DOLY_ENABLE_ASSERTS=1 \
  -DFETCHCONTENT_SOURCE_DIR_OLY=/app \
  -DOLY_SCHEMA_TOOL=/app/build/schema-tool/bin/oly-schema

cmake --build "$directory" --target enxame_s5 -j "$(nproc)" --verbose > "$directory/build.log" 2>&1 || {
  tail -n 100 "$directory/build.log"
  fail "enxame_s5 did not build (log: $directory/build.log)"
}

# Without them the web hash may differ from native for a reason this run does not show.
grep -- '-ffp-contract=off' "$directory/build.log" | grep -q 'games/enxame/native/horde\.cpp' || fail "horde.cpp compiles without -ffp-contract=off"
grep -- '-DOLY_ENABLE_ASSERTS=1' "$directory/build.log" | grep -q 'games/enxame/native/horde\.cpp' || fail "horde.cpp compiles without -DOLY_ENABLE_ASSERTS=1"
grep -- '-sNODERAWFS=1' "$directory/build.log" | grep -q 'enxame_s5\.mjs' || fail "enxame_s5 links without -sNODERAWFS=1"

if ctest --test-dir "$directory" -R '^enxame\.web\.' --output-on-failure; then
  exit 0
fi

grep -q ':enxame\.web\.hash\.S5$' "$directory/Testing/Temporary/LastTestsFailed.log" || fail "a web test failed"

node games/enxame/web/run.mjs "/app/$directory/games/enxame_s5.mjs" --headless --scenario S5 --size 2000 --threads 1 --commit test \
  --out "$directory/trace_web_S5.json" --hash-trace "$webTrace" || fail "the web trace run failed"

echo "s5: web trace of S5 in $webTrace"

if [ -z "${ENXAME_NATIVE_TRACE:-}" ]; then
  echo "s5: to find the first diverging step, write a native trace with the native binary and rerun with it:" >&2
  echo "s5:   enxame --headless --scenario S5 --size 2000 --threads 1 --commit test --out s5.json --hash-trace <file>" >&2
  echo "s5:   ENXAME_NATIVE_TRACE=<file relative to the repository root> sh games/enxame/web/s5.sh" >&2
  fail "enxame.web.hash.S5 failed and there is no native trace to compare with"
fi

comparison=$(awk '
  NR == FNR { native[FNR] = $0; nativeCount = FNR; next }
  native[FNR] != $0 { print "first diverging line " FNR ": native \"" native[FNR] "\", web \"" $0 "\""; found = 1; exit }
  END {
    if (!found && FNR != nativeCount) { print "the traces agree on their common lines; native has " nativeCount " lines, web " FNR }
    if (!found && FNR == nativeCount) { print "the traces are equal" }
  }' "$ENXAME_NATIVE_TRACE" "$webTrace")

echo "s5: $comparison" >&2

case "$comparison" in
  "the traces are equal") fail "enxame.web.hash.S5 failed although the traces are equal" ;;
  *) fail "the web hash of S5 differs from native: $comparison" ;;
esac
