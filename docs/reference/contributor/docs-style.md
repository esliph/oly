# Docs style

[Reference](../../README.md#reference) · Related: [Code style](code-style.md)

The rules for every page in `docs/`, `README.md` and `CONTRIBUTING.md`. Read it before you add, move or change a page.

## The four types

Every page has one type. The type is the folder, and it decides what the page holds.

| Type | Folder | The reader is | The page holds | The page does not hold |
|---|---|---|---|---|
| Tutorial | `tutorials/` | learning, by doing | one path, in numbered steps, from nothing to a running result | choices, options, the why |
| How-to | `how-to/` | working on a task they already understand | the goal, what it assumes, the steps | teaching, every option, the why |
| Reference | `reference/` | working, looking up a fact | signatures, arguments, behaviour, messages, tables; each fact once | steps, opinions, justification |
| Explanation | `explanation/` | studying, away from the code | why the engine works this way, how the parts relate, what it costs | steps, API listings, rule lists to look up |

When a page wants to hold two types, split it and link the parts.

`docs/superpowers/` is the record of how the engine was designed and built. It is outside the four types, and its specs and plans are not rewritten.

## Audience and language

- The first reader is a **game developer**. The second is a **contributor** to the engine, who reads the `contributor/` folders and `explanation/architecture/`.
- **C++ on the desktop is the language of the docs.** Tutorials, explanation and how-to show C++ first.
- **TypeScript has a complete reference** in `reference/typescript/`, and no study path of its own. A how-to shows TypeScript in a closing `## In TypeScript` section when its form differs; a task that exists only in the browser has a page in `how-to/web/`.

## The tree

```
docs/
  README.md                  the index
  tutorials/
    README.md                the series: what you build and the parts, in order
    1-<part>.md … 7-<part>.md   the C++ desktop series, one game
    web.md                   the same game in the browser
  how-to/                    one task per page
    gameplay/                one gameplay task per page
    web/                     tasks that exist only in the browser
    contributor/             tasks of someone who works on the engine
  reference/
    contract/                the behaviour a game relies on, language-neutral
    cpp/                     the C++ API by theme
    typescript/              the TypeScript API by theme, the mirror of cpp/
    plugins/                 one page per plugin in plugins/
    contributor/             commands, code style, docs style, repository map, boundary rules
    benchmarks/              results and targets, with the data files
    cli.md  cmake.md  c-api.md  native-host.md  game-template.md  errors.md  glossary.md  limits.md
  explanation/
    <topic>.md               one discussion per topic, for the game developer
    architecture/            how the engine is built, for the contributor
  superpowers/               specs and plans
```

- File names are lowercase `kebab-case`. Only the tutorial series is numbered (`1-create-the-game.md`): its order is part of its content.
- **A fact has one home.** Every other page links to it and does not copy it. The behaviour a game relies on (the order of a frame, deferred or direct changes, event rounds, scope, validity) lives only in `reference/contract/`.
- **A list that a canonical source already holds is linked, not copied**: the ECS requirements and invariants (`docs/superpowers/specs/2026-10-16-ecs-archetype-spec.md`), the versions in `toolchain.env`, the exports in `public-exports.txt`.
- A rule appears in a language page only when it exists only in that language (TypeScript: `raw()` arrays, views invalidated by memory growth, `ContractError`).
- Links are relative. Anchors follow GitHub's rule: lowercase, punctuation removed, spaces become `-` (`## Systems in C++` is `#systems-in-c`).
- The link checker (`tools/check_links.py`) is neither a test nor a CI step: run it by hand with `./spur dev python3 -I tools/check_links.py --root .`. It reports a broken file, a broken anchor and a link whose case differs from the file. It resolves links against the files git tracks, so a new page shows as missing until it is added: `git add -N <file>` is enough. Its own test is `./spur dev python3 -I tools/test_check_links.py`.

## Page contracts

### `docs/README.md`

The index has these sections, in this order. Pages outside `docs/` link to them by anchor, so a heading does not change.

| Section | Anchor |
|---|---|
| `## Tutorials` | `#tutorials` |
| `## How-to guides` | `#how-to-guides` |
| `## Reference` | `#reference` |
| `## Explanation` | `#explanation` |
| `## Working on the engine` | `#working-on-the-engine` |
| `## Conventions` | `#conventions` |

- Each section is a table `| Page | What it answers |` (`| Page | What you build |` for the tutorials), split into `###` groups where it is long, and every page of the docs has a row. A change that creates, moves or deletes a page updates its row.
- The question of a row matches the type: a tutorial row says what you build, a how-to row "How do I …?", a reference row "Which …?" or "What does … mean?", an explanation row "Why …?" or "How does … work?".
- The convention bullets (the language of each code block, the commands, the contract error) go in `## Conventions`, after its table.

### Tutorial

The series builds one small game, a top-down arena, in C++ on the desktop. `tutorials/README.md` says what you build and lists the parts in order. Each part:

- `# <N>. <what we build>`, then the line `[Tutorial](README.md) · Previous: [...](...) · Next: [...](...)`; part 1 has no previous link, and the last desktop part links to `web.md` as next.
- `## What we will build`, then `## Before you start` (part 1 lists the tools; the other parts start from the game as the previous part left it), then numbered `## N. <step>` sections. Each step ends with what the reader sees.
- `## What we built`: one short paragraph, then the links to the explanation of what the part used.
- Uses "we". Shows no options and no alternatives. A why is one clause and a link to explanation.
- Every code block is a complete file of the game at that part, or an excerpt of one marked by the file name in the sentence before it.
- A step may end with `./oly build` and "the build finishes" when there is nothing new to see yet. Changes that leave the game unable to build until another file changes go in one step.

`web.md` follows the same form and starts from the game at the end of the desktop series.

### How-to

`# <task, as a verb phrase>`, then the line `[Docs](<relative>/README.md#how-to-guides)`. The first paragraph says the goal and what the page assumes. The steps follow. The page ends with `## See also`: links to the explanation and the reference. A page with a TypeScript form that differs ends with `## In TypeScript`, before `## See also`.

A gameplay page (`how-to/gameplay/`) shows the schema entries it needs, then the code, then at most two lines on when to choose another tool.

### Reference: contract

`reference/contract/<theme>.md` states the behaviour a game relies on, once, for every language: what happens, in which order, and when. `# <Theme>`, then the line `[Reference](../../README.md#reference) · Why: [...](../../explanation/<topic>.md)`. Tables and short statements; no justification, no steps. The language pages link here and do not repeat it.

### Reference per language

`reference/cpp/<theme>.md` and `reference/typescript/<theme>.md` have the same file names and the same `##` section titles. A section with no form in one language is left out, not stubbed.

~~~markdown
# World and entities in C++

[Reference](../../README.md#reference) · Contract: [Changes and validity](../contract/changes.md) · TypeScript: [World and entities in TypeScript](../typescript/world-and-entities.md)
~~~

The line of a TypeScript page is `[TypeScript client](README.md) · Contract: [...](../contract/<theme>.md) · C++: [... in C++](../cpp/<theme>.md)`. The title is `# <Theme> in C++` or `# <Theme> in TypeScript`.

Each entry is `### \`name\``, then the signature in a code block, then one paragraph: what it does, the preconditions, the error and its message. An example follows only when correct use is not obvious. A contract rule is not repeated: one line links to its section in `reference/contract/`.

### Reference: plugin

`reference/plugins/<plugin>.md`, one per directory of `plugins/`. `# <plugin>`, then the line `[Reference](../../README.md#reference) · [Plugins](README.md)`. It says how a game turns it on (`PLUGINS` or `DIMENSION`), then what it adds: components and their fields, resources, phases, systems, and its calls. `reference/plugins/README.md` lists every plugin in one table.

### Other reference pages

A page that is not per language (`cli.md`, `cmake.md`, `c-api.md`, `native-host.md`, `game-template.md`, `errors.md`, `glossary.md`, `limits.md`, `benchmarks/`, `contributor/`) starts with `[Reference](<relative>/README.md#reference)` and, when it has one, the link to its explanation page. `reference/typescript/web-host.md` uses the TypeScript line.

### Writing reference

- A sentence states the behaviour and its limit. It does not justify, compare with another component or tell the origin of a decision: "runs at most 6 compile jobs at a time", not "…, as the engine's own build does". The why, when it matters, is in explanation.
- Copy every signature, message and command from the code. Open the header, `.ts`, `.h`, `.cmake`, `Spurfile` or template file before you write one.

### Explanation

`explanation/<topic>.md`: `# <Topic>`, then the line `[Docs](../README.md#explanation)`. Prose that discusses why the engine works the way it does, what it costs and how the topic relates to the others. It links to the contract and the API instead of listing them. A short C++ excerpt appears only where the reasoning has to be seen. There are no previous and next links: an explanation page is read on its own.

### Explanation: architecture

`explanation/architecture/<topic>.md` describes the engine as it is today, not its history. The overview, `README.md`, links every page of the folder. A page has no previous and next links.

## The `cpp` and `ts` mirror

- `reference/cpp/` and `reference/typescript/` mirror each other: same file names, same section titles.
- Each language page links to its contract page and to its other language.
- `cpp` blocks use the `oly::ecs`, `oly::app`, `oly::input` and `oly::assets` namespaces. `ts` blocks appear only in TypeScript pages, in `## In TypeScript` sections, in `how-to/web/` and in `tutorials/web.md`.

## What to update

A change to the public surface updates the docs in the same change (same commit or same pull request). A change without its docs is incomplete.

| The change | Update |
|---|---|
| a new function, method, option or macro | the signature in `reference/cpp/<theme>.md` and `reference/typescript/<theme>.md`; a gameplay how-to if it enables a new pattern |
| a renamed name or a changed signature | every example that uses it: search the whole `docs/`, the tutorials included |
| a removed name | every mention; replace the examples that depended on it |
| a changed behaviour (order, timing, scope) | its page in `reference/contract/`, the explanation that discusses it, and the how-to and tutorial pages that rely on it |
| a new or changed error | the table in [Errors](../errors.md) |
| a C API change | [C API](../c-api.md) and, for the design, [The C API](../../explanation/architecture/capi.md) |
| a plugin added or changed | its page in `reference/plugins/` and the table of `reference/plugins/README.md` |
| a change to the `oly` commands | [The `oly` command](../cli.md) and the messages in [Errors](../errors.md) |
| a change to the template or `toolchain.env` | [The game template](../game-template.md), [The `oly` command](../cli.md), the messages in [Errors](../errors.md), every tutorial part and the [README](../../../README.md) |
| a change to `oly_add_game` or `oly_add_plugin` | [CMake](../cmake.md) |
| a change to the native host | [Native host](../native-host.md) |
| a change to the web host | [The web host in TypeScript](../typescript/web-host.md) |
| a change to how a part of the engine works | its page in `explanation/architecture/` |
| a change to a `./spur` task, a preset or an engine option | [Commands](commands.md) |
| a new page | its row in [docs/README.md](../../README.md) and the links of the pages around it |
| any change to the public surface | [`CHANGELOG.md`](../../../CHANGELOG.md), `## Unreleased`: see [The changelog](#the-changelog) |

### The tutorials are checked by hand

Nothing builds the tutorial code automatically. A change to the template or to an API a tutorial uses rebuilds every affected part by hand: create a game from the template against the engine checkout ([Build with an engine checkout](../../how-to/build-with-an-engine-checkout.md)), apply the parts in order, and run each with `./oly run --frames 60` and the last one with `./oly test`.

The `oly.lint.readme_example` test checks the template blocks of the README, the ones marked `<!-- template: <path> -->`.

Before you finish, search `docs/` for the old name and run the link checker.

### The changelog

[`CHANGELOG.md`](../../../CHANGELOG.md) tells a game developer what to do before moving to another release ([Upgrade the engine](../../how-to/upgrade-the-engine.md)). It changes in the same change as the public surface, never at release time alone.

- Every change to the [public surface](#public-surface) adds its entry to `## Unreleased`. A change that a game cannot see (a test, a benchmark, an internal refactor, a page of `docs/`) adds nothing.
- `### Breaking` lists what stops a game from compiling or changes what it does: a removed or renamed name, a changed signature, a changed behaviour, a new error. One line per change, with the old and the new name.
- `### Migration` lists what the game developer does, in steps. A change that removes nothing and that a game may adopt (a new call) goes here too, with a line that says the game keeps working without it.
- A section with no entry holds the word `None.`. The first entry replaces it.
- An entry uses the glossary names and links to the page that documents the change.
- [Cut a release](../../how-to/contributor/cut-a-release.md) moves `## Unreleased` under the version heading. It does not write the entries: they already exist.

## Public surface

The public surface is what a game uses. The names that `reference/` documents are the public surface. A name that a game does not use, and that no reference page documents, is excluded.

| Surface | Defined in | Documented in |
|---|---|---|
| `@oly/core` exports | `engine/environments/web/clients/typescript/core/api/public-exports.txt` | `reference/typescript/` |
| `@oly/web-host` exports | `engine/environments/web/host/js/src/index.ts` | `reference/typescript/web-host.md` |
| C++ public headers | `engine/runtime/<module>/include/oly/<module>/*.hpp`, except `detail/` | `reference/cpp/` |
| plugins | `plugins/<plugin>/`, its public headers and its `.oly` | `reference/plugins/` |
| the native host | `engine/environments/native/host/include/oly/native_host/*.hpp`, except `detail/` | `reference/native-host.md` |
| registration macros | `OLY_SYSTEM`, `OLY_HANDLER`, `OLY_STATE_HOOK` | `reference/cpp/engine-and-systems.md`, `events.md` and `states.md` |
| the C API | `engine/runtime/capi/include/oly/capi/c_api.h` and `engine_api.h` | `reference/c-api.md` |
| the schema language and the generated code | `engine/schema/format/`, `engine/schema/codegen/`, `engine/environments/web/clients/typescript/codegen/`, `@oly/core/generated` | `engine/schema/format/README.md` (the language), `reference/cpp/schema.md`, `reference/typescript/schema.md` |
| the `oly` commands | `tools/oly/`, `templates/game/`, `toolchain.env` | `reference/cli.md`, `reference/game-template.md` |
| the build of a game | `cmake/OlyGame.cmake`, `cmake/OlyPlugin.cmake` | `reference/cmake.md` |
| behaviour a game relies on: loop order, deferred or direct changes, event rounds, scope rules, validity of views, error messages | the code | `reference/contract/`, `reference/errors.md` |

The core module (`oly/core/`) has no reference page. [Oly architecture](../../explanation/architecture/README.md) names it in one line.

### Excluded: internal, pending a code decision

These groups are in a public header or export, outside `detail/`, and no reference page documents them. They are internal, pending a code decision: move them to `detail/` or document them. A reviewer who meets one of these names without a reference entry has found an exclusion, not an omission.

A name of a group that a reference page already documents is documented, not excluded. Examples are `TaskPayload`, `TaskFunction`, `SystemFunction`, `StateHookFunction`, `EventTypeId`, `ArchetypeStats`, `ReadField`, `WriteField`, `FrameTarget`, `BrowserLoop`, `InputTarget`, `InputCanvas` and `BrowserInput`.

| Surface | Group and names |
|---|---|
| C++ | The `core` module: `alignUp`, `alignedAllocate`, `alignedFree`, `AssertHandler`, `setAssertHandler`, `SmallMap`, `typeName<T>`, `JobPool`, `Job`, `parallelFor`, `IdRegistry`, `UnresolvedId` |
| C++ | Named registrations: `NamedHandler`, `findNamedHandler`, `NamedHandlerRegistration`, `NamedSystemRegistration`, `findNamedSystem`, `NamedStateHookRegistration`, `findNamedStateHook` |
| C++ | Event identifiers: `EventKey`, `InvalidEventType`, `eventKey<T>`, `Engine::eventTypeOf`, `eventTypeCount`, `onById`, `emitById`, `context.emitById` |
| C++ | Plugin, phase and schedule internals: `PluginKey`, `pluginKey<P>`, `scheduleKey<T>`, `SystemFunctionKey`, `systemFunctionKey<F>`, `detail::buildSchedule` |
| C++ | Task internals: `PayloadKey`, `payloadKey<P>`, `NoPayloadKey`, `InvalidTaskSlot`, `TaskHandle.slot` and `.generation` |
| C++ | The query `ById` variants: `queryById`; `QueryByIdSpec`, `BlockById`, `QueryIteration`, `QueryById` |
| C++ | Query and type diagnostics: `Query::matchedCount`, `Query::writes`; `TypeInfo`, `typeInfo()`, `registeredTypeCount`; `signatureLookupCount`, `archetypeCount()` |
| C++ | Action map internals: `ActionState`, `ActionPressed`, `ActionHeld`, `ActionReleased`, `ActionValid`, `ActionMap::declare*`, `capture`, `snapshot`, `setDeclarationsLocked`, `PhysicalButton(uint32_t)`, `.usage` |
| C++ | Schema registry: `capi::SchemaEvent`, `SchemaAction`, `schemaComponentIds`, `schemaEvents`, `schemaActions`, `schemaMachines` |
| C++ | Plugin classes and checks: `essentials2d::Plugin`, `essentials3d::Plugin`, `checkHierarchy` |
| TypeScript | Layout and view types: `ComponentLayout`, `FieldLayout`, `ScalarType`, `RawField`, `ReadView`, `WriteView`, `Fields` |
| TypeScript | `@oly/web-host` test hooks: `BrowserEnvironment`, `InputEnvironment`, `GameEnvironment` and the injection parameters (`runGame(…, environment)`, `runInBrowser(…, environment)`, `attachBrowserInput(…, environment)`, `moduleFactoryFromUrl(…, importModule)`) |
| `oly` | `oly version-at-least`, `OLY_TOOLS_DIR`, `OLY_GAME_DIR`, `OLY_IN_DOCKER`, `OLY_ENGINE_SOURCE_DIR` |
| CMake | Engine-level: `oly_typescript_schemas`, `oly_add_engine_test_game`, `OLY_WERROR`, `OLY_SANITIZE`, `OLY_BUILD_BENCH`, `OLY_VEC_REPORT`, `OLY_BUILD_GAMES`. [Commands](commands.md) documents the options; [CMake](../cmake.md) keeps only what a game sets |
| `toolchain.env` | `GCC_VERSION`, `CMAKE_VERSION`, `CMAKE_MINIMUM`, `NINJA_MINIMUM`, `MINGW_GCC_MINIMUM` |

## Writing

- English, like the rest of the repository.
- Simple words, active voice, one idea per sentence, short paragraphs.
- Start each page and each section with what the reader can do, then how.
- Use the glossary names ([Glossary](../glossary.md)). Never an alias or an old name. A new term enters the glossary first.
- Prefer a table to a paragraph when you compare two or more options.
- No filler: no "simply", "just", "easily", no restating the heading.

## Game-agnostic

The docs do not reference any real game. Games live in their own repositories, outside the engine, and `games/enxame/` is never named.

- Write examples inline. Do not link to a game's file for code the reader needs.
- Use generic names: `Player`, `Enemy`, `Health`, `Position`, `<game>`. The tutorial's arena is invented for the docs and uses the same generic names.

## Examples

- **C++ first**, the client's language in a client page.
- **The main example of a system, handler or hook is the function written against its parameters or its context**, followed by `OLY_SYSTEM(name);`, `OLY_HANDLER` or `OLY_STATE_HOOK`: it is valid in every environment. Under it, the registration is short and labelled:

  ````markdown
  **Where you own the `Engine`** (native):

  ```cpp
  engine.addSystem<&integrate>(oly::app::Update{}, "integrate");
  ```

  **On the web**, the client registers it by name: [TypeScript](../../reference/typescript/engine-and-systems.md#anchor).
  ````

  Setup-only operations (declaring, binding, pause from outside a system) are shown on `Engine` with the same "Where you own the `Engine`" label. Names are the generated ones: `oly::essentials2d::Position`, `game::move`, `game::playing`, in a file that includes `"schema.generated.hpp"`.
- **Real signatures only.** Check each C++ call against the headers and each TypeScript call against `@oly/core` or `@oly/web-host` before you write it. An example that does not exist in the API is worse than none.
- **Complete enough to copy**: includes and imports when they are not obvious, the schema entries an example needs, no `...` inside the logic that matters.
- **Follow the [code style](code-style.md)** and the code of the game template: full names, braces on every `if`/`for`, blank lines between steps.
- **Comments only for the why**, the same rule as in the code. A comment does not narrate the example: that goes in the prose before the block.
- **Commands** are `oly` commands (`oly new`, `oly test`, `oly run`), run from Git Bash on Windows, as in [The `oly` command](../cli.md). Inside the engine repository they are `./spur` tasks, as in [Commands](commands.md).
- Show the wrong way only when the mistake is common, and always next to the right way.
