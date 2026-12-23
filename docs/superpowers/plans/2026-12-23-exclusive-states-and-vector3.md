# Exclusive states and `Vector3`: Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: superpowers:subagent-driven-development or superpowers:executing-plans, task by task. Load `code-style` and `add-test-case` before the first line of code.

**Goal:** two systems whose states never coincide need no order, and `math` has a `Vector3`.

**Architecture:** the pure pass `buildSchedule` receives the state masks, lets a disjoint pair through and returns it in `SchedulePlan::exemptPairs`. The `Engine` keeps those pairs, and `frame` checks them again only after a restriction changed. `Vector3` is inline functions next to those of `Vector2`.

**Tech Stack:** C++23, CMake, doctest, `./spur` (Docker).

**Spec:** `docs/superpowers/specs/2026-12-23-exclusive-states-and-vector3-design.md`

## Global constraints

- Branch `feat/exclusive-states`, from `develop`. No push. Code, commits and docs in English.
- `whilePaused` and states of two machines never exempt a pair, even when one machine is bound under the other.
- The signatures of `setSystemStates`, `setSystemStateMask` and `olyEngineSetSystemStates` do not change, nor does the text of today's conflict error.
- `engine/` never names metamorphosis. Nothing goes under `### Breaking` in `CHANGELOG.md`.
- Each task updates its own docs and `## Unreleased` in the same commit. **"Check docs"** is `./spur dev python3 -I tools/check_links.py --root .` and `./spur format-check`.
- Presets have separate build trees, so the runs of one step may go at the same time, two at once.

## Review focus

1. Removing a restriction (`{}` or mask 0) after the first frame: the pair fails, as an overlap does (Task 2).
2. An overlap while the `Engine` is hidden: that `frame` fails too (Task 2).
3. An overlap set while pipelined steps run: the next `frame` fails, launches no step, and goes on once corrected (Task 2).
4. Several pairs overlap at once: the text has one line per conflict, not only the first (Task 2).
5. A third system with no restriction beside two exempt ones: it still conflicts with both (Task 1).

## Task 1: the exemption

**Files**
- Create `engine/runtime/app/include/oly/app/detail/state_condition.hpp`, `engine/runtime/app/tests/exclusive_states.cpp`
- Modify `detail/schedule_graph.hpp`, `src/schedule_graph.cpp`, `engine.hpp`, `src/engine.cpp`, `src/engine_states.cpp`
- Test `tests/system_order.cpp`, `tests/parallel_schedule.cpp`, `tests/contract_death.cpp`, `tests/CMakeLists.txt`

**Produces**, in `oly::app::detail`:

```cpp
// state_condition.hpp. StateCondition moves here from the private part of Engine, with its comment.
struct StateCondition { MachineId machine; StateMask mask; };
bool neverCoincide(const std::vector<StateCondition>& first, const std::vector<StateCondition>& second) noexcept;

// schedule_graph.hpp
std::vector<StateCondition> states;                   // new last field of GraphSystem
std::vector<std::pair<SystemId, SystemId>> exemptPairs; // new field of SchedulePlan, each pair in dispatch order
std::vector<std::string> conflictMessages(const std::string& phase, const GraphSystem& first, const GraphSystem& second);

// Engine, private
detail::GraphSystem graphSystemOf(const SystemEntry& entry) const;
```

- [ ] Create the branch.
- [ ] Write the failing tests in `system_order`. Replace "a system restricted to a state still conflicts", which states the old rule. Both systems write `Position` in `Update` unless said:
  - `{game: 0b001}` and `{game: 0b010}`: no error, and `exemptPairs == {{0, 1}}`
  - the same for a resource write, and for an `exclusive()` system
  - `{game: 0b011}` and `{game: 0b010}`: today's text, no exempt pair
  - `{game: 0b001}` and `{waves: 0b10}`: error; `{game: 0b001}` and no restriction: error
  - `{game: 0b001, waves: 0b01}` and `{game: 0b001, waves: 0b10}`: no error
  - two disjoint systems and a third with no restriction: exactly two errors, both naming the third
  - disjoint and ordered by `before`: `exemptPairs` empty, and the predecessor slot is still there
  - disjoint with no access in common: `exemptPairs` empty
- [ ] Write the failing suite `exclusive_states` (register it with `SUPPORT engine/runtime/ecs/tests/support`):
  - disjoint pairs with no order pass the first `frame` in every schedule: `Query<Health>` in `Update` and `RebuildDerived`, `ecs::World&` in `Extract`, `FrameRes<Tally>` in `Render`
  - `menu` adds 1 and `playing` adds 100 to one `Health`: 2 steps, `requestState(playing)`, 2 steps give the exact sum, counting that the change applies at the end of the step
  - the same registration through `setSystemStateMask` passes
