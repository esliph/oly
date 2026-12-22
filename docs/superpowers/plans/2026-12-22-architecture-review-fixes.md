# Architecture Review Fixes Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** The engine's public contracts hold: a parallel callback cannot read what its loop writes, a failed registration is an error in every build, two systems may destroy the same entity, a restored game keeps its contacts, and the API of ordering, sprites and services has no trap.

**Architecture:** Each task is one local fix with its test and its docs. Tasks 1 to 5 change no signature a game calls; Task 6 adds one `Engine` call and a save format version; Tasks 7 to 9 change public API and go in the `0.x` minor.

**Tech Stack:** C++23, doctest, TypeScript (`@oly/core`), Emscripten, Docker toolchain through `./spur`.

**Spec:** none. The source is the architecture review of 2026-12-22; each task states its finding.

## Global Constraints

- Everything runs through `./spur <task>` from the repository root; there is no compiler on the host. `./spur check <module> [suite]` while iterating.
- The machine has 12 cores and 6 GiB of memory. Run one `./spur` build at a time: two builds share the build tree or exhaust the memory.
- Make slow commands finish sooner without skipping any check: split a slow test run into independent parts and run them at the same time in one tool call, once the build is done. A script written to check or measure something finishes in about a minute, unless a reliable answer needs more. Never overload the machine, damage the project or make a result less reliable to save time. Look at anything you did not create before deleting it.
- Commits, comments, docs and assert messages are in English. `OLY_ASSERT` messages include the operation, the `Entity` and the type name where they exist.
- `engine/` never depends on `plugins/`; game names never in `engine/` or `plugins/`.
- Glossary names; no aliases or compatibility `using` with old names.
- Every public API or contract change updates `docs/` and `## Unreleased` of `CHANGELOG.md` in the same commit, following `docs/reference/contributor/docs-style.md`. Files in `docs/superpowers/` are not rewritten, except the requirement `R-CB-4` in Task 2.
- New tests follow `.claude/skills/add-test-case/SKILL.md`.
- Code style is `docs/reference/contributor/code-style.md` (attributes first in a class, braces everywhere, full names); format with `./spur format <files>`.
- Blank lines separate steps, not statements; a multi-line scope (control block or multi-line callback) gets one right before its opening line and right after its closing line, also when the lines above only feed it; two or more declarations in a row, or one read by several statements or not by the next one, end with a blank line, while a single declaration stays glued to a single reader on the next line; `return`, `throw`, `continue` and `break` get one before them unless their scope holds only one or two statements; never after `{` or before `}`; at most one in a row; consecutive guards stay together; no whitespace changes in untouched code.
- Default is no comment. Comment only a reason for a choice, a measurement with date, an external constraint, a workaround with exit condition, or a non-local invariant no assertion can check. Public API: only what the caller would get wrong silently. One or two lines; no narration of the edit; a comment touched by the change remains true.
- Each commit message ends with `Co-Authored-By: Claude Opus 5.6 <noreply@anthropic.com>`. Commit on the current branch; never push.

## Review Focus

- A parallel loop that writes `T` and reads `T` of its own row through a `Lookup` is refused too: the callback already holds the reference. Existing callers must not do it (Task 1).
- A frame call after a failed registration, with asserts off, fails again with the same text and never runs a system (Task 3).
- A save written before Task 6 still loads, and a save with the state of a plugin the build lacks loads and reports it (Task 6).
- A new game still emits `ContactBegan` for colliders that overlap on the first step (Task 6).
- Two TypeScript systems in one phase keep their declaration order when one of them is also ordered by name (Task 7).

---

### Task 1: a parallel callback cannot read what its loop writes

**Finding:** `docs/reference/contract/parallel.md` lets a callback read whatever its system declares. With `Query<Position>` and `Lookup<const Position>` in one system, a block reads a row another block is writing. Nothing checks it, because conflicts are only compared between two systems.

