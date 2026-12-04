# Build with an engine checkout

[Docs](../README.md#how-to-guides)

Change the engine and a game together, with no release in between. This page assumes a game made by `oly new` and a checkout of the engine repository, for example in the folder next to the game.

## 1. Point `oly` at the checkout

```sh
OLY_ENGINE_DIR=../oly ./oly test
```

This is local mode. A relative path is relative to the folder where you run `oly`. When the path is not a folder, `oly` stops with `OLY_ENGINE_DIR is not a directory: <path>`.

To keep it for the whole terminal session, export it:

```sh
export OLY_ENGINE_DIR=../oly
./oly build
```

`./oly --version` then prints `engine <path> (local)` instead of the pinned version.

## 2. Know what comes from the checkout

In local mode the game tasks, the template, the C++ source, `oly-schema` (built from the checkout) and the npm packages come from the checkout. `oly.env` and `package.json` do not change. The table of each part in a pinned version and in local mode is in [The `oly` command](../reference/cli.md).

- With `--docker`, the image is still the one of the pinned version, with the checkout mounted at `/oly`: a change to an engine Dockerfile reaches a game only with a release.
- Outside a game, `oly new` and `oly doctor` take the version from `project(Oly VERSION ...)` in the checkout's `CMakeLists.txt`. A game created this way holds the checkout's launcher until its next `./oly upgrade`.

## 3. Go back to the pinned version

```sh
unset OLY_ENGINE_DIR
./oly build
```

A web game installs its npm packages again when the mode changes, so the checkout's packages do not stay in `node_modules`.

## See also

- [The `oly` command](../reference/cli.md): local mode and the environment variables.
- [Upgrade the engine](upgrade-the-engine.md): move the game to a release.
- [Commands](../reference/contributor/commands.md): the `./spur` tasks inside the engine repository.
- [Publishing](../explanation/architecture/publishing.md): pinned versions and local mode.
