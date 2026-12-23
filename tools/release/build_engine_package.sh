#!/bin/sh
# build_engine_package.sh <platform> <version> <out folder>: writes <out folder>/oly-<version>-<platform>.tar.gz, the engine
# compiled in Debug and Release for find_package(Oly). It runs where the compiler of the platform is: the dev image, the
# windows image, or a Windows host with MSYS2 UCRT64.

platform=${1:-}
version=${2:-}
out=${3:-}
root=$(cd "$(dirname "$0")/../.." && pwd)

fail() {
  printf 'build_engine_package.sh: %s\n' "$2" >&2
  exit "$1"
}

[ "$#" -eq 3 ] || fail 64 "usage: build_engine_package.sh <linux-x64|windows-x64-msvcrt|windows-x64-ucrt> <version> <out folder>"

case $platform in
  linux-x64) platform_arguments= ;;
  windows-x64-msvcrt) platform_arguments="-DCMAKE_TOOLCHAIN_FILE=cmake/toolchains/mingw-w64.cmake" ;;
  windows-x64-ucrt) platform_arguments="-G Ninja" ;;
  *) fail 64 "platform is linux-x64, windows-x64-msvcrt or windows-x64-ucrt: $platform" ;;
esac

sh "$root/tools/release/check_version.sh" "$version" "$root" || exit $?

mkdir -p "$out" || fail 1 "could not create $out"
out=$(cd "$out" && pwd)
cd "$root" || fail 1 "could not enter $root"

# In a container the checkout belongs to another user, and git refuses to read it without this.
export GIT_CONFIG_COUNT=1 GIT_CONFIG_KEY_0=safe.directory GIT_CONFIG_VALUE_0='*'
git rev-parse --verify --quiet HEAD > /dev/null || fail 1 "the engine's commit is unknown: git cannot read $root"

# The path the compiler sees: Git Bash's /c/... is not in any file of the package.
checkout=$(cygpath -m "$root" 2> /dev/null || printf '%s' "$root")
builds=build/engine-package/$platform
name=oly-$version-$platform
prefix=$builds/$name
jobs=${OLY_BUILD_JOBS:-6}

# configure <Debug|Release> <flags> [arguments...]: the flags of one configuration, and not CMAKE_CXX_FLAGS, which would erase
# the -D__USE_MINGW_ANSI_STDIO=1 of the MinGW toolchain file. The engine does not compile with -Werror at -O3 -g.
configure() {
  configuration=$1
  suffix=$(printf '%s' "$1" | tr '[:lower:]' '[:upper:]')
  flags="$2 -ffile-prefix-map=$checkout=oly"
  shift 2

  cmake -S . -B "$builds/$configuration" $platform_arguments "-DCMAKE_BUILD_TYPE=$configuration" \
    "-DCMAKE_C_FLAGS_$suffix=$flags" "-DCMAKE_CXX_FLAGS_$suffix=$flags" \
    "-DOLY_PACKAGE_PLATFORM=$platform" -DOLY_INSTALL=ON -DOLY_BUILD_NATIVE_HOST=ON -DOLY_BUILD_TESTS=OFF -DOLY_BUILD_BENCH=OFF \
    -DOLY_BUILD_GAMES=OFF -DOLY_WERROR=OFF -DCMAKE_DEBUG_POSTFIX=d -DCMAKE_INSTALL_LIBDIR=lib "$@"
}

rm -rf "$prefix"
configure Debug -g || fail 1 "the Debug configure failed"

grep -qE '^OLY_ENGINE_COMMIT:INTERNAL=[0-9a-f]{40}(-dirty)?$' "$builds/Debug/CMakeCache.txt" || fail 1 "the engine's commit is unknown"

# Release compiles the sources Debug fetched, and configures while Debug builds.
configure Release "-O3 -DNDEBUG -g" "-DFETCHCONTENT_SOURCE_DIR_SDL3=$checkout/$builds/Debug/_deps/sdl3-src" \
  "-DFETCHCONTENT_SOURCE_DIR_IMGUI=$checkout/$builds/Debug/_deps/imgui-src" \
  "-DFETCHCONTENT_SOURCE_DIR_STB=$checkout/$builds/Debug/_deps/stb-src" > "$builds/release-configure.log" 2>&1 &
release_configure=$!

cmake --build "$builds/Debug" -j "$jobs" || fail 1 "the Debug build failed"
wait "$release_configure" || { cat "$builds/release-configure.log" >&2; fail 1 "the Release configure failed"; }
cmake --build "$builds/Release" -j "$jobs" || fail 1 "the Release build failed"

# Release last: both configurations install bin/oly-schema.
for configuration in Debug Release; do
  cmake --install "$builds/$configuration" --prefix "$prefix" > "$builds/install-$configuration.log" || fail 1 "the $configuration install failed"
done

# sdl3.pc names the build folder, and find_package does not read it.
rm -rf "$prefix/lib/pkgconfig"

# append_license <title> <file>
append_license() {
  printf '\n================ %s ================\n\n' "$1" >> "$prefix/LICENSES.txt"
  cat "$2" >> "$prefix/LICENSES.txt" || fail 1 "could not read the license of $1"
}

printf 'Licenses of the software in this package.\n' > "$prefix/LICENSES.txt"
append_license Oly "$prefix/share/oly/licenses/oly.txt"
append_license SDL3 "$prefix/share/oly/licenses/sdl3.txt"
append_license "Dear ImGui" "$prefix/share/oly/licenses/inspector_imgui.txt"
append_license stb_truetype "$prefix/share/oly/licenses/text2d.txt"
append_license stb_image_write "$prefix/share/oly/licenses/recorder.txt"
append_license "GCC runtime" "$prefix/lib/cmake/Oly/licenses/gcc-runtime.txt"

if [ "$platform" != linux-x64 ]; then
  append_license "mingw-w64 runtime" "$prefix/lib/cmake/Oly/licenses/mingw-w64-runtime.txt"
fi

# A name of its own until it is whole: an interrupted run leaves no archive to trust. A relative path, since tar takes C:/...
# for a remote host.
(cd "$builds" && tar --owner=0 --group=0 --numeric-owner -czf "$name.tar.gz.part" "$name") || fail 1 "could not write the archive"
mv "$builds/$name.tar.gz.part" "$out/$name.tar.gz" || fail 1 "could not move the archive to $out"

printf 'package: %s\n' "$out/$name.tar.gz"
