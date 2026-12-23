# Set up the toolchain

[Docs](../../README.md#how-to-guides)

Build the engine and run its tests on a Windows machine. This page assumes a checkout of the engine repository. The host has no C++ toolchain: every build runs in a container, driven by `./spur <task>` from Git Bash at the repository root.

## 1. Install Git Bash and Docker

The host needs only these two.

## 2. Build the images

```sh
./spur images
```

It builds the images with the versions of `toolchain.env`; `./spur images dev` builds one. Run it once, and again after `toolchain.env` changes.

- A variable of `toolchain.env` exported in the shell (`GCC_VERSION`, `CMAKE_VERSION`) builds a different image: unset it first.
- After `toolchain.env` or the `wasm` image changes, delete `build/schema-tool`: its CMake cache keeps the compiler of the old image.
- `./spur images` is the only way to build the images: `docker compose build` has no `toolchain.env` and stops naming the missing variable.
- After a pull that adds Ninja and lld to the `dev` image, run `./spur images dev` once.
- `native-games` now builds with Ninja, and CMake refuses a tree of another generator: delete `build/native-games` once.
- The `dev` and `debug-asan` trees moved to Docker volumes. An old `build/debug-asan` on the Windows folder is no longer used and can go.

## 3. Build and run the tests

```sh
./spur test
```

It configures, builds and runs ctest in the `debug-asan` preset (ASan, UBSan, asserts on). The arguments go to ctest:

```sh
./spur test -R '^ecs\.'
```

While you edit, test only the module you touched:

```sh
./spur check ecs            # the tests of one module, without the slow ones
./spur check ecs queries    # one suite
```

It uses the `dev` preset (no sanitizer), so it is faster than `./spur test`; before a push, run the checks of [Verify](make-a-change.md#4-verify). After you edit `CMakePresets.json`, run `PRESET=dev ./spur configure`.

The `dev` and `debug-asan` trees live in Docker volumes named after the checkout. Run `./spur clean` before you delete a worktree, and after a compiler change; the next build starts from scratch.

## 4. Run the other test sets

```sh
./spur games-test          # the ECS in WASM, the C API and the TypeScript tests
./spur native-games-test   # the native host and the desktop games
./spur windows-test        # the MinGW build, under Wine
./spur tsan-test           # the core, ecs, app and assets suites under ThreadSanitizer
./spur oly-tools-test      # the game tasks of tools/oly
```

## 5. Add a test

Use the `add-test-case` skill ([`.claude/skills/add-test-case/SKILL.md`](../../../.claude/skills/add-test-case/SKILL.md)): where a doctest suite, a `TEST_CASE` or a `contract_death` case goes, and how to prove it runs.

## 6. Check the format

```sh
./spur format-check
```

It fails when a tracked `.cpp` or `.hpp` is not formatted. `./spur format <files>` formats them.

## See also

- [Commands](../../reference/contributor/commands.md): every task, service and preset.
- [Build, tests and tools](../../explanation/architecture/build-and-tests.md): how the build and the tests are organized.
- [Code style](../../reference/contributor/code-style.md).
- [Run the benchmarks](run-benchmarks.md).
