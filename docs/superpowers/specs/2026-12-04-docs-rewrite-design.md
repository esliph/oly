# Oly — documentation rewrite by Diátaxis — design

Date: 2026-12-04. Written on `feature/engine-AAA` at `5256a66`.
Input: the current `docs/` (organized by `2026-11-18-docs-reorganization-design.md`), `docs/reference/contributor/docs-style.md`, and the code at that commit.

Marking: **[user decision]** was decided in the conversation; **[author decision]** was my choice during the design, which the user may review; the rest is a direct consequence of the two.

## 1. Intent

The user asked to redo the public documentation following Diátaxis, and chose a **rewrite from scratch** over a revision of the current pages **[user decision]**.

The current tree already has the four Diátaxis folders, but it drifts from the framework in ways that a revision would only patch:

- **Explanation works as a course.** The 13 pages of `explanation/concepts/` form a chain with previous and next links, their index column is "What it teaches", and the `### Reading paths` of `docs/README.md` pair each concept page with its API page as a study path. Learning by doing is the job of tutorials, and there are only two, both ending at a square that moves.
- **Explanation holds reference and how-to.** Concept pages carry rule lists (`queries.md`, "Rules while iterating") and usage tables (`engine-and-systems.md`, "Phases | Use it for"). In the index, explanation rows answer "How do I …?".
- **One how-to holds 26 tasks.** `how-to/gameplay-recipes.md` is 964 lines; its TypeScript mirror is 724.
- **The code moved after the reorganization.** Phases 2 and 3 added save and restore, the inspector, declared access and parallel jobs; the plugins `physics2d` and `camera2d` have no reference page. The amount of drift is unknown until each fact is checked.

The rewrite re-derives every fact from the code, gives each page one type, and replaces the study path through explanation with a tutorial series.

## 2. Goals, non-goals, anti-goals

**Goals**

- Every page under `docs/` (outside `docs/superpowers/`) is one Diátaxis type, and its type decides its form (§5).
- A newcomer learns by doing in a **tutorial series of 5 to 7 parts, in C++ on the desktop, that builds one small, complete game**, plus **one short tutorial that takes the same game to the web** **[user decision]**. Each part ends with the game running.
- Every name of the public surface (the table in `docs-style.md`, "Public surface", plus the plugins in `plugins/`) has a reference entry copied from the code.
- Each fact has one home; every other mention is a link.
- Every tutorial part and every how-to command is run once, at the end of the rewrite (§6).
- `README.md` and `CONTRIBUTING.md` are rewritten to the same rules.

**Non-goals**

- Code changes. A name found public but undocumented goes to the exclusion table of `docs-style.md` or to the reference; moving it to `detail/` is a code decision outside this project.
- Rewriting `docs/superpowers/` specs and plans. Only `docs/superpowers/README.md` changes, for its links.
- A CI check for the tutorial code. The user chose a single verification at the end over compiling the tutorials in CI **[user decision]** (§4).
- A documentation site or generator.
- `CHANGELOG.md` entries: a change to `docs/` adds none (`docs-style.md`, "The changelog"). Its links are updated (§5.10).

**Anti-goals** (failure even if every page exists)

