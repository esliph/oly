# Set up the CI of a game

[Docs](../README.md#how-to-guides)

Run the tests of a game on every push and pull request with GitHub Actions. This page assumes a game made by `oly new`, kept in a GitHub repository.

## 1. Commit the workflow the template wrote

`oly new` writes `.github/workflows/ci.yml`. It runs on `push` and `pull_request`, with one job on `ubuntu-latest` that checks out the repository with `actions/checkout@v4` and runs:

```yaml
- name: Test in Docker, so the runner installs no toolchain
  run: sh ./oly test --docker
```

`sh ./oly` runs the launcher the game committed, so the executable bit does not matter. `--docker` runs the build and the tests in the image of the version `oly.env` pins, so the runner needs no compiler, emsdk or Node.js. Commit the workflow with the rest of the game.

## 2. Check it on your machine

```sh
./oly test --docker
```

This is the command the CI runs. It needs Docker with the compose plugin; `./oly doctor --docker` checks it.

## 3. Keep the CI on the pinned version

The CI tests the version the game pins. To move to another release, run `./oly upgrade <version>` and commit what it changed ([Upgrade the engine](upgrade-the-engine.md)).

## See also

- [The `oly` command](../reference/cli.md): `--docker` and the image it chooses.
- [The game template](../reference/game-template.md): every file `oly new` writes.
- [Publishing](../explanation/architecture/publishing.md): the images of a release.
