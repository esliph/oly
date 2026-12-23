# Tests the host tasks of the Spurfile with stub docker, cmake and ctest programs: nothing here starts a container.
repository=$(cd "$(dirname "$0")/.." && pwd)
work=$(mktemp -d)
failures=0
trap 'rm -rf "$work"' EXIT

stubs=$work/stubs
windowsStubs=$work/windows-stubs
DOCKER_LOG=$work/docker.log
CMAKE_LOG=$work/cmake.log
CTEST_LOG=$work/ctest.log
export DOCKER_LOG CMAKE_LOG CTEST_LOG

mkdir -p "$stubs" "$windowsStubs"

cat > "$stubs/docker" << 'EOF'
#!/bin/sh
printf '%s | checkout=%s\n' "$*" "$OLY_CHECKOUT" >> "$DOCKER_LOG"
exit "${DOCKER_STUB_EXIT:-0}"
EOF

cat > "$stubs/cmake" << 'EOF'
#!/bin/sh
printf '%s\n' "$*" >> "$CMAKE_LOG"

case $1 in
  --build) exit "${CMAKE_STUB_BUILD_EXIT:-0}" ;;
esac
EOF

cat > "$stubs/ctest" << 'EOF'
#!/bin/sh
printf '%s | parallel=%s\n' "$*" "$CTEST_PARALLEL_LEVEL" >> "$CTEST_LOG"
EOF

# A Windows path is case-insensitive: the stub only has to exist, as Git Bash's does.
cat > "$windowsStubs/cygpath" << 'EOF'
#!/bin/sh
for argument; do last=$argument; done
printf '%s\n' "$last"
EOF

chmod +x "$stubs/docker" "$stubs/cmake" "$stubs/ctest" "$windowsStubs/cygpath"

# new_checkout <name>: a directory with the runner and the Spurfile, as a checkout has them.
new_checkout() {
  mkdir -p "$work/$1"
  cp "$repository/spur" "$repository/Spurfile" "$work/$1/"
}

# run_task <directory> <task> [arguments...]: leaves the exit code in $status; the output is in $work/out and $work/err.
# TEST_TOOLCHAIN is the image the task runs in; unset, the task runs on the host. TEST_PRESET, TEST_PARALLEL and
# TEST_CACHE are the host's PRESET, CTEST_PARALLEL_LEVEL and CCACHE_DIR.
run_task() {
  directory=$1
  shift
  status=0
  : > "$DOCKER_LOG"
  : > "$CMAKE_LOG"
  : > "$CTEST_LOG"

  (
    cd "$directory" &&
      env -u OLY_TOOLCHAIN -u OLY_CHECKOUT -u PRESET -u CTEST_PARALLEL_LEVEL -u CCACHE_DIR -u CCACHE_MAXSIZE \
        ${TEST_TOOLCHAIN:+OLY_TOOLCHAIN=$TEST_TOOLCHAIN} ${TEST_PRESET:+PRESET=$TEST_PRESET} \
        ${TEST_PARALLEL:+CTEST_PARALLEL_LEVEL=$TEST_PARALLEL} ${TEST_CACHE:+CCACHE_DIR=$TEST_CACHE} PATH="${TEST_PATH_PREFIX:-}$stubs:$PATH" sh ./spur "$@"
  ) > "$work/out" 2> "$work/err" || status=$?
}

# check <description> <command...>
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

exit_is() {
  [ "$status" -eq "$1" ]
}

docker_line_has() {
  grep -qF -- "$1" "$DOCKER_LOG"
}

cmake_line_has() {
  grep -qF -- "$1" "$CMAKE_LOG"
}

cmake_line_is() {
  grep -qxF -- "$1" "$CMAKE_LOG"
}

ctest_line_has() {
  grep -qF -- "$1" "$CTEST_LOG"
}

# ctest_parallel_is <value>: the CTEST_PARALLEL_LEVEL the last ctest saw; empty when it was unset.
ctest_parallel_is() {
  grep -q "parallel=$1\$" "$CTEST_LOG"
}

cmake_never_configured() {
  ! cmake_line_is "--preset dev"
}

log_is_empty() {
  [ ! -s "$1" ]
}