- [ ] Write the TSan test in `parallel_schedule`: with `threads(8)`, two exempt systems write one component on 4 096 entities, beside two systems that only read another component. Request the other state every 5 steps for 60 steps. The world hash equals the one of `threads(1)`.
- [ ] Write the death case `while_paused_conflict`, two writers of `Health`, one with `whilePaused()`: {"frame: systems", "have no order", "component"}. It passes from the start and pins the non-goal.
- [ ] Run `./spur check app system_order` and `./spur check app exclusive_states`: the first fails to compile.
- [ ] Implement:
  - `neverCoincide` is true when one machine is in both lists and the two masks share no bit
  - `reportConflicts` computes the messages first; a pair with messages that never coincides goes to `exemptPairs`, any other pair to the errors
  - `closeRegistration` builds its input with `graphSystemOf`
- [ ] Run `./spur check app`, `PRESET=wasm-debug ./spur check app exclusive_states` and `./spur tsan-test -R '^app\.(parallel_schedule|exclusive_states)'`: all pass, no TSan report.
- [ ] Docs:
  - `contract/parallel.md`: line 30 keeps filters and `whilePaused`; a new bullet gives the state rule, and says a declared order still holds
  - `contract/states.md`, under "Systems and handlers restricted to states": link to that rule
  - `errors.md`: both conflict rows gain "or restrict both to states of one machine that do not overlap"
  - `how-to/run-systems-in-parallel.md`, step 3: the same way out, with two `.inStates` and no `.after`
  - Not in spec §6, but they state the old rule: `explanation/parallel-systems.md` ("Conflicts are refused"), `explanation/architecture/app.md` (`buildSchedule`) and `reference/typescript/engine-and-systems.md` line 59
  - `CHANGELOG.md`, `### Added`
- [ ] Check docs. Commit: `feat(app): let systems of disjoint states share a phase with no order`

## Task 2: a restriction that changes later

**Files:** modify `engine.hpp`, `src/engine.cpp`, `src/engine_states.cpp`; test `exclusive_states.cpp`, `contract_death.cpp`, `tests/CMakeLists.txt`

**Consumes:** `SchedulePlan::exemptPairs`, `neverCoincide`, `conflictMessages`, `graphSystemOf`.

**Produces**, private in `Engine`:

```cpp
std::vector<std::pair<SystemId, SystemId>> exemptPairs_; // the pairs only their states keep apart, set when registration closes
bool restrictionsChanged_ = false;
void checkExemptPairs();
[[noreturn]] static void failFrame(const std::string& error); // replaces failRegistration
```

Error text, one line per conflict: `frame: <today's conflict text>; a state restriction changed, so both may run in one state`

- [ ] Write the failing tests in `exclusive_states`. In every build:
  - exchanging the states of two systems between two frames passes, and each follows its new state; on `native`, also with `pipelined = true`
- [ ] With asserts off and not on `web` (the guard of `registration_failure.cpp`):
  - `healB` moves to the state of `healA`: two frames in a row throw the exact text, no system runs and `time()` stays
  - then `healB` goes back: the next `frame` passes, both the state and `time()` continue
  - the same failure from `setSystemStates(healB, {})` and from `setSystemStateMask(healB, game, 0)`
  - the same failure after `setHidden(true)`
  - the same failure and recovery with `pipelined = true` and steps running when the call is made
  - three systems moved to one state: three lines
- [ ] Write the death case `restriction_change_conflict`: {"frame: systems", "healA", "healB", "have no order", "a state restriction changed"}.
- [ ] Run `PRESET=release ./spur check app exclusive_states` and `./spur check app contract_death`: the new cases fail.
- [ ] Implement:
  - both setters set the flag; a `closeRegistration` that succeeds stores the pairs and clears it
  - `frame` tests the flag after the `if (!registrationClosed_)` block and before `hostInput_.applyTo`: after the join of the steps, before the `hidden_` return, and after the hooks of `startRootMachines`
  - `checkExemptPairs` clears the flag only when no pair overlaps, so the check repeats. It does not write `registrationError_`, which would make the failure permanent
  - the kept pair is two ids; the access is declared again only to write the error
- [ ] Run `./spur check app`, `PRESET=release ./spur check app`, `PRESET=wasm-debug ./spur check app exclusive_states`, `./spur check capi` and `./spur tsan-test -R '^app\.'`: all pass.
- [ ] Docs:
  - comments of `frame` and of both setters in `engine.hpp`: this failure is not permanent
  - `contract/states.md` (last bullet of the restrictions), `cpp/engine-and-systems.md` (both calls), `c-api.md` (`olyEngineSetSystemStates`), and a new row in `errors.md`
  - `explanation/architecture/app.md`: a warm frame now tests one flag
  - `CHANGELOG.md`: extend the entry of Task 1
- [ ] Check docs. Commit: `feat(app): refuse a restriction change that makes two systems conflict`

## Task 3: `Vector3`

**Files:** modify `plugins/math/math.oly`, `vector.hpp`, `curves.hpp`; test `vector.cpp`, `curves.cpp`, `restore.cpp`, `contract_death.cpp`, `tests/CMakeLists.txt`

**Produces**, in `oly::math`, with `struct Vector3 { x: f32, y: f32, z: f32 }`:

```cpp
// vector.hpp
Vector3 operator+(const Vector3& left, const Vector3& right);
Vector3 operator-(const Vector3& left, const Vector3& right);
Vector3 operator*(const Vector3& vector, float factor);
float dot(const Vector3& left, const Vector3& right);
Vector3 cross(const Vector3& left, const Vector3& right);
float length(const Vector3& vector);
Vector3 normalize(const Vector3& vector);
// curves.hpp
Vector3 mix(const Vector3& from, const Vector3& to, float amount);
```

- [ ] Write the failing tests, with `a = {0.3f, -0.7f, 1.9f}` and `b = {1.1f, 0.9f, -0.4f}`, comparing bits:
  - `a + b` = `{0x3fb33334, 0x3e4ccccc, 0x3fc00000}`; `a - b` = `{0xbf4ccccd, 0xbfcccccc, 0x40133333}`; `a * 1.7f` = `{0x3f028f5d, 0xbf9851ec, 0x404eb852}`
  - `dot(a, b)` = `0xbf87ae14`; `cross(a, b)` = `{0xbfb70a3d, 0x400d70a4, 0x3f851eb8}`; `cross({1,0,0}, {0,1,0})` = `{0, 0, 1}`
  - `length(a)` = `0x40030136`; `normalize(a)` = `{0x3e1613b8, 0xbeaf1701, 0x3f6d9f38}`; `mix(a, b, 0.3f)` = `{0x3f0a3d71, 0xbe6147ae, 0x3f9ae148}`
  - `normalize({1e-22f, 0, 0})` = `{1, 0, 0}`; `length({2e30f, 3e30f, 6e30f})` is about 7e30
  - `static_assert(!IsAccepted<oly::math::Vector3>)` for `vectorOf`
  - in `restore`: a component `Flight { math::Vector3 velocity }` with value `a` comes back with the same bits; the table gains `math::Vector3` and `math_restore::Flight`
  - death case `normalize_vector3_zero`: {"normalize:", "math::Vector3 has length 0"}
- [ ] Run `./spur check math`: fails to compile.
- [ ] Implement. `length` and `normalize` use a `preciseLength(const Vector3&)` that adds the squares in `double`, x, y, then z; `dot` adds in the same order.
- [ ] Run `./spur check math`, `PRESET=release ./spur check math` and `PRESET=wasm-debug ./spur check math`: the same bits in the three.
- [ ] Docs: `plugins/math.md` (intro, types, the `mix` row, a `## Vector3` section), `plugins/README.md`, `errors.md`, `glossary.md`, `explanation/architecture/plugins.md`, `CHANGELOG.md`.
- [ ] Check docs. Commit: `feat(math): add Vector3`

## Task 4: the whole branch

- [ ] Run `./spur test`, `PRESET=release ./spur test`, `./spur tsan-test` and `./spur games-test`: all pass.
- [ ] Run the `concurrency-reviewer` agent on the branch, since the scheduler now lets two writers into one segment. Fix what it confirms.

## Task 5: port metamorphosis, which closes the stage

**Files**, in `/var/www/personal/experiments/metamorphosis`: `metamorphosis.oly`, `native/space.hpp`, `desktop/main.cpp`, `CMakeLists.txt`. This folder has no git, so nothing there can be undone without a copy.

- [ ] Copy the game, without `metamorfose.mp4`, to `before/` in the session scratchpad.
- [ ] Build `before/` against this branch in the `dev` image, with the repository mounted and `-DFETCHCONTENT_SOURCE_DIR_OLY=<repository>`. The old game on the new engine is the baseline, so only the port can change the picture.
- [ ] Port:
  - `metamorphosis.oly`: delete `struct Vector3`; its fields become `math::Vector3`
  - `space.hpp`: delete the three `Vector3` operators, `dot` and the `Vector3` `mix`; add `using oly::math::Vector3;` and the include of `oly/math/curves.hpp`. The `Light` functions, `Turning`, `aroundX/Y/Z` and `onSphere` stay
  - `main.cpp`: delete the eight `.after` of `addActs` and the comment that explains them. The `.after<&draw>()` of `record` stays
- [ ] Build the port the same way: it compiles, and `grep -c '\.after' desktop/main.cpp` gives 1.
- [ ] Record both at the same time with `SDL_VIDEO_DRIVER=dummy` and `--record`, with a stub `ffmpeg` first in `PATH` that writes the `sha256sum` of its input to a file, since the image has no `ffmpeg`. Expected: equal hashes over the nine acts. If they differ, record `before/` twice before blaming the port.
- [ ] After you merge and push `develop`: change `GIT_TAG 09719c3` to the pushed commit and build once without the override. Until then the game on disk needs the override to build.

## Decisions to review

- A hidden `Engine` also fails on an overlap, as it does for a registration problem.
- `Vector3` goes in `vector.hpp` and `curves.hpp`, with no new header.
- The docs change four pages beyond spec §6 for the exemption, plus `c-api.md`, because they state the old rule or describe the call.