**Files:**
- Modify: `engine/runtime/app/include/oly/app/detail/parallel_scratch.hpp`, `engine/runtime/app/include/oly/app/system_parameters.hpp` (`Query`, `Lookup`, `eachParallelOf`, `SystemParameter<Lookup<T>>`), `engine/runtime/app/include/oly/app/parallel.hpp` if `runBlocks` needs the list
- Modify: `docs/reference/contract/parallel.md`, `docs/how-to/run-systems-in-parallel.md`, `docs/reference/errors.md`, `CHANGELOG.md`
- Test: `engine/runtime/app/tests/contract_death.cpp`, `engine/runtime/app/tests/parallel_query.cpp`

**Interfaces:**
- `detail::ParallelScratch` gains `std::vector<ecs::ComponentId> written`: the components the running parallel loop iterates mutably. Set before the blocks start; read only while `running`.
- `Lookup<T>` keeps its public two-argument constructor and gains an optional third argument, `const detail::ParallelScratch* scratch = nullptr`; `fetch` passes the system's scratch.

**Behaviour:**
- With asserts on, while a parallel loop of the same system runs: `Lookup::get`, `tryGet` and `changed` on a component in `written` stop with a message that names the operation, the entity and the component and says the loop writes it. `Lookup::has` stays allowed.
- The same holds for `each`, `eachBlock`, `single` and `trySingle` of another `Query` of the system that iterates, or filters by `Changed`, a component in `written`.
- With asserts off there is no check and no added work inside a row callback.
- A component the loop only reads stays readable through a `Lookup` from any block. A mutable `Lookup<T>` whose `T` the loop does not iterate mutably keeps working on the block's own entities.
- `written` keeps its capacity between steps: a warm step still allocates nothing (there is a test for warm steps; keep it green).

- [ ] **Step 1:** Write the failing death cases: a `Lookup<const T>::get` of a neighbour, a `Lookup<T>::tryGet`, a `Lookup<const T>::changed`, and a second `Query<const T>::each`, each inside an `eachParallel` that iterates `T` mutably. Write passing cases for the two allowed forms above.
- [ ] **Step 2:** `./spur check app contract_death`: the new death cases fail.
- [ ] **Step 3:** Implement. Read every existing caller of `eachParallel` and `eachBlockParallel` (`git grep`) and check none breaks the rule; if one does, report it with the evidence instead of loosening the assert.
- [ ] **Step 4:** Replace the bullet "It reads what its system declared" with the full rule: it reads what its system declared, except a component its loop writes, which it reads only through the reference or span it receives; to read a neighbour, copy the component into another one or into a resource first. Show that copy in the how-to. Say that a debug build stops and a release build does not check. Add the message to `errors.md`.
- [ ] **Step 5:** `./spur check app`, `./spur check physics2d`, then `./spur tsan-test -R '^app\.parallel'`.
- [ ] **Step 6:** Commit: `fix(app): refuse a parallel callback that reads what its loop writes`.

### Task 2: a repeated `destroy` in one flush is ignored

**Finding:** two systems of a phase, or two rows of one loop, that destroy the same entity stop a debug build with `command after destroy`. The engine's own how-to does it when two bullets hit one enemy. In release the second command is ignored, which is what a game wants.

**Files:**
- Modify: `engine/runtime/ecs/src/command_buffer.cpp` (the `out.destroyed` branch of `coalesce`), the comment about R-CB-4 in `engine/runtime/ecs/include/oly/ecs/command_buffer.hpp` if it stops being true
- Modify: R-CB-4 in `docs/superpowers/specs/2026-10-16-ecs-archetype-spec.md` (the canonical text of the requirement), `docs/reference/contract/changes.md`, `docs/reference/errors.md`, `docs/explanation/architecture/ecs.md`, `CHANGELOG.md`
- Test: `engine/runtime/ecs/tests/command_buffer.cpp`, `engine/runtime/ecs/tests/contract_death.cpp`

**Behaviour:** after a `destroy` of an entity, another `destroy` of the same handle in the same flush has no effect and no assert. An `add` or a `remove` after a `destroy` stays a contract error in a buffer the game owns, and stays ignored in the buffer of the observers. On remove observers run once.

