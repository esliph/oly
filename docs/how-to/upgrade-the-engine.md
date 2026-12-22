# Upgrade the engine

[Docs](../README.md#how-to-guides)

Move a game to another engine release. This page assumes a game made by `oly new`, with its `oly.env` and, for a web game, its `package.json`.

## 1. Check the version the game pins

```sh
./oly --version
```

Inside a game, the second line is `engine <version> (oly.env)`: the release the game pins.

## 2. Read what changed

In [`CHANGELOG.md`](../../CHANGELOG.md), read `### Breaking` and `### Migration` of every version after the one the game pins, up to the one you move to. While the engine is `0.x`, a minor version can break a game.

## 3. Upgrade

```sh
./oly upgrade
```

This moves the game to the latest release. To move to another one, name it:

```sh
./oly upgrade <version>
```

A game that pins a version newer than the latest release moves only with `<version>`.

`oly upgrade` downloads the tools of `<version>` before it changes anything, so a version that does not exist leaves the game as it was. Then it replaces `./oly` with the launcher of `<version>`, rewrites `OLY_VERSION` in `oly.env` and, for a web game, the `@oly/core` and `@oly/web-host` URLs in `package.json`, and installs the npm packages again. A desktop game has no `package.json`: `oly` prints `oly.env now pins <version>` and stops there.

When the game is already on `<version>`, `oly` prints `already on <version>` and changes nothing.

Do not edit the version by hand: a web game names it in `oly.env` and in the tarball URLs of `package.json`, and `oly build` stops when the two differ. When they differ, or `./oly` was lost or edited, run `./oly upgrade <the version of oly.env>` to bring them back.

## 4. Apply the migration and test

Make the changes `### Migration` lists, then:

```sh
./oly test
```

Commit `./oly`, `oly.env` and, for a web game, `package.json` and `package-lock.json` together.

## Use the prebuilt engine

A desktop game made before the prebuilt engine compiles the engine from source, and `oly build` prints `this game builds the engine from source`. To use the prebuilt one, add the last line below to `FetchContent_Declare` in the game's `CMakeLists.txt`:

```cmake
FetchContent_Declare(oly
  GIT_REPOSITORY https://github.com/esliph/oly.git
  GIT_TAG v${OLY_VERSION}
  GIT_SHALLOW TRUE
  FIND_PACKAGE_ARGS ${OLY_VERSION} EXACT CONFIG NAMES Oly)
```

The next `./oly build` downloads the engine package of the pinned version. It works in the same build folder. When the package does not fit the compiler, the configure says why and compiles the engine from source ([The reasons](../reference/cmake.md#the-prebuilt-engine)).

## See also

- [The `oly` command](../reference/cli.md): every command and option.
- [The game template](../reference/game-template.md): the keys of `oly.env`.
- [Errors](../reference/errors.md): the messages of `oly upgrade` and `oly build`.
- [Publishing](../explanation/architecture/publishing.md): how a release reaches a game.
