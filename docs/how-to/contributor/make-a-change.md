# Make a change to the engine

[Docs](../../README.md#how-to-guides)

Take a change from the request to a merged pull request. This page assumes the images are built ([Set up the toolchain](set-up-the-toolchain.md)) and that you read [CONTRIBUTING](../../../CONTRIBUTING.md), which holds the rules: what is welcome, the branches, the commits.

```mermaid
flowchart TD
  request["Direct request"] --> demand["Demand"]
  issue["GitHub issue"] --> demand
  roadmap["Roadmap phase"] --> demand
  demand -->|large| design["Design"]
  design -->|design approved| plan["Plan"]
  plan -->|plan approved| implement["Implement, one task at a time"]
  demand -->|small| implement
  implement --> verify["Verify"]
  verify -->|a check fails| implement
  verify --> review["Review"]
  review -->|a finding to fix| implement
  review --> pullRequest["Pull request to develop"]
```

## 1. Choose the path

| The change | Path |
|---|---|
| a small bug fix, a test, a benchmark or documentation | go to [step 3](#3-implement-one-task-at-a-time) |
| a fix that is not small | open an issue with the reproduction, then go to step 3 |
| a performance change | open an issue with the measurement that motivates it, then go to step 2 |
| a new feature, a new plugin or a change to a public API | open an issue, wait until it is accepted, then go to step 2 |

## 2. Design and plan

1. Agree on the design before you write code: the problem, the options, the choice and its cost. Check it against the [decisions](../../explanation/architecture/decisions.md), the [limits](../../reference/limits.md) and the requirements in [`docs/superpowers/specs/`](../../superpowers/README.md).
2. Split the approved design into tasks. Each task ends with passing tests and a commit.

The maintainers record the design in `docs/superpowers/specs/` and the plan in `docs/superpowers/plans/`. In an outside contribution, the issue holds both.

## 3. Implement, one task at a time

Repeat these steps for each task. A small change is one task.

1. Write the test and see it fail. [`add-test-case`](../../../.claude/skills/add-test-case/SKILL.md) says where a suite, a case or a contract violation goes and how to register it.
2. Write the code that makes it pass, with the [code style](../../reference/contributor/code-style.md) and the names of the [glossary](../../reference/glossary.md).
3. Run `./spur check <module>` for each module you changed. Fix the code until it passes.
4. If the change touches `table`, `archetype`, `query*`, `command_buffer` or `world`, keep `checkInvariants` covering it.
5. If the change is on a hot path, [run the benchmarks](run-benchmarks.md) before and after it.
6. If the change touches the public API, update the pages and the changelog entry that [Docs style](../../reference/contributor/docs-style.md#what-to-update) lists.
7. Commit.

## 4. Verify

Run these two checks once, when every task is done:

```sh
./spur format-check
./spur native-games-test
```

`native-games` is the `debug-asan` build with the native host and the test games, so it holds every test of `./spur test`. Do not run both.

Run another check only when the change touches its area:

| The change touches | Also run |
|---|---|
| threads, atomics, a parallel query, the job pool, the asset loader | `./spur tsan-test -R '^<module>\.'` |
| code that depends on asserts being on or off | `PRESET=release ./spur check <module>` |
| the native host, or code that depends on the operating system | `PRESET=windows ./spur check <module>` |
| the web host, the C API, the TypeScript code, `oly-schema` | `./spur games-test` |
| `tools/release/`, the install rules in `cmake/`, a third-party dependency, the first public headers of a plugin | `./spur engine-package-test linux-x64` |
| `cmake/`, `tools/oly/`, `templates/` | `./spur subproject-test` and `./spur consumer-test` |

CI covers the rest. Each pull request, and each push to `develop`, runs the tests under ASan, under ThreadSanitizer, in the `release` preset and in WASM, side by side. A push to `develop` also runs the Windows tests and the engine packages. So a failure in an area you did not expect shows after the push: look at the result of CI, and fix a red job before the next change.

Only the release workflow runs `native-games-test`, `subproject-test` and the consumer tests, so CI does not show a failure of these three.

## 5. Review and open the pull request

1. Read your own diff against the steps above. Fix what you find, then verify again.
2. Open the pull request against `develop` and fill in the template.
3. Answer the review in new commits, and verify again after each fix.

A merged change reaches games in the next release ([Cut a release](cut-a-release.md)).

## With Claude Code

Claude Code is optional. These skills and agents help in each step:

| Step | Skill or agent |
|---|---|
| Design and plan | `/superpowers:brainstorming`, `/engineering:architectural-decisions`, `/superpowers:writing-plans` |
| Implement | `/superpowers:test-driven-development`, `/add-test-case`, `/add-plugin` for a new engine plugin, `/engineering:code-style`, `/superpowers:systematic-debugging` when a test fails |
| Measure | `/bench-compare <prefix>`, which only you can start |
| Document | `/documentation:diataxis`, `/kanon:kanon` for a decision or a glossary term |
| Verify | `/superpowers:verification-before-completion` |
| Review | the `spec-conformance-reviewer` and `perf-reviewer` agents for the ECS files of step 3, `/superpowers:requesting-code-review` for any change |

`.claude/` holds `add-test-case`, `add-plugin`, `bench-compare` and the two agents. `.claude/settings.json` turns on the `engineering`, `documentation` and `kanon` plugins. The `superpowers` plugin is not part of the repository: install it yourself to use its skills.

## See also

- [CONTRIBUTING](../../../CONTRIBUTING.md): the rules a pull request is held to.
- [Oly architecture](../../explanation/architecture/README.md): the parts of the engine and their boundaries.
- [Repository map](../../reference/contributor/repository.md): where each part lives.
