# Tests the host tasks of the Spurfile with stub docker, cmake and ctest programs: nothing here starts a container.
repository=$(cd "$(dirname "$0")/.." && pwd)
work=$(mktemp -d)
failures=0
trap 'rm -rf "$work"' EXIT

stubs=$work/stubs
windowsStubs=$work/windows-stubs
DOCKER_LOG=$work/docker.log
export DOCKER_LOG
mkdir -p "$stubs" "$windowsStubs"

cat > "$stubs/docker" << 'EOF'
#!/bin/sh
printf '%s | checkout=%s\n' "$*" "$OLY_CHECKOUT" >> "$DOCKER_LOG"
exit "${DOCKER_STUB_EXIT:-0}"
EOF

# A Windows path is case-insensitive: the stub only has to exist, as Git Bash's does.
cat > "$windowsStubs/cygpath" << 'EOF'
#!/bin/sh
for argument; do last=$argument; done
printf '%s\n' "$last"
EOF

chmod +x "$stubs/docker" "$windowsStubs/cygpath"

# new_checkout <name>: a directory with the runner and the Spurfile, as a checkout has them.
new_checkout() {
  mkdir -p "$work/$1"
  cp "$repository/spur" "$repository/Spurfile" "$work/$1/"
}

# run_task <directory> <task> [arguments...]: leaves the exit code in $status; the output is in $work/out and $work/err.
# TEST_TOOLCHAIN is the image the task runs in; unset, the task runs on the host.
run_task() {
  directory=$1
  shift
  status=0

  (
    cd "$directory" &&
      env -u OLY_TOOLCHAIN -u OLY_CHECKOUT ${TEST_TOOLCHAIN:+OLY_TOOLCHAIN=$TEST_TOOLCHAIN} \
        PATH="${TEST_PATH_PREFIX:-}$stubs:$PATH" sh ./spur "$@"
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

key_of() {
  : > "$DOCKER_LOG"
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

key=$(key_of "$work/one")
: > "$DOCKER_LOG"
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

finish