- [ ] **Step 1:** Failing test `"R-CB-4: a repeated destroy is ignored"`: two `destroy` of a live entity, and of an entity spawned in the buffer; the entity is dead, its slot is freed once, an on remove observer ran once, `checkInvariants` passes, and `flushSequential` gives the same `World`. Keep or add death cases for `add` and `remove` after `destroy`. Let the fuzz case generate repeated destroys if it avoids them today.
- [ ] **Step 2:** `./spur check ecs command_buffer`: it stops on the assert.
- [ ] **Step 3:** Implement; update every document listed.
- [ ] **Step 4:** `./spur check ecs`, `./spur check app`.
- [ ] **Step 5:** Commit: `fix(ecs): ignore a repeated destroy in one flush`.

### Task 3: a failed registration is an error in every build

**Finding:** `Engine::closeRegistration` gathers every registration error and gives the text only to `OLY_ASSERT`. With asserts off the game runs with null resource slots, and an event that is not declared makes `EventStaging::push` index out of bounds.

**Files:**
- Modify: `engine/runtime/app/src/engine.cpp`, `engine/runtime/app/include/oly/app/engine.hpp`
- Modify: `docs/reference/contract/loop.md`, `docs/reference/errors.md`, `docs/reference/cpp/engine-and-systems.md`, `docs/reference/c-api.md` (what leaves `olyEngineFrame`), `CHANGELOG.md`
- Test: the suite of `engine/runtime/app/tests/` that covers registration errors, in a form that runs with asserts off

**Behaviour:**
- With asserts on, nothing changes: `OLY_ASSERT` with the same text.
- With asserts off, the first `frame` throws `std::runtime_error` with that text, before any system, hook, rebuild phase or fixed step runs. Every later `frame` throws the same text. `~Engine` stays safe.
- `registrationFailed_` and the "one thread keeps it deterministic" fallback in `runSystems` go away: no system runs after a failed registration.
- The check happens once, at registration: no branch is added to a warm frame beyond what the first-frame test already costs.

- [ ] **Step 1:** Write tests that run only when `OLY_ENABLE_ASSERTS` is 0 (look at how existing suites do it): a missing resource, an undeclared event and an unordered conflict each make the first `frame` throw with the error text, and the second `frame` throw again, with no system run.
- [ ] **Step 2:** Run them on the `release` preset (`PRESET=release ./spur check app <suite>`): they fail.
- [ ] **Step 3:** Implement. Check what a C++ exception does in the web build (`cmake/` flags) and state it in `c-api.md` if it differs from native.
- [ ] **Step 4:** `PRESET=release ./spur check app`, `./spur check app`.
- [ ] **Step 5:** Commit: `fix(app)!: throw on a failed registration when asserts are off`.

### Task 4: the docs draw through a snapshot

**Finding:** the tutorials register a system with a `Query` in `Render`, which the engine refuses on the first frame. `templates/game/native/desktop/main.cpp` already shows the right form: an `Extract` system fills a snapshot and the `Render` system reads it.

**Files:**
- Modify: `docs/tutorials/1-create-the-game.md` to `docs/tutorials/7-test-the-game.md`
- Modify, where a `Render` system takes a World parameter (`Query`, `Lookup`, `Res`, `Commands`, `Events`, `Tasks`, `StateRequest`, `World&`): every page from `git grep -l 'Render{}' docs README.md`, `docs/superpowers/` excluded
- Modify: `docs/how-to/gameplay/pair-two-queries.md` only if its text contradicts Task 2

**Behaviour:** every C++ listing of a render system in the docs is one the engine accepts. The tutorial keeps its teaching path: tutorial 1 introduces the snapshot in the words of the template, and later parts extend it (enemies, pickups, HUD values). The page text around each listing matches the new code. Tutorials teach one path, with no options and no digression.