key_of() {
  run_task "$1" dev true
  sed -n 's/.*checkout=//p' "$DOCKER_LOG"
}

windows_key_of() {
  TEST_PATH_PREFIX=$windowsStubs:
  key_of "$1"
}

finish() {
  if [ "$failures" -gt 0 ]; then
    printf '%s failed\n' "$failures"
    exit 1
  fi
}

new_checkout one
new_checkout two
new_checkout case
new_checkout CASE

check "two checkouts have different keys" [ "$(key_of "$work/one")" != "$(key_of "$work/two")" ]
check "one checkout keeps its key" [ "$(key_of "$work/one")" = "$(key_of "$work/one")" ]
check "on Windows the case of the path does not change the key" [ "$(windows_key_of "$work/case")" = "$(windows_key_of "$work/CASE")" ]

run_task "$work/one" dev true

check "the compiler cache is the volume every checkout shares" docker_line_has "-e CCACHE_DIR=/ccache -e CCACHE_MAXSIZE=5G"

TEST_CACHE=/app/build/.ccache
run_task "$work/one" dev true

check "the cache folder of the host wins" docker_line_has "-e CCACHE_DIR=/app/build/.ccache"

TEST_CACHE=

key=$(key_of "$work/one")

run_task "$work/one" clean

check "clean succeeds" exit_is 0
check "clean removes only the volumes of this checkout" docker_line_has "volume rm -f oly-build-$key-dev oly-build-$key-debug-asan"

DOCKER_STUB_EXIT=1
export DOCKER_STUB_EXIT
run_task "$work/one" clean

check "clean fails when Docker fails" exit_is 1

unset DOCKER_STUB_EXIT

TEST_TOOLCHAIN=dev
run_task "$work/one" clean

check "clean inside a container is a usage error" exit_is 64

TEST_TOOLCHAIN=
run_task "$work/one" check

check "check without a module starts no container" log_is_empty "$DOCKER_LOG"
check "check without a module is a usage error" exit_is 64

run_task "$work/one" check ecs fuzz_vs_model extra

check "check with three arguments is a usage error" exit_is 64

TEST_TOOLCHAIN=dev
run_task "$work/one" check

check "check without a module is a usage error in the image too" exit_is 64

run_task "$work/one" check ecs

check "a new tree is configured" cmake_line_is "--preset dev"
check "a module builds its target" cmake_line_has "--build --preset dev -j 6 --target oly_tests_ecs"
check "a module skips the slow tests" ctest_line_has "--preset dev --no-tests=error -R ^ecs\\. -LE ^slow\$ | parallel=6"

run_task "$work/one" check ecs fuzz_vs_model

check "a suite builds its executable" cmake_line_has "--target ecs_fuzz_vs_model"
check "a suite runs even when it is slow" ctest_line_has "--no-tests=error -R ^ecs\\.fuzz_vs_model(\\.|\$) | parallel=6"

mkdir -p "$work/one/build/dev"
touch "$work/one/build/dev/CMakeCache.txt"
run_task "$work/one" check ecs

check "a tree with only CMakeCache.txt is configured again" cmake_line_is "--preset dev"

touch "$work/one/build/dev/build.ninja"
run_task "$work/one" check ecs

check "a tree with build.ninja is not configured again" cmake_never_configured

CMAKE_STUB_BUILD_EXIT=1
export CMAKE_STUB_BUILD_EXIT
run_task "$work/one" check ecs

check "a failed build fails the check" exit_is 1
check "a failed build does not reach ctest" log_is_empty "$CTEST_LOG"

unset CMAKE_STUB_BUILD_EXIT

TEST_PARALLEL=1
run_task "$work/one" check ecs

check "check keeps the parallelism of the host" ctest_parallel_is 1

run_task "$work/one" test

check "test keeps the parallelism of the host" ctest_parallel_is 1

TEST_PARALLEL=

run_task "$work/one" test

check "test runs 6 tests at a time by default" ctest_parallel_is 6

TEST_TOOLCHAIN=windows
TEST_PRESET=windows
run_task "$work/one" check ecs

check "the windows image runs one test at a time" ctest_parallel_is ""

TEST_TOOLCHAIN=
TEST_PRESET=

finish
