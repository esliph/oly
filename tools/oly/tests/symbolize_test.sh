. "$(dirname "$0")/assert.sh"

work=$(mktemp -d)
trap 'rm -rf "$logs" "$work"' EXIT

# Stub tools that record their calls. addr2line answers one function and one place per address, and two pairs (an inlined call)
# for 0x2f. objdump -p answers an ImageBase.
stubs=$work/stubs
mkdir "$stubs"

cat > "$stubs/addr2line" <<'STUB'
#!/bin/sh
if [ "$1" = --help ]; then
  echo "addr2line: supported targets: elf64-x86-64 ${STUB_PEI:+pei-x86-64}"
  exit 0
fi

echo "addr2line $*" >> "$TOOL_LOG"

for last; do :; done

case $last in
  0x2f)
    printf 'inner\ninner.cpp:3\nouter\nouter.cpp:9\n'
    ;;
  *)
    printf 'function_%s\nfile_%s.cpp:10\n' "$last" "$last"
    ;;
esac
STUB

cat > "$stubs/objdump" <<'STUB'
#!/bin/sh
echo "objdump $*" >> "$TOOL_LOG"
printf 'ImageBase\t\t0000000140000000\n'
STUB

cat > "$stubs/docker" <<'STUB'
#!/bin/sh
echo "$*" >> "$DOCKER_LOG"
STUB

chmod +x "$stubs/addr2line" "$stubs/objdump" "$stubs/docker"

export TOOL_LOG=$work/tools.log
export DOCKER_LOG=$work/docker.log
PATH=$stubs:$PATH

run_task "$work" new meu-jogo --environment native

project=$work/meu-jogo

write_log() {
  cat > "$1" <<LOG
oly crash log 1
game: meu_jogo
version: 1.0.0
engine: 0.2.0 829e67d
platform: ${3:-linux-x64}
module: ${4:-meu_jogo}
build id: ${2:-abcd1234}
date: 2026-12-17T14:05:34Z
error: signal 11 at 0x0
thread: 1234
frame 0: ${4:-meu_jogo}+0x1690
frame 1: ${4:-meu_jogo}+0x2f0
frame 2: libc.so.6+0x2a1ca
frame 3: unknown+0x7ffc1234
LOG
}

add_symbols() {
  mkdir -p "$project/dist/meu_jogo-1.0.0-$2-symbols/$1"
  echo debug > "$project/dist/meu_jogo-1.0.0-$2-symbols/$1/$3"
}

tool_has() {
  grep -qF -- "$1" "$TOOL_LOG"
}

no_tool_call() {
  [ ! -s "$TOOL_LOG" ]
}

out_has() {
  grep -qxF -- "$1" "$logs/out"
}

write_log "$project/crash.log"
add_symbols abcd1234 linux-x64 meu_jogo.debug

: > "$TOOL_LOG"
run_task "$project" symbolize crash.log

check "linux: exit 0" exit_is 0
check "linux: frame 0 looks up its offset" tool_has "-e dist/meu_jogo-1.0.0-linux-x64-symbols/abcd1234/meu_jogo.debug 0x1690"
check "linux: frame 1 looks up its offset minus 1" tool_has " 0x2ef"
check "linux: the address is not shifted" sh -c "! grep -q 0x140 '$TOOL_LOG'"
check "linux: a frame gets its function, file and line" out_has "frame 0: meu_jogo+0x1690 function_0x1690 file_0x1690.cpp:10"
check "linux: the header is printed as it is" out_has "build id: abcd1234"
check "linux: a frame of another module is unchanged" out_has "frame 2: libc.so.6+0x2a1ca"
check "linux: an unknown frame is unchanged" out_has "frame 3: unknown+0x7ffc1234"
check "linux: no frame of another module is looked up" sh -c "! grep -q 0x2a1c '$TOOL_LOG'"

cat > "$work/inline.log" <<'LOG'
oly crash log 1
game: meu_jogo
version: 1.0.0
engine: 0.2.0 829e67d
platform: linux-x64
module: meu_jogo
build id: abcd1234
date: 2026-12-17T14:05:34Z
error: signal 11 at 0x0
thread: 1234
frame 0: meu_jogo+0x2f
frame 1: meu_jogo+0x30
LOG

run_task "$project" symbolize "$work/inline.log"

check "inlined: the innermost call is on the frame line" out_has "frame 0: meu_jogo+0x2f inner inner.cpp:3"
check "inlined: the caller is on an indented line" out_has "    outer outer.cpp:9"
check "inlined: frame 1 looks up its offset minus 1, which is 0x2f" sh -c "grep -q 'frame 1: meu_jogo+0x30 inner inner.cpp:3' '$logs/out'"

write_log "$project/windows.log" 5a489da0 windows-x64 meu_jogo.exe
add_symbols 5a489da0 windows-x64 meu_jogo.exe.debug
: > "$TOOL_LOG"
export STUB_PEI=1
run_task "$project" symbolize windows.log
unset STUB_PEI

check "windows: exit 0" exit_is 0
check "windows: reads the ImageBase" tool_has "objdump -p dist/meu_jogo-1.0.0-windows-x64-symbols/5a489da0/meu_jogo.exe.debug"
check "windows: frame 0 adds the ImageBase" tool_has " 0x140001690"
check "windows: frame 1 adds the ImageBase and subtracts 1" tool_has " 0x1400002ef"

: > "$TOOL_LOG"
run_task "$project" symbolize windows.log

check "windows with no tool for PE: exit 1" exit_is 1
check "windows with no tool for PE: suggests --docker" stderr_has "--docker"
check "windows with no tool for PE: runs no addr2line" no_tool_call