- [ ] **Step 1:** List every page and system that breaks the rule, in the report.
- [ ] **Step 2:** Fix them.
- [ ] **Step 3:** Prove the series works: in a scratch folder outside the repository tree, or under `build/`, build the tutorial game at the end of part 2 and at the end of part 7 against this checkout (`docs/how-to/build-with-an-engine-checkout.md`; `./spur consumer-package` shows how a task builds a game) and run it headless for at least one frame, or run its part 7 test. Put the commands and the output in the report. Do not commit the game.
- [ ] **Step 4:** `./spur dev python3 -I tools/check_links.py --root .` and `./spur format-check`.
- [ ] **Step 5:** Commit: `docs: draw through a snapshot in the tutorials and how-tos`.

### Task 5: ThreadSanitizer runs on every pull request

**Finding:** `./spur tsan-test` runs in neither `ci.yml` nor `release.yml`, and it is the check that guards "the result never depends on the thread count".

**Files:**
- Modify: `.github/workflows/ci.yml`, `docs/reference/contributor/commands.md` if it lists what CI runs

**Behaviour:** a job `tsan` beside `native`, with the same checkout, permission and `dev` image steps, its own compiler cache key (`ccache-tsan-…`) and `./spur tsan-test`. The comment at the top of `ci.yml` lists it.

- [ ] **Step 1:** Run `./spur tsan-test` here. If a suite fails, stop and report the race with its output: do not suppress it.
- [ ] **Step 2:** Add the job. Check the YAML parses and each step matches the `native` job.
- [ ] **Step 3:** Commit: `ci: run the ThreadSanitizer suites on every pull request`.

### Task 6: a save keeps the contacts of `physics2d`

**Finding:** `Contacts` is a C++ resource, so a save leaves it out. On the first step after a restore every pair that was touching emits `ContactBegan` again, and a pair that separated in between never emits `ContactEnded`. `docs/reference/contract/save-and-restore.md` promises that a restored game continues bit-equal. The pairs cannot be recomputed from the saved poses: detection ran before the response moved the bodies, and later systems may have moved them again. So they are saved.

**Files:**
- Modify: `engine/runtime/app/include/oly/app/engine.hpp`, `engine/runtime/app/include/oly/app/save.hpp`, `engine/runtime/app/include/oly/app/detail/save_format.hpp`, `engine/runtime/app/src/{save,save_reader,restore}.cpp`
- Modify: `plugins/physics2d/native/src/plugin.cpp`, and `contacts.cpp`/`detection.hpp` as needed
- Modify: `docs/reference/contract/save-and-restore.md`, `docs/how-to/save-and-restore.md`, `docs/how-to/write-a-plugin.md`, `docs/reference/cpp/engine-and-systems.md`, `docs/reference/plugins/physics2d.md`, `docs/explanation/save-and-reflection.md`, the save rows of `docs/explanation/architecture/decisions.md`, `docs/reference/glossary.md` if it lists the save terms, `CHANGELOG.md`
- Test: the save suites of `engine/runtime/app/tests/` or `engine/testing/fixture/plugins/saves/`, `engine/runtime/app/tests/contract_death.cpp`, and a new suite in `plugins/physics2d/native/tests/`

**Interfaces:**
- Produces, on `Engine`:

```cpp
// Saves a C++ resource the schema cannot describe, such as a list of variable length. `read` runs before anything is
// written, so its error refuses the save and changes nothing.
template <class T>
void saveResource(std::string_view qualifiedName, void (*write)(const T& resource, std::vector<std::byte>& bytes), std::expected<T, std::string> (*read)(std::span<const std::byte> bytes));
```

- `physics2d` calls it in `install` as `"physics2d::Contacts"`.

