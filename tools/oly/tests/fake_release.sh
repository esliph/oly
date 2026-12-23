# Sourced by the tests that download: builds a release tree laid out as GitHub serves it, so OLY_RELEASE_URL=file://<tree> works.

# The stub spur prints what the launcher handed it, so a test can read it back.
write_stub_spur() {
  cat > "$1/spur" << 'STUB'
#!/bin/sh
printf 'tools=%s version=%s args=%s\n' "$OLY_TOOLS_DIR" "$OLY_VERSION" "$*"
STUB
}

# stamp_launcher <path> <version>: the repository's launcher, stamped with the version as a release does.
stamp_launcher() {
  sed "s/^OLY_LAUNCHER_VERSION=.*/OLY_LAUNCHER_VERSION=$2/" "$repository/tools/oly/oly" > "$1"
}

# install_global <path> <version>: a launcher installed at the path, as `curl -o` and `chmod +x` leave one.
install_global() {
  mkdir -p "$(dirname "$1")"
  stamp_launcher "$1" "$2"
  chmod +x "$1"
}

# add_release <tree> <version> [truncated|no-launcher]: download/v<version>/ holding the launcher and
# oly-tools-<version>-linux-x64.tar.gz, with a stub spur, an empty Spurfile and that launcher. truncated keeps its first
# 200 lines; no-launcher leaves it out of both.
add_release() {
  staging=$(mktemp -d)

  write_stub_spur "$staging"
  : > "$staging/Spurfile"

  files="spur Spurfile"

  if [ "${3:-}" != no-launcher ]; then
    stamp_launcher "$staging/oly" "$2"

    if [ "${3:-}" = truncated ]; then
      head -n 200 "$staging/oly" > "$staging/oly.cut"
      mv "$staging/oly.cut" "$staging/oly"
    fi

    files="$files oly"
  fi

  mkdir -p "$1/download/v$2"

  if [ -f "$staging/oly" ]; then
    cp "$staging/oly" "$1/download/v$2/oly"
  fi

  tar -czf "$1/download/v$2/oly-tools-$2-linux-x64.tar.gz" -C "$staging" $files
  rm -rf "$staging"
}

# set_latest <tree> <version>
set_latest() {
  mkdir -p "$1/latest/download"
  printf '%s\n' "$2" > "$1/latest/download/VERSION"
}

# fake_engine_package <folder>: what oly reads of an engine package, and enough bytes for a cut archive to be broken.
fake_engine_package() {
  mkdir -p "$1/lib/cmake/Oly"
  : > "$1/lib/cmake/Oly/OlyConfig.cmake"
  head -c 65536 /dev/urandom > "$1/lib/filler"
}

# add_engine_package <tree> <version> <platform> [cut]: download/v<version>/oly-<version>-<platform>.tar.gz. cut keeps its first half.
add_engine_package() {
  staging=$(mktemp -d)
  name=oly-$2-$3
  archive=$1/download/v$2/$name.tar.gz

  fake_engine_package "$staging/$name"
  mkdir -p "$1/download/v$2"
  tar -czf "$archive" -C "$staging" "$name"

  if [ "${4:-}" = cut ]; then
    head -c 32768 "$archive" > "$archive.cut"
    mv "$archive.cut" "$archive"
  fi

  rm -rf "$staging"
}