- An explanation page with steps, or a chain of explanation pages read in order.
- A tutorial that explains, offers options or shows alternatives; the why is a link.
- A reference sentence that justifies, compares or tells the origin of a decision ("…, as the engine's own build does"). It states the behaviour and the limit.
- A fact copied into two pages, including a list that a canonical source already holds (the ECS spec's `R-*`/`I-*`, `toolchain.env`, `public-exports.txt`): the page links to it.
- A signature, message or command written from memory instead of copied from the code.
- A name from `games/enxame/` or another real game.
- A TypeScript study path parallel to the C++ one.

## 3. Constraints

- English, glossary names, no aliases ([Glossary](../../reference/glossary.md)); a new term enters the glossary first.
- The toolchain runs only in Docker through `./spur` from Git Bash; there is no C++ compiler on the host. Containers are capped at 4 CPUs (local override).
- Game-agnostic: examples are inline, with generic names (`Player`, `Enemy`, `<game>`). The tutorial game is invented for the docs (§5.3).
- `cpp` code blocks follow [Code style](../../reference/contributor/code-style.md): full names, braces on every `if`/`for`, blank lines between ideas, comments only for the why.
- The README's template blocks carry `<!-- template: <path> -->` and are checked by `oly.lint.readme_example`; the rewritten README keeps the markers and passes the test.
- Paths that files outside `docs/` name (§5.10) are either kept or updated in the same change. `CLAUDE.md` includes `@docs/reference/contributor/code-style.md` by path, and `tools/run_ladder.sh` writes to `docs/reference/benchmarks/wasm/runs/`: both paths are kept.
- The link checker passes: `./spur dev python3 -I tools/check_links.py --root .`.

## 4. Approaches

Two choices shaped the design.

**Revise or rewrite.** A revision keeps the tree and fixes the drifts of §1 page by page: cheaper, but it keeps the course shape of `explanation/concepts/` and the reading paths, and checks only the pages it touches. A rewrite redraws the tree around a tutorial series and checks every fact. The user chose the rewrite **[user decision]**.

**How the tutorial code stays correct.** Today nothing checks the tutorial blocks (`docs-style.md`, "What to update").

| Approach | What it does | Trade-off |
|---|---|---|
| A. Every part in CI | The game files of each part live in the repository; a test builds each part and a lint checks that every block is an excerpt of those files | A change of API that breaks a tutorial breaks the build; costs CMake targets, a lint, CI time and one copy of the files per part |
| B. Verify once at the end | Each part is built once in a disposable game at the end of the rewrite; nothing stays in the repository | Cheapest now; drifts again silently after the next change of API |
| C. Final game in CI | Only the final game is a test game in CI and passes the lint; intermediate parts are checked once | Catches most API breaks with half the infrastructure; an intermediate block can drift unseen |

The user chose **B** **[user decision]**. The consequence is written into the new `docs-style.md` (§5.9): a change to the template or to an API the tutorials use rebuilds the affected parts by hand, as the two tutorials require today.

## 5. Design

### 5.1 Audience and language

- The first audience is a **game developer**; the second is a **contributor** to the engine. Contributor pages stay in `contributor/` subfolders and in `explanation/architecture/`.
- **C++ on the desktop is the language of the docs** **[author decision]**, because `native` is the first-class environment and `web` may lag one phase behind (`CLAUDE.md`). Tutorials, explanation and how-to show C++ first.
- **TypeScript keeps a complete reference** (`@oly/core`, `@oly/web-host`), because `web` stays supported, but has no study path of its own. Its learning content is the web tutorial (§5.3) and the how-to pages that exist only in the browser (§5.5).

### 5.2 The tree

```
docs/
  README.md                  the index: four sections, then "Working on the engine" and "Conventions"
  tutorials/
    README.md                the series: what you build, the parts, in order
    1-<part>.md … N-<part>.md   the C++ desktop series, N between 5 and 7
    web.md                   the same game in the browser
  how-to/                    one task per page
    gameplay/                one gameplay task per page (the recipes, split)
    web/                     tasks that exist only in the browser
    contributor/
  reference/
    contract/                the behaviour a game relies on, language-neutral (§5.6)
    cpp/                     the C++ API by theme
    typescript/              the TypeScript API by theme, the mirror of cpp/
    plugins/                 one page per plugin in plugins/
    contributor/             commands, code style, docs style, repository map, boundary rules
    benchmarks/              results and data files (paths kept)
    cli.md  cmake.md  c-api.md  native-host.md  game-template.md  errors.md  glossary.md  limits.md
  explanation/
    <topic>.md               one discussion per topic, for the game developer (§5.4)
    architecture/            how the engine is built, for the contributor
  superpowers/               unchanged, except its README's links
```

- Tutorial parts are **numbered in their file names** (`1-create-the-game.md`), an exception to "pages are not numbered": the order of a series is part of its content **[author decision]**. Every other file name stays unnumbered lowercase `kebab-case`.
- `explanation/concepts/` disappears: its topics move to `explanation/<topic>.md` with no previous and next links **[author decision]**.
- The index has no `### Reading paths`: the series is the path.

### 5.3 The tutorial series

The game is a small top-down arena, invented for the docs **[author decision]**: the player moves, enemies appear on a timer and chase the player, touching an enemy costs health, pickups give points, and the game runs through menu, playing and game over. The folder name is `<game>`, as in the current tutorials; the code uses generic names (`Player`, `Enemy`, `Health`, `Pickup`, `Score`).

The parts, each building on the previous one and ending with the game running **[author decision]** (the builder may merge or split parts within 5 to 7):

| Part | What we build | What it introduces |
|---|---|---|
| 1 | Create the game and run it: the square that moves | `oly doctor`, `oly new`, `oly run`, the schema, a system, the shell |
| 2 | Enemies in the arena | schema components, `spawn`, a second system, drawing several kinds |
| 3 | Enemies that chase the player | queries with filters, reading another entity, `single` |
| 4 | A spawner that ramps up | `schedule().every`, `after`, a resource |
| 5 | Damage, health and death | events, handlers, deferred `destroy` |
| 6 | Menu, playing and game over | states, hooks, `scopeTo`, restarting |
| 7 | Test the game | a headless test that steps the game and checks the world |
| web | The same game in the browser | the web template, C++ systems in WASM, drawing in TypeScript |

Each page follows the tutorial form: "What we will build", "Before you start" (part 1 only lists the tools; the others name the previous part), numbered steps that each end with what the reader sees, and "Next". It uses "we", shows no options, and links to explanation for the why. Every code block is the complete file or a marked excerpt of the game at that part.

The engine does not draw (`reference/limits.md`): the desktop parts draw with SDL in the shell, as the template's `desktop/main.cpp` does today.

### 5.4 Explanation

One page per topic, titled by the topic, discussing why the engine works the way it does and how the pieces relate. No step lists, no API tables, no rule lists that a reader looks up: those go to `reference/contract/` and the page links to them. Excerpts of C++ appear only where the reasoning needs to be seen.

Topics for the game developer **[author decision]**, the builder may merge or split: environments and hosts; the ECS model (archetypes, why a query is cheap); the loop (fixed step, phases, deferred changes); events (batches and rounds); input as actions; states and scope; the game clock and schedule; plugins and transforms; the web boundary; the cost model of a game; declared access and parallel systems; save, restore and reflection.

`explanation/architecture/` keeps its role for the contributor, rewritten against the code as it is today.

### 5.5 How-to guides

- One task per page, titled by the goal as a verb phrase, opening with the goal and what the page assumes, then the steps, then "See also".
- `gameplay-recipes.md` and its TypeScript mirror split into `how-to/gameplay/<task>.md`, one page per recipe. A page shows C++; where the TypeScript form differs, it ends with a "In TypeScript" section. A task that exists only in the browser (HUD, high score in the browser, debug overlay) is a page in `how-to/web/` **[author decision]**.
- `fix-common-problems.md` stays a how-to of symptom → check; the messages stay in `reference/errors.md`.

### 5.6 Reference

- `reference/contract/<theme>.md` holds, once and language-neutral, the behaviour a game relies on: the order of a frame, what is deferred and when it applies, event rounds, scope, validity of references and views, what a contract error is **[author decision]**. Today this lives in `explanation/concepts/` as rules; moving it to reference makes it a fact to look up, and lets explanation discuss the why. The language pages link to it and do not repeat it.
- `reference/cpp/` and `reference/typescript/` keep the mirror: same file names, same `##` titles; a section with no form in one language is left out. Each entry is `### \`name\``, the signature, one paragraph (what it does, preconditions, error and message), and an example only when correct use is not obvious.
- `reference/plugins/<plugin>.md`, one per directory of `plugins/`: what turning it on adds (components, phases, resources, systems) and its CMake name.
- The other pages (`cli`, `cmake`, `c-api`, `native-host`, `game-template`, `errors`, `glossary`, `limits`, `benchmarks/`, `contributor/`) keep their roles, rewritten against the code.
- A reference sentence states the behaviour and the limit, with no justification or comparison.

### 5.7 The index

`docs/README.md` keeps the anchors `#tutorials`, `#how-to-guides`, `#reference`, `#explanation`, `#working-on-the-engine` and `#conventions`, because pages outside `docs/` link to them. Each section is a table `| Page | What it answers |`, with every page in a row. An explanation row answers "Why …?" or "How does … work?", never "How do I …?".

### 5.8 `README.md` and `CONTRIBUTING.md`

The README answers, in order: what Oly is, what it does, how to install, how to create a game, what the code looks like (template blocks with their markers), where to go next (the series first). `CONTRIBUTING.md` points to the contributor pages and does not copy them.

### 5.9 `docs-style.md`

It is rewritten first, and it states the rules of §5 as the page contracts the rest of the rewrite follows: the tree, the form of each type, the series exception to numbering, `reference/contract/`, the plugin pages, the how-to split, the "In TypeScript" section, the ban on justification in reference, and the verification of the tutorials by hand (§4). Its "What to update" table and "Public surface" table are updated to the new paths; the public surface gains the plugins.

### 5.10 Links from outside `docs/`

These files name paths in `docs/` and are updated in the same change to the new paths; a path that no longer exists is replaced, not left broken:

- `CLAUDE.md`, `README.md`, `CONTRIBUTING.md`, `CHANGELOG.md` (including released sections: a link is not an entry);
- `.claude/agents/perf-reviewer.md`, `.claude/agents/spec-conformance-reviewer.md`, `.claude/skills/add-test-case/SKILL.md`, `.claude/skills/bench-compare/SKILL.md`;
- `.github/ISSUE_TEMPLATE/feature_request.yml`, `.github/pull_request_template.md`;
- `docs/superpowers/README.md`.

`docs/superpowers/specs/` and `plans/` are not edited; their links to old paths stay as history.

## 6. Verification

One run at the end of the rewrite, announced with its expected duration before it starts **[user decision]** for the single run; grouping all probes into it is **[author decision]**.

- **Tutorials**: each part is built and run headless (`--frames`) in a disposable game created from the current template against the engine checkout (local mode, as `games/enxame/`), outside the repository's tracked files. The web part is built and its test run with `oly test`.
- **How-to commands and code**: every command that does not publish, deploy or need a credential is run; every C++ block of `how-to/gameplay/` is compiled in the same disposable game.
- **Reference**: each signature is checked against its header, `public-exports.txt`, `c_api.h`/`engine_api.h`, the `.cmake` files or the `Spurfile`; each message against the code that prints it.
- **README**: `oly.lint.readme_example` passes.
- **Links**: the link checker passes; a search of `docs/` for every removed path and name finds nothing outside `docs/superpowers/specs/` and `plans/`.
- **Diff**: the whole diff of `docs/` is read before each commit, not only the changed lines.

Each finding of the run is fixed in the page, or, when the code is wrong, reported to the user and left out of this project.

**Outcome (2026-12-04):** the link checker ran and passes outside `docs/superpowers/plans/`. The rest of this run was stopped by the user before the first tutorial part finished building **[user decision]**: no tutorial part, how-to block or command was compiled or run.

## 7. Order of the work

1. `docs-style.md` (§5.9).
2. Reference, starting with `reference/contract/`, then `cpp/`, `typescript/`, `plugins/`, and the other pages.
3. Explanation, then `explanation/architecture/`.
4. How-to.
5. Tutorials.
6. The index, `README.md`, `CONTRIBUTING.md`, and the links of §5.10.
7. The verification run (§6) and its fixes.

Old pages are deleted as their replacements land; there are no redirect pages.

## 8. Left to the builder

- The exact list and names of explanation topics, how-to pages and contract themes, within §5.
- The number of tutorial parts (5 to 7) and their file names.
- Whether a theme of `reference/contract/` is one page or a section of a shared page, as long as each fact has one home.
- The commit boundaries within the order of §7.