mkdir "$work/mingw"
cp "$stubs/addr2line" "$work/mingw/x86_64-w64-mingw32-addr2line"
cp "$stubs/objdump" "$work/mingw/x86_64-w64-mingw32-objdump"
: > "$TOOL_LOG"
PATH=$work/mingw:$PATH run_task "$project" symbolize windows.log

check "windows with the MinGW tools: exit 0" exit_is 0
check "windows with the MinGW tools: frame 0 adds the ImageBase" tool_has " 0x140001690"

write_log "$project/other.log" ffff0000
: > "$TOOL_LOG"
run_task "$project" symbolize other.log

check "no symbols: exit 1" exit_is 1
check "no symbols: names the build id" stderr_has "ffff0000"
check "no symbols: runs no addr2line" no_tool_call

write_log "$project/none.log" none
run_task "$project" symbolize none.log

check "no build id in the log: exit 1" exit_is 1
check "no build id in the log: says so" stderr_has "no build id"

mkdir -p "$work/saved/meu_jogo-1.0.0-linux-x64-symbols/ffff0000"
echo debug > "$work/saved/meu_jogo-1.0.0-linux-x64-symbols/ffff0000/meu_jogo.debug"
: > "$TOOL_LOG"
run_task "$project" symbolize other.log --symbols "$work/saved"

check "--symbols after the log: exit 0" exit_is 0
check "--symbols after the log: reads that folder" tool_has "-e $work/saved/meu_jogo-1.0.0-linux-x64-symbols/ffff0000/meu_jogo.debug"

: > "$TOOL_LOG"
run_task "$project" symbolize --symbols "$work/saved" other.log

check "--symbols before the log: exit 0" exit_is 0

mkdir -p "$work/direct/ffff0000"
echo debug > "$work/direct/ffff0000/meu_jogo.debug"
run_task "$project" symbolize other.log --symbols "$work/direct"

check "--symbols may be the symbols folder itself: exit 0" exit_is 0

run_task "$project" symbolize abcd.log --symbols "$work/none-here"

check "a log that does not exist: exit 64" exit_is 64

sed 's/$/\r/' "$project/crash.log" > "$project/crlf.log"
run_task "$project" symbolize crlf.log

check "CRLF: exit 0" exit_is 0
check "CRLF: the frame is annotated" out_has "frame 0: meu_jogo+0x1690 function_0x1690 file_0x1690.cpp:10"
check "CRLF: the output has no CR" sh -c "! grep -q \"\$(printf '\\r')\" '$logs/out'"

bad_log() {
  write_log "$project/bad.log"
  sed "$1" "$project/bad.log" > "$project/bad2.log"
}

bad_log 's|^version: .*|version: ../../x|'
: > "$TOOL_LOG"
run_task "$project" symbolize bad2.log

check "version ../../x: exit 64" exit_is 64
check "version ../../x: names the field" stderr_has "invalid version"
check "version ../../x: runs no tool" no_tool_call

bad_log 's|^frame 0: .*|frame 0: meu_jogo+0x1;ls|'
: > "$TOOL_LOG"
run_task "$project" symbolize bad2.log

check "offset 0x1;ls: exit 64" exit_is 64
check "offset 0x1;ls: runs no tool" no_tool_call

bad_log 's|^build id: .*|build id: ../x|'
run_task "$project" symbolize bad2.log

check "build id ../x: exit 64" exit_is 64

bad_log 's|^module: .*|module: ../meu_jogo|'
run_task "$project" symbolize bad2.log

check "module ../meu_jogo: exit 64" exit_is 64

bad_log 's|^platform: .*|platform: macos|'
run_task "$project" symbolize bad2.log

check "platform macos: exit 64" exit_is 64

bad_log '1s|.*|oly crash log 2|'
: > "$TOOL_LOG"
run_task "$project" symbolize bad2.log

check "another first line: exit 64" exit_is 64
check "another first line: runs no tool" no_tool_call

bad_log '/^game: /d'
run_task "$project" symbolize bad2.log

check "a missing field: exit 64" exit_is 64

run_task "$project" symbolize

check "no log: exit 64" exit_is 64
check "no log: usage" stderr_has "usage: oly symbolize <crash.log>"

run_task "$project" symbolize crash.log other.log

check "two logs: exit 64" exit_is 64

run_task "$project" symbolize crash.log --bogus

check "unknown option: exit 64" exit_is 64

: > "$DOCKER_LOG"
: > "$TOOL_LOG"
run_task "$project" symbolize crash.log --docker

check "--docker: exit 0" exit_is 0
check "--docker: runs in the dev image, with --host" sh -c "grep -qF ' dev sh ' '$DOCKER_LOG' && grep -qF 'symbolize --host' '$DOCKER_LOG'"
check "--docker: the container reads the copy of the log" sh -c "grep -qF 'build/symbolize/crash.log' '$DOCKER_LOG'"
check "--docker: copies the log to build/symbolize/" test -f "$project/build/symbolize/crash.log"
check "--docker: runs no tool on the host" no_tool_call

: > "$DOCKER_LOG"
run_task "$project" symbolize other.log --symbols "$work/saved" --docker

check "--docker --symbols: copies the symbols" test -f "$project/build/symbolize/symbols/meu_jogo-1.0.0-linux-x64-symbols/ffff0000/meu_jogo.debug"
check "--docker --symbols: the container reads the copy" sh -c "grep -qF -- '--symbols build/symbolize/symbols' '$DOCKER_LOG'"

: > "$DOCKER_LOG"
bad_log 's|^version: .*|version: ../../x|'
run_task "$project" symbolize bad2.log --docker

check "--docker with a bad log: exit 64" exit_is 64
check "--docker with a bad log: starts no container" sh -c "[ ! -s '$DOCKER_LOG' ]"

finish
