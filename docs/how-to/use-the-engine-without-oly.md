# Use the engine without `oly`

[Docs](../README.md#how-to-guides)

Build a desktop game with CMake alone, against the prebuilt engine of a release. This page assumes a CMake project with a schema and a `main.cpp`, and the compiler the engine needs: GCC on Linux, MinGW on Windows ([Host requirements](../reference/cli.md#host-requirements)). A web game always compiles the engine from source.

## 1. Download the package

Take the archive of your platform from the release and extract it anywhere:

| Your compiler | Archive |
|---|---|
| GCC on Linux | `oly-<version>-linux-x64.tar.gz` |
| MSYS2 UCRT64 on Windows | `oly-<version>-windows-x64-ucrt.tar.gz` |
| MinGW with the MSVCRT runtime, such as Debian's cross-compiler | `oly-<version>-windows-x64-msvcrt.tar.gz` |

## 2. Find it in the game's `CMakeLists.txt`

```cmake
cmake_minimum_required(VERSION 3.25)
project(my_game LANGUAGES CXX C)

find_package(Oly <version> EXACT CONFIG REQUIRED COMPONENTS render2d)

oly_add_game(my_game
  ENVIRONMENT native
  DIMENSION 2d
  SCHEMA ${CMAKE_CURRENT_SOURCE_DIR}/my-game.oly
  SOURCES main.cpp
  DEPENDS ecs app input native_host
  PLUGINS render2d)
```

`COMPONENTS` is optional. It stops the configure when the package has no plugin of that name; `PLUGINS` is what turns one on ([`oly_add_game`](../reference/cmake.md#oly_add_game)).

## 3. Configure and build

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Debug -DCMAKE_PREFIX_PATH=<folder of the package>
cmake --build build
```

In a cross-build, the toolchain file may limit the search to its own root, so name the package's CMake folder instead:

```sh
cmake -S . -B build -DCMAKE_TOOLCHAIN_FILE=<mingw toolchain file> -DOly_DIR=<folder of the package>/lib/cmake/Oly
```

`Debug` stops a contract violation with `OLY_ASSERT`; `Release` checks nothing. When the package does not fit the compiler, the configure stops and says why ([The reasons](../reference/cmake.md#the-prebuilt-engine)).

## 4. Fall back to the source (optional)

To compile the engine when the package is missing or does not fit, replace `find_package` with:

```cmake
include(FetchContent)
FetchContent_Declare(oly
  GIT_REPOSITORY https://github.com/esliph/oly.git
  GIT_TAG v<version>
  GIT_SHALLOW TRUE
  FIND_PACKAGE_ARGS <version> EXACT CONFIG NAMES Oly)
FetchContent_MakeAvailable(oly)
```

Pass `-DOLY_BUILD_NATIVE_HOST=ON` too: a source build needs it for a desktop game. The variable that names the package is then `oly_DIR`, in lower case, as the name in `FetchContent_Declare`.

## 5. Use your own SDL3 (optional)

The package brings its own SDL3 and stops when the game already has one. To use yours, compile the engine from source with step 4 and `-DOLY_USE_SYSTEM_SDL3=ON` ([An installed SDL3](../reference/cmake.md#an-installed-sdl3)).

## See also

- [CMake](../reference/cmake.md): the functions, the options and the prebuilt engine.
- [The `oly` command](../reference/cli.md): what `oly build` does with the same package.
- [Publishing](../explanation/architecture/publishing.md#the-engine-as-a-package): why there is a package and a source.