**Behaviour:**
- Called before the first `frame`, once per type and once per name, with a name whose stable id no schema type uses (`OLY_ASSERT` naming the operation and the name). The resource must be in the `World` at `save` and at `restore`.
- The save format becomes version 4: one section after the resources, a `u32` count and, per entry, the stable id, the qualified name, a `u32` byte count and the bytes, in registration order. Versions 1 to 3 still load, and leave such a resource as the game inserted it.
- An entry this build does not register is dropped and its name goes to `LoadReport::droppedTypes`. A `read` that fails refuses the save with a text that names the entry and the error, before the first write. A truncated section is refused like the other sections.
- The bytes of `Contacts` do not depend on padding or on the thread count. `read` refuses a size that is not a whole number of pairs and pairs out of order.
- `physics2d` fills `ColliderIndex` in `RebuildDerived`, after the hierarchy is rebuilt, from the poses of the `World`, so a query before the first `Collision` finds the colliders, in a new game and in a restored one. It emits nothing and does not touch `Contacts`. `physics2d.md` says that until the next `Collision` the index of a restored game holds the saved poses, while the one of the game never saved holds the poses before the last contact response.

- [ ] **Step 1:** Failing engine tests: a round trip of a variable-length resource; a version 3 save (reuse how the tests build older versions); an unknown entry in `droppedTypes`; a `read` error that refuses and leaves the `World` untouched; the death cases.
- [ ] **Step 2:** Implement the engine part. `./spur check app`.
- [ ] **Step 3:** Failing `physics2d` tests: save with a resting contact, restore into a fresh `Engine`, run 10 steps beside the game that was never saved, and compare the events of each step and `Contacts::pairs()`; a pair that separates in the first step after the restore emits `ContactEnded`; a pair that began to overlap after the last detection still emits `ContactBegan`; a new game with overlapping colliders emits `ContactBegan` on its first step; a raycast in `Update` of the first step hits.
- [ ] **Step 4:** Implement the plugin part. `./spur check physics2d`.
- [ ] **Step 5:** Documentation. `./spur dev python3 -I tools/check_links.py --root .`
- [ ] **Step 6:** Commit in two: `feat(app): save a C++ resource through its own bytes`, `fix(physics2d): keep the contacts and the collider index across a restore`.

### Task 7: a client orders its systems by name

**Finding:** a script system conflicts with every system of its phase, and the C API orders only by id, which no call returns for a system of a plugin. A web game with `camera2d` cannot draw in `Extract`, and no TypeScript system fits in `RebuildDerived`. C++ orders by name already (`SystemBuilder::before(std::string_view)`).

**Files:**
- Modify: `engine/runtime/capi/include/oly/capi/engine_api.h`, `engine/runtime/capi/src/engine_api.cpp`
- Modify: `engine/environments/web/clients/typescript/core/src/{module,bridge,engine}.ts`, and `api/public-exports.txt` only if an export changes
- Modify: `docs/reference/c-api.md`, `docs/reference/typescript/engine-and-systems.md`, `docs/reference/limits.md`, `docs/reference/plugins/camera2d.md` (the name to order against), `CHANGELOG.md`
- Test: `engine/runtime/capi/tests/engine_api.cpp`, `engine/runtime/capi/tests/contract_death.cpp`, `engine/testing/tests/wasm/`

**Interfaces:**

```c
// `otherSystem` is a name, of a system registered now or later, a plugin's included. `before` is 1 when the system runs before it
// and 0 when it runs after it.
OLY_API void olyEngineOrderSystemByName(OlyEngine* engine, uint32_t systemId, int32_t before, const char* otherSystem);
```

- TypeScript: `before(other: SystemRegistration | string)` and `after(other: SystemRegistration | string)`.

**Behaviour:** the same errors as C++ for a name no system has. An out-of-range `systemId` is an `OLY_ASSERT`. In TypeScript the checks of `before` and `after` that do not depend on the other registration still run for a string, and an empty name throws `ContractError`. `addSystem(Phase.Render, …)` throws `ContractError` and names `Phase.Extract` as the phase to draw in; `whilePaused` drops its branch for `Phase.Render` if nothing can reach it. `Phase.Render` stays in the enum: it numbers a phase of the core.

