#!/bin/sh
# build_images.sh <version> <registry> <staged root>: builds <registry>/oly-<image>:<version> for dev, wasm and windows:
# the engine images ./spur images made, plus the linux-x64 oly-tools of the staged release at /oly-tools and, in dev and windows,
# the engine package of its compiler at /oly-package.

version=${1:-}
registry=${2:-}
staged=${3:-}
root=$(cd "$(dirname "$0")/../.." && pwd)

fail() {
  printf 'build_images.sh: %s\n' "$2" >&2
  exit "$1"
}

[ "$#" -eq 3 ] || fail 64 "usage: build_images.sh <version> <registry> <staged root>"

release=$staged/download/v$version
linux_package=oly-$version-linux-x64
windows_package=oly-$version-windows-x64-msvcrt

context=$(mktemp -d)
trap 'rm -rf "$context"' EXIT

mkdir "$context/oly-tools"

# extract <archive> <folder>
extract() {
  [ -f "$release/$1" ] || fail 1 "missing $release/$1"
  tar -xzf "$release/$1" -C "$2" || fail 1 "could not extract $release/$1"
}

extract "oly-tools-$version-linux-x64.tar.gz" "$context/oly-tools"
extract "$linux_package.tar.gz" "$context"
extract "$windows_package.tar.gz" "$context"

if command -v cygpath > /dev/null 2>&1; then
  context=$(cygpath -m "$context")
fi

# build_image <image> <docker build arguments...>
build_image() {
  image=$1
  shift

  docker build -f "$root/tools/release/Dockerfile.tools" --build-arg "BASE=oly-engine-$image" -t "$registry/oly-$image:$version" "$@" "$context" \
    || fail 1 "could not build $registry/oly-$image:$version"
}

build_image wasm --target tools
build_image dev --target desktop --build-arg "ENGINE_PACKAGE=$linux_package"
build_image windows --target desktop --build-arg "ENGINE_PACKAGE=$windows_package"
