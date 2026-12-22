# Cut a release

[Docs](../../README.md#how-to-guides)

Publish a version of the engine: the tag, the release assets and the images. This page assumes the images are built ([Set up the toolchain](set-up-the-toolchain.md)), a working tree with no changes and the right to run workflows on the repository. Nothing is published before step 4: the `release` workflow publishes only after every check passed on Linux and on Windows.

## 1. Write the version into the tree

On a branch, on the host:

```sh
./spur release <version>
```

It writes `<version>` into `project(Oly VERSION)` of `CMakeLists.txt`, the root `package.json`, `@oly/core`, `@oly/web-host` and `package-lock.json`, and commits. It creates no tag. It refuses a working tree with changes, and a version that is not `MAJOR.MINOR.PATCH` exits with 64. When npm or the check fails after the files were rewritten, `git checkout .` drops the changes.

## 2. Move the changelog entries

In [`CHANGELOG.md`](../../../CHANGELOG.md), on the same branch:

1. Rename `## Unreleased` to `## <version>`. The entries already exist: each change wrote its own ([Docs style](../../reference/contributor/docs-style.md)).
2. Check that each entry is still true.
3. Add a new `## Unreleased` above it, with `None.` under `### Breaking` and under `### Migration`.

Merge the branch into `master`: releases are cut from `master`.

## 3. Check on your machine (optional)

```sh
./spur stage <version>
./spur staged-test <version>
```

`stage` builds the release assets into `build/release/<version>`, laid out as GitHub serves them. They include the engine packages of `linux-x64` and `windows-x64-msvcrt`; `windows-x64-ucrt` needs a Windows host, so only the workflow builds it. `staged-test` creates, builds and tests a web game, a native game and both with `--docker`, from those assets.

## 4. Run the release workflow

1. In GitHub: Actions, `release`, `Run workflow` on `master`, with the `version` input. `dry_run` starts true: the jobs `check`, `build`, `engine`, `staged-linux` and `windows` run and `publish` is skipped. A dry run may also start from another branch, to try a change to the workflow.
2. Run it again with `dry_run` false. `publish` adds the `windows-x64-ucrt` engine package that the job `windows` built and tested, pushes the images `ghcr.io/esliph/oly-dev`, `oly-wasm` and `oly-windows` with the tag `<version>`, tags `v<version>` on the tested commit and creates the release with its assets.

## 5. Make the images public

The first publish of each image creates a GHCR package that stays private until its visibility is set to public in the package settings on GitHub. Do it once per image, or games cannot pull the image without a token.

## If a step fails

| Failure | Check |
|---|---|
| `check` fails | the version of the tree differs from the input; without `dry_run`, the dispatch is not on `master` or the tag `v<version>` exists (with `dry_run`, an existing tag is a warning) |
| `publish` fails before any push | an image ID after loading differs from the one `staged-linux` tested |
| `publish` fails after pushing the images | use "Re-run failed jobs": the tag and the release are created only when missing, and an existing release gets its assets replaced |

One release runs at a time. A patch of an older line is not made the latest release, so `latest/download` keeps serving the newest version.

## See also

- [Publishing](../../explanation/architecture/publishing.md): why the tag comes last and what each job proves.
- [Commands](../../reference/contributor/commands.md): the release tasks.
