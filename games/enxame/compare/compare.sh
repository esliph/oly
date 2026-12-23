#!/bin/sh
# Builds two commits of the Enxame in git worktrees and alternates their runs, to compare them in one session.
# Runs on the host (git fails inside the container, which mounts only the checkout).
#
#   sh games/enxame/compare/compare.sh <commit-A> <commit-B>
#   sh games/enxame/compare/compare.sh --overhead <commit>
#   sh games/enxame/compare/compare.sh --single <commit> <scenario>
#
# Results go to games/enxame/build/compare-results/<stamp>-<a7>-<b7>/ (<stamp>-<c7>-single/ with --single). ENXAME_REPETITIONS (default 10) and ENXAME_STEPS
# exist for a short check of this script: the baseline uses 10 repetitions and the frozen run length. ENXAME_THREADS adds --threads <n> to
# commit B (compare) or to the runs (single); commit A never gets it. ENXAME_BUILD_COMPOSE_FILE and ENXAME_RUN_COMPOSE_FILE give the build and
# the runs their own CPU quota. ENXAME_RUN_ARGUMENTS adds options to the runs of --single and to both sides of a compare. ENXAME_SCENARIOS keeps only the named scenarios in a compare (e.g. "S1").
set -eu

fail() {
  echo "compare: $1" >&2
  exit 1
}

resolve() {
  git rev-parse --verify "$1^{commit}" 2> /dev/null || fail "not a commit: $1"
}

cd "$(git rev-parse --show-toplevel)"

mode=compare

case "${1:-}" in
  --overhead)
    mode=overhead
    shift
    ;;
  --single)
    mode=single
    shift
    ;;
esac

expectedArguments=2

if [ "$mode" = overhead ]; then
  expectedArguments=1
fi

if [ "$#" -ne "$expectedArguments" ]; then
  fail "usage: compare.sh <commit-A> <commit-B> | compare.sh --overhead <commit> | compare.sh --single <commit> <scenario>"
fi

commitA="$(resolve "$1")"
commitB="$commitA"

if [ "$mode" = compare ]; then
  commitB="$(resolve "$2")"

  # A run that changes the workload is not a comparison of the engine. A workload file only one commit has belongs to a
  # run the other does not list.
  git diff --quiet --diff-filter=ad "$commitA" "$commitB" -- games/enxame/native/workloads/ || fail "the workloads differ between $1 and $2: measure $1 with $2's workloads first"
fi

mkdir -p games/enxame/build/compare

work="$(mktemp -d games/enxame/build/compare/run.XXXXXX)"

cleanup() {
  for side in a b; do
    if [ -d "$work/$side" ]; then
      git worktree remove --force "$work/$side" > /dev/null 2>&1 || true
    fi
  done

  rm -rf "$work"
  git worktree prune
}

trap cleanup EXIT INT TERM

stamp="$(date +%Y%m%d-%H%M%S)"
resultsSuffix="$(printf '%s' "$commitB" | cut -c1-7)"

if [ "$mode" = single ]; then
  resultsSuffix=single
fi

results="games/enxame/build/compare-results/$stamp-$(printf '%s' "$commitA" | cut -c1-7)-$resultsSuffix"

git worktree add --detach "$work/a" "$commitA" > /dev/null

if [ "$mode" = compare ]; then
  git worktree add --detach "$work/b" "$commitB" > /dev/null
fi

# The build and the runs may sit under different CPU quotas (the build under the usual cap, the runs on the cores a
# measurement needs). Each variable, when set, is the COMPOSE_FILE of its call only; the caller exports COMPOSE_PATH_SEPARATOR.
insideBuild() {
  if [ -n "${ENXAME_BUILD_COMPOSE_FILE:-}" ]; then
    COMPOSE_FILE="$ENXAME_BUILD_COMPOSE_FILE" ./spur dev sh games/enxame/compare/inside.sh build "$@"
  else
    ./spur dev sh games/enxame/compare/inside.sh build "$@"
  fi
}

insideRun() {
  if [ -n "${ENXAME_RUN_COMPOSE_FILE:-}" ]; then
    COMPOSE_FILE="$ENXAME_RUN_COMPOSE_FILE" ./spur dev env ENXAME_REPETITIONS="${ENXAME_REPETITIONS:-10}" ENXAME_STEPS="${ENXAME_STEPS:-}" ENXAME_THREADS="${ENXAME_THREADS:-}" ENXAME_RUN_ARGUMENTS="${ENXAME_RUN_ARGUMENTS:-}" ENXAME_SCENARIOS="${ENXAME_SCENARIOS:-}" sh games/enxame/compare/inside.sh "$@"
  else
    ./spur dev env ENXAME_REPETITIONS="${ENXAME_REPETITIONS:-10}" ENXAME_STEPS="${ENXAME_STEPS:-}" ENXAME_THREADS="${ENXAME_THREADS:-}" ENXAME_RUN_ARGUMENTS="${ENXAME_RUN_ARGUMENTS:-}" ENXAME_SCENARIOS="${ENXAME_SCENARIOS:-}" sh games/enxame/compare/inside.sh "$@"
  fi
}

if [ "$mode" = compare ]; then
  insideBuild "$work/a" "$work/b"
  insideRun compare "$work/a" "$work/b" "$commitA" "$commitB" "$results"
elif [ "$mode" = single ]; then
  insideBuild "$work/a"
  insideRun single "$work/a" "$commitA" "$2" "$results"
else
  insideBuild "$work/a"
  insideRun overhead "$work/a" "$commitA" "$results"
fi

echo "results: $results"
