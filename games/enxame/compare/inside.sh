#!/bin/sh
# Runs in the dev container, where the checkout is mounted at /app. compare.sh starts it; it never runs on the host.
#
#   inside.sh build <dir>...
#   inside.sh compare <dir-a> <dir-b> <commit-a> <commit-b> <results>
#   inside.sh overhead <dir> <commit> <results>
#   inside.sh single <dir> <commit> <scenario> <results>
#
# <dir-*> are checkouts of the two commits and <results> a folder, all relative to /app. The environment holds
# ENXAME_REPETITIONS (default 10), ENXAME_STEPS (empty: the frozen run length), ENXAME_THREADS (empty: no --threads),
# ENXAME_RUN_ARGUMENTS (empty: none; options added to the runs of `single` and to both sides of `compare`, such as "--render-workload --pipelined" or "--timing off") and
# ENXAME_SCENARIOS (empty: every run both commits list; else the scenarios `compare` keeps, separated by spaces, such as "S1").
set -eu

repetitions="${ENXAME_REPETITIONS:-10}"
warmUpFolder="${TMPDIR:-/tmp}"
stepArguments=""
threadArguments=""
runArguments="${ENXAME_RUN_ARGUMENTS:-}"
scenarios="${ENXAME_SCENARIOS:-}"

if [ -n "${ENXAME_STEPS:-}" ]; then
  stepArguments="--steps $ENXAME_STEPS"
fi

if [ -n "${ENXAME_THREADS:-}" ]; then
  threadArguments="--threads $ENXAME_THREADS"
fi

fail() {
  echo "compare: $1" >&2
  exit 1
}

build() {
  (cd "/app/$1/games/enxame" && OLY_ENGINE_DIR="/app/$1" OLY_IN_DOCKER=1 sh ./oly build --release)
}

binaryOf() {
  echo "/app/$1/games/enxame/build/cmake-release-docker/games/enxame"
}

# run <binary> <commit> <scenario> <size> <repetition> <side folder> [extra arguments...]
run() {
  binary="$1"
  commit="$2"
  scenario="$3"
  size="$4"
  repetition="$5"
  folder="$6"
  shift 6

  # stepArguments is deliberately unquoted: it holds an option and its number.
  "$binary" --headless --scenario "$scenario" --size "$size" $stepArguments --commit "$commit" --out "$folder/$scenario-$size-$repetition.json" "$@" > /dev/null
}

# Commit B's run: phase 0's binary has no --threads, so only B takes it. threadArguments is unquoted for the same reason as stepArguments.
runB() {
  # shellcheck disable=SC2086
  run "$@" $threadArguments
}

# The first process of a session runs cold, and the repetitions alternate A then B, so it would always be A's. One
# discarded pair absorbs that before the first repetition. The caller runs the pair; this removes its output.
discardWarmUp() {
  rm -f "$warmUpFolder/$1-$2-warmup.json"
}

summarize() {
  python3 -I /app/games/enxame/compare/summarize.py "$1" --a-label "$2" --b-label "$3"
}

compare() {
  dirA="$1"
  dirB="$2"
  commitA="$3"
  commitB="$4"
  results="/app/$5"

  build "$dirA"
  build "$dirB"

  binaryA="$(binaryOf "$dirA")"
  binaryB="$(binaryOf "$dirB")"

  mkdir -p "$results/a" "$results/b"

  listA="$warmUpFolder/runs-a.txt"
  listB="$warmUpFolder/runs-b.txt"

  "$binaryA" --list > "$listA"
  "$binaryB" --list > "$listB"

  # grep exits 1 when it selects nothing, which is a valid answer here.
  runs="$(grep -Fx -f "$listB" "$listA" || true)"

  [ -n "$runs" ] || fail "the two commits list no run in common"

  if [ -n "$scenarios" ]; then
    runs="$(echo "$runs" | awk -v keep=" $scenarios " 'index(keep, " " $1 " ")')"

    [ -n "$runs" ] || fail "the two commits list no run of $scenarios"
  fi

  {
    grep -vFx -f "$listB" "$listA" || true
    grep -vFx -f "$listA" "$listB" || true
  } > "$results/one-side.txt"

  echo "$runs" | while read -r scenario size; do
    # runArguments is unquoted: it holds options and their values.
    # shellcheck disable=SC2086
    run "$binaryA" "$commitA" "$scenario" "$size" warmup "$warmUpFolder" $runArguments
    # shellcheck disable=SC2086
    runB "$binaryB" "$commitB" "$scenario" "$size" warmup "$warmUpFolder" $runArguments
    discardWarmUp "$scenario" "$size"

    repetition=1

    while [ "$repetition" -le "$repetitions" ]; do
      # shellcheck disable=SC2086
      run "$binaryA" "$commitA" "$scenario" "$size" "$repetition" "$results/a" $runArguments
      # shellcheck disable=SC2086
      runB "$binaryB" "$commitB" "$scenario" "$size" "$repetition" "$results/b" $runArguments
      repetition=$((repetition + 1))
    done
  done

  summarize "$results" A B
}

overhead() {
  dir="$1"
  commit="$2"
  results="/app/$3"

  build "$dir"

  binary="$(binaryOf "$dir")"

  mkdir -p "$results/a" "$results/b"

  run "$binary" "$commit" S1 10000 warmup "$warmUpFolder" --timing off
  run "$binary" "$commit" S1 10000 warmup "$warmUpFolder" --timing on
  discardWarmUp S1 10000

  repetition=1

  while [ "$repetition" -le "$repetitions" ]; do
    run "$binary" "$commit" S1 10000 "$repetition" "$results/a" --timing off
    run "$binary" "$commit" S1 10000 "$repetition" "$results/b" --timing on
    repetition=$((repetition + 1))
  done

  summarize "$results" "timing off" "timing on"
}

single() {
  dir="$1"
  commit="$2"
  scenarioName="$3"
  results="/app/$4"

  build "$dir"

  binary="$(binaryOf "$dir")"

  runs="$("$binary" --list | grep "^$scenarioName " || true)"

  [ -n "$runs" ] || fail "the commit lists no run of $scenarioName"

  mkdir -p "$results/a"

  echo "$runs" | while read -r scenario size; do
    # shellcheck disable=SC2086
    runB "$binary" "$commit" "$scenario" "$size" warmup "$warmUpFolder" $runArguments
    discardWarmUp "$scenario" "$size"

    repetition=1

    while [ "$repetition" -le "$repetitions" ]; do
      # shellcheck disable=SC2086
      runB "$binary" "$commit" "$scenario" "$size" "$repetition" "$results/a" $runArguments
      repetition=$((repetition + 1))
    done
  done

  python3 -I /app/games/enxame/compare/summarize.py "$results" --single --a-label "$scenarioName"
}

mode="${1:-}"

[ "$#" -gt 0 ] && shift

case "$mode" in
  build)
    [ "$#" -ge 1 ] || fail "usage: inside.sh build <dir>..."

    for dir in "$@"; do
      build "$dir"
    done
    ;;
  compare)
    [ "$#" -eq 5 ] || fail "usage: inside.sh compare <dir-a> <dir-b> <commit-a> <commit-b> <results>"
    compare "$@"
    ;;
  overhead)
    [ "$#" -eq 3 ] || fail "usage: inside.sh overhead <dir> <commit> <results>"
    overhead "$@"
    ;;
  single)
    [ "$#" -eq 4 ] || fail "usage: inside.sh single <dir> <commit> <scenario> <results>"
    single "$@"
    ;;
  *)
    fail "usage: inside.sh build|compare|overhead|single ..."
    ;;
esac