- [ ] **Step 1:** Failing tests: C (a script system in a phase with a plugin's system, ordered by name, runs; an unknown name fails as in C++), and WASM (a TypeScript system in `Extract`, ordered after a plugin's extraction system by name; two script systems keep their declaration order; `Phase.Render` throws). Use a fixture plugin that already has a system in the phase, or give one to a fixture plugin; `engine/` must not name `camera2d`.
- [ ] **Step 2:** Implement. `./spur check capi`, then `./spur games-test`.
- [ ] **Step 3:** Documentation, with an example of a web game that draws in `Extract` with `camera2d` on, outside `engine/`.
- [ ] **Step 4:** Commit: `feat(capi,ts)!: order a system against another by name`.

### Task 8: a sprite has a depth

**Finding:** sprites of one layer and atlas are drawn in the order of the ECS rows. When an unrelated entity dies, the last row takes its place, and two overlapping sprites can swap. Two atlases in one layer cannot interleave.

**Files:**
- Modify: `plugins/render2d/render2d.oly`, `plugins/render2d/native/src/{draw_list.hpp,extraction.cpp,renderer.cpp}`
- Modify: every aggregate initialisation of `render2d::Sprite` (`git grep 'Sprite{'`), `games/enxame/` included
- Modify: `docs/reference/plugins/render2d.md`, `docs/reference/limits.md` (`render2d` draws the pose of the last step and does not interpolate), `CHANGELOG.md`
- Test: `plugins/render2d/native/tests/sprites.cpp`

**Behaviour:** `Sprite` gains `depth: f32` as its last field. Inside a layer sprites are drawn by ascending `depth`, then atlas, then entity (index, then generation), so the order is a function of the components and never of the rows. Chunks keep their order, with the entity in place of the extraction index as the last key. A `depth` that is NaN must not break the strict weak ordering of the sort. A save without the field loads with depth 0. The page shows top-down sorting (`depth = y`).

- [ ] **Step 1:** Failing tests on the draw order: a lower depth first across two atlases; equal depths ordered by atlas, then entity; the order unchanged after an unrelated entity in the same table is destroyed; a NaN depth.
- [ ] **Step 2:** Implement. Keep the already-sorted shortcut. `PRESET=native-games ./spur check render2d` (check the preset that builds the plugin).
- [ ] **Step 3:** Measure `orderDraws` before and after with 100 000 sprites at depth 0 in one layer and one atlas, and after destroying some rows, and put the numbers and the method in the report. Release build.
- [ ] **Step 4:** Commit: `feat(render2d)!: order the sprites of a layer by depth`.

### Task 9: a `const Service` gives a `const` role

**Finding:** `Service<Role>::implementation` is a public `Role*`, so `Res<const Service<Role>>`, which declares a read, hands out a mutable role. Two systems can change one service side by side with no conflict.

**Files:**
- Modify: `engine/runtime/app/include/oly/app/service.hpp` and every reader of `Service<…>::implementation` (`git grep`); `FrameService` stays as it is, because one thread runs the frame side
- Modify: `docs/reference/cpp/engine-and-systems.md`, `docs/reference/glossary.md`, `CHANGELOG.md`
- Test: `engine/runtime/app/tests/services.cpp`

**Interfaces:**

```cpp
template <class Role>
class Service {
 private:
  Role* implementation_;
  std::string_view provider_;

 public:
  Service(Role& implementation, std::string_view provider) noexcept;
  Role& get() noexcept;
  const Role& get() const noexcept;
  std::string_view provider() const noexcept;
};
```

**Behaviour:** `Res<const Service<Role>>` reaches only the `const` methods of the role. `Res<Service<Role>>` reaches all of them and declares a write, so it conflicts with every other reader.

- [ ] **Step 1:** Failing test: a `static_assert` that `get()` on a `const Service<Greeter>` gives `const Greeter&`, and a registration test where two systems that take `Res<Service<Greeter>>` conflict.
- [ ] **Step 2:** Implement; make the test roles' reading methods `const`. `./spur check app`.
- [ ] **Step 3:** Commit: `fix(app)!: give a const role through a const Service`.
