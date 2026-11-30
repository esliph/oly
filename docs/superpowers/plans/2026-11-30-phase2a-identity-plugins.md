# Phase 2a — identity and plugins Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Every `.oly` declaration has a qualified name `<namespace>::<Name>` and a 64-bit stable id; plugins declare
actions and state machines whose handles resolve at run time; a game declares its own plugins, with or without an
`install`; the Enxame proves it with `camera2d`, `waves` and the mod `railgun` (rows 5 and 6).

**Architecture:** `core` gains the stable id (64-bit FNV-1a of the qualified name), the `Identity<T>` trait the
generated code specializes and an id registry that maps a stable id to a dense per-process id. `oly-schema` gives every
file a namespace (the plugin's name, or `game`), validates names per namespace, emits each namespace's C++ in its own
C++ namespace and one TS module per namespace, and declares `machine`s instead of flat `state`s. `ecs` records each
component's stable id; `input` indexes actions by a per-process id; `app` replaces the flat state list with machines
(sub-machines, cascade, a request per machine, explicit scope). The C API and TS identify everything by stable id at
the boundary. CMake splits plugins into engine plugins (`oly::<p>`) and public ones (`<p>`).

**Tech Stack:** C++20, CMake ≥ 3.25, doctest, TypeScript (ES2022), POSIX sh, Docker through `./spur`.

**Spec:** `docs/superpowers/specs/2026-11-27-phase2-reflection-plugins-design.md` (called *the spec*), phase 2 of
`docs/superpowers/specs/2026-11-24-aaa-roadmap-design.md` (called *the roadmap*). Read both before any task. This plan
is plan 2a of the spec's table in §1; plans 2b and 2c are written after this one lands, against the code it leaves.

## Decisions this plan adds to the spec

The spec leaves these to the builder (§8) or does not cover them. Each is fixed here so that every task uses the same
names.

- **Stable id.** `oly::core::StableId` is `uint64_t`; `oly::core::stableIdOf(std::string_view)` is the 64-bit FNV-1a
  (offset basis `0xcbf29ce484222325`, prime `0x100000001b3`), `constexpr`, in `oly/core/stable_id.hpp`. Both the
  runtime and `oly-schema` call it (`schema` gains `DEPENDS core`). `NoStableId` is `0`; `oly-schema` refuses a
  qualified name that hashes to `0` as it refuses a collision.
- **Identity of a C++ type.** `oly::core::Identity<T>` is a class template with no definition; the generated code
  specializes it with `static constexpr std::string_view qualifiedName`. `oly::core::HasIdentity<T>` is the concept.
  `ecs` reads it when a type registers: `TypeInfo::name` becomes the qualified name and `TypeInfo::stableId` its id
  (`NoStableId` for a type outside the schema).
- **Dense ids from 1.** `oly::core::IdRegistry` assigns `1, 2, 3...`; `0` is `UnresolvedId`. Actions and machines use
  it. A generated handle is an `inline const` variable initialized at run time (the handle *resolves on first use* of
  the program, §5.2); a handle read before its dynamic initialization (from another file's static initializer) holds
  `0`, which no `Engine` declares, so the "not declared" assert catches it instead of using another action.
- **Generated C++ order.** A header emits, in this order: a namespace block with the structs and tags; a
  `namespace oly::core` block with the `Identity` specializations and a `namespace oly::app` block with the
  `MachineDefinition` specializations; a second namespace block with the action, machine and state handles. A handle's
  initializer instantiates templates that read the specializations, so they must be declared first.
- **A machine's type.** `machine waves { intermission, assault }` also declares the C++ type `Waves` (its name with the
  first letter upper-cased): an empty struct that is the machine's scope tag and the type that names the machine in
  `StateRequest<waves::Waves>`. `oly-schema` refuses a declared name equal to it in the same namespace. The scope tag's
  qualified name is `<namespace>::<machine>#scope` (`#` is outside the identifier grammar).
- **A machine named after its namespace** (`waves::waves`) hides the namespace inside it: code inside
  `namespace waves` writes `assault`, not `waves::assault`, because `waves` there names the machine. Generated code
  never qualifies inside its own namespace, and its specializations name types with a leading `::`.
- **`Plugin` is reserved in every namespace**: a plugin's namespace holds its `Plugin` class.
- **Plugin names**: `[a-z][a-z0-9_]*`, not `game`, `app` or `oly`, checked by CMake and by `oly-schema`.
- **Events** keep `EventTypeId` per `Engine` in declaration order (the dispatch order). The C API resolves an event's
  stable id to its index in the schema registry, which equals its `EventTypeId` in an `Engine` that `olyEngineCreate`
  made.
- **Actions** are indexed by their per-process `ActionId` in every `ActionMap`; an `Engine` that does not declare an
  action has an empty slot for it. The snapshot spans every slot up to the highest declared id.
- **`StateRequest<M>` is a parameter kind of its own**, not `Res<StateRequest<M>>`: `Res<T>` holds a `T*`, and the
  `Engine` cannot own an object of every `StateRequest<M>` type. It declares a write of
  `ecs::resourceId<StateRequest<M>>()`, one id per machine. `EngineControls` loses `StateRequest`.
- **Reading a state declares nothing**: states change only in stage 5. `StepInfo::state` becomes
  `StepInfo::state(Machine) const`.
- **Conditions**: `inStates({...})` is an OR among the states of one machine and an AND across machines.
- **Start**: each root machine enters its first state when registration closes (the first `frame` call), with its
  `onEnter` hooks and its cascade; a hook's events wait for the first step. A request made before the first `frame`
  applies in stage 5 of the first step. A request to a machine that is not active when stage 5 reaches it is
  discarded.
- **Cascade**: a transition of a parent exits, deepest first, every child bound under the state it leaves, then runs
  the parent's exit; then it enters the parent's new state and starts, parent first, every child bound under it. A child
  bound under both states restarts. Requests of one step apply in tree order (by depth, then declaration order).
- **Scope**: `Commands::scopeTo(Entity, Machine)`, `DirectContext::scopeTo(Entity, Machine)` and
  `Scheduler::scopeTo(TaskHandle, Machine) -> bool`. The machine must be declared and active (`OLY_ASSERT`): an inactive
  machine has no state to leave.
- **Bridge, Task 7 to Task 8**: Task 7 replaces flat states with machines while the implicit scope still exists; until
  Task 8 deletes it, `detail::StateScoped` follows the first root machine the `Engine` declared.
- **`oly-schema` command line**: `oly-schema [<game.oly>] [--plugin <p>=<file.oly> ...] [--engine-plugin <p>=<file.oly>
  ...] --emit <emitter>=<target> ...`. The two plugin flags interleave; their order is the install order. Without a game
  file the game namespace is empty. `cpp-plugin` emits the header of the last plugin argument.
- **CMake**: `oly_add_engine_plugin` keeps today's convention (target `oly_<p>`, alias `oly::<p>`, namespace
  `oly::<p>`, `include/oly/<p>/plugin.hpp`). The public `oly_add_plugin` makes target `<p>`, namespace `<p>`,
  `include/<p>/plugin.hpp`, generated `<p>/schema.generated.hpp`. With no `src/*.cpp` the plugin is an `INTERFACE`
  library (its generated header as source, which CMake ≥ 3.19 builds). Each plugin records `OLY_PLUGIN_TARGET_<p>`,
  `OLY_PLUGIN_ENGINE_<p>` and `OLY_PLUGIN_INSTALL_<p>` (the `#include` path of its `plugin.hpp`, empty without one).
- **TS**: `TYPESCRIPT` names a directory; the emitter writes `<dir>/<namespace>.generated.ts` per namespace that
  declares anything. A generated constant carries its qualified name and its stable id as a `bigint` literal.
  `loadRuntime(factory, namespaces)` takes the default exports of the modules the client uses.
- **C API at the boundary**: a stable id crosses as two `uint32_t` (`stableIdLow`, `stableIdHigh`), because
  Emscripten 3.1.74 (`toolchain.env`) splits `i64` arguments without `-sWASM_BIGINT`. `OLY_UNRESOLVED` is `0xFFFFFFFF`.
- **Enxame**: `camera2d::Camera` stays a C++ resource until 2b's `resource` grammar; `camera2d` installs `moveCamera` in
  `app::Update` for every scenario. `waves` owns the machine and the clock; the spawn and the destroy stay in the game,
  gated by the machine's states, because they name game types and a plugin never depends on its game. `railgun` fires
  slugs from the camera centre on its own action; no frozen scenario presses it.

## Global Constraints

- Toolchain only in Docker through `./spur` from Git Bash; there is no C++ compiler on the host. Git runs on the host.
- Code follows `docs/reference/contributor/code-style.md` and the project copy of the style skill in
  `.claude/skills/code-style/` (in this repository a blank line separates a block's preparation from the block). The
  Enxame and generated code follow the same rules where a human reads them.
- Glossary names only, no aliases or compatibility `using` with old names. Game names never in `engine/` or `plugins/`;
  `engine/` never depends on `plugins/`; a plugin never depends on its game.
- No 2D-only type or rule in `core`, `ecs`, `input`, `app` or `capi` (roadmap rule 1). `essentials3d`'s tests stay
  green in every task.
- The identity string never carries `oly::`: `physics2d::Body`, whether the plugin is the engine's or a third party's.
- Stable id: 64-bit FNV-1a of the qualified name's bytes. At most 32 states per machine.
- New tests use the `add-test-case` skill. Every `app`, `ecs` and plugin test that runs a frame or changes the `World`
  ends with `CHECK_INVARIANTS(...world)` (or `checkInvariants` with its message) after its last frame, as the existing
  suites do; a death case is listed in the `CASES` of its module's `contract_death`.
- `OLY_ASSERT` messages name the operation and the qualified name (code-style.md). Close-time messages start with
  `frame: `.
- No task changes `table`, `archetype`, `query*`, `command_buffer` or `world`. If one has to, it keeps
  `checkInvariants` covering the change and runs the `spec-conformance-reviewer` and `perf-reviewer` agents.
- A public API change updates `docs/` and `CHANGELOG.md` `## Unreleased` in the same commit, following
  `docs/reference/contributor/docs-style.md`. Until Task 15 new calls go under `### Migration`; Task 15 writes
  `### Breaking`.
- Engine tests: `./spur test` (preset `debug-asan`, which also builds the native fixture games); a subset with
  `./spur test -R '<regex>'` on ctest names `<module>.<suite>` and `<module>.contract_death.<case>`. Expected end:
  `100% tests passed`.
- Web tests: `./spur games-test`. Expected end: `100% tests passed`.
- Enxame tests: `./spur dev sh -c 'cd games/enxame && OLY_ENGINE_DIR=/app OLY_IN_DOCKER=1 sh ./oly test'`. Expected end:
  `100% tests passed`, with every `enxame.hash.*` and `enxame.replay_determinism` value unchanged.
- Format check: `./spur format-check $(git ls-files -co --exclude-standard '*.cpp' '*.hpp')`.
- Every shell block is self-contained: it starts at the repository root and defines its own variables.
- Commits: English, conventional prefix, short subject, no spec or plan citation. Each message ends with
  `Co-Authored-By: Claude Opus 5.5 <noreply@anthropic.com>`.

## Review Focus

1. A generated handle read before its dynamic initialization (another file's namespace-scope initializer reads
   `game::fire`). Expected: an `OLY_ASSERT` that names the operation and says the handle is unresolved, never another
   action. Test: Task 6, death case `action_unresolved`.
2. A sub-machine bound under two states of its parent, and the parent moving from one to the other. Expected: the
   child exits (its scoped entities go) and restarts in its first state. Test: Task 7, "a child bound under both states
   restarts when its parent moves between them".
3. A request to a sub-machine in the step its parent leaves the bound state. Expected: the request is discarded and no
   hook of the child runs after its exit. Test: Task 7, "a request to a machine that stops in the same step is
   discarded".
4. Two `Engine`s in one process that declare different actions. Expected: each refuses the other's handle by name;
   each snapshot has a slot per id up to its highest declared one. Test: Task 6, "two Engines declare different
   actions".
5. A TS client that imports only some of the WASM module's namespaces. Expected: it loads; a type the client imports
   that the module lacks, or with another layout, fails with `SchemaMismatchError` naming it. Test: Task 4,
   "a client that imports one namespace loads" and "a type missing from the module is named".

## File map

| Path | Task | Responsibility |
|---|---|---|
| `engine/runtime/core/include/oly/core/{stable_id,identity,id_registry}.hpp`, `core/src/id_registry.cpp`, `core/tests/{stable_id,id_registry,contract_death}.cpp` | 1 | stable ids, identity trait, id registry |
| `engine/runtime/ecs/include/oly/ecs/component.hpp`, `ecs/src/component.cpp`, `ecs/tests/component_identity.cpp`, `ecs/tests/contract_death.cpp` | 2 | component identity |
| `engine/schema/codegen/**`, `engine/schema/format/**`, every C++ consumer of generated types | 3 | namespaces, qualified names, C++ emitter |
| `engine/environments/web/clients/typescript/{codegen,core}/**`, `engine/runtime/capi/**`, `engine/environments/web/host/js/**`, `engine/testing/**/*.ts`, `templates/game/web/**` | 4 | TS modules per namespace, resolution by stable id |
| `cmake/{OlyPlugin,OlyGame}.cmake`, `plugins/*/native/CMakeLists.txt`, `tools/{check_boundaries,test_check_boundaries}.py`, `engine/testing/fixture/plugins/{kinematics,thruster,namespaces}/**` | 5 | engine and public plugins, game plugins, plugins with no `install`, row 6 fixture |
| `engine/runtime/input/**`, `engine/runtime/app/src/engine.cpp`, emitters, `capi`, TS action map | 6 | actions per process, actions in plugins |
| `engine/runtime/app/**` (states → machines), emitters, `capi`, TS states, `plugins/essentials{2,3}d/native/tests/hierarchy.cpp` | 7 | machines |
| `engine/runtime/app/**` (scope), `capi`, TS contexts and scheduler | 8 | explicit scope |
| `engine/testing/fixture/plugins/{lights,bells,order}/**` | 9 | row 5 fixture: one plugin binary, two install orders |
| `plugins/physics2d/**` | 10 | `physics2d::Body` and its integration |
| `plugins/camera2d/**`, `games/enxame/**` | 11 | `camera2d`, Enxame camera |
| `games/enxame/plugins/waves/**`, `games/enxame/**` | 12 | `waves` |
| `games/enxame/plugins/railgun/**`, `games/enxame/**` | 13 | the mod `railgun` |
| `templates/game/**`, `cmake/tests/consumer/**`, `docs/**`, `CHANGELOG.md` | 14, 15 | template, documentation |
| `docs/reference/benchmarks/enxame/` | 16 | cost of the scenarios, recorded |

---

### Task 1: Stable ids, the identity trait and the id registry in `core`

**Files:**
- Create: `engine/runtime/core/include/oly/core/stable_id.hpp`, `core/include/oly/core/identity.hpp`,
  `core/include/oly/core/id_registry.hpp`, `core/src/id_registry.cpp`
- Create: `engine/runtime/core/tests/stable_id.cpp`, `core/tests/id_registry.cpp`, `core/tests/contract_death.cpp`;
  Modify: `engine/runtime/core/tests/CMakeLists.txt`

**Interfaces:**
- Produces (namespace `oly::core`):

```cpp
using StableId = uint64_t;

inline constexpr StableId NoStableId = 0;

// 64-bit FNV-1a of the bytes. The same name gives the same id in every build, compiler and environment.
constexpr StableId stableIdOf(std::string_view qualifiedName) noexcept;

// Specialized by generated code: static constexpr std::string_view qualifiedName.
template <class T>
struct Identity;

template <class T>
concept HasIdentity = requires {
  { Identity<T>::qualifiedName } -> std::convertible_to<std::string_view>;
};

inline constexpr uint32_t UnresolvedId = 0;

// Maps a stable id to a dense id, assigned from 1 in resolution order. Not for persisting.
class IdRegistry {
 public:
  // The id of `stableId`, assigning the next one on the first call. The same stable id with another name is a
  // collision (OLY_ASSERT naming both names and the id).
  uint32_t resolve(StableId stableId, std::string_view qualifiedName);
  uint32_t find(StableId stableId) const noexcept;  // UnresolvedId when absent
  std::string_view name(uint32_t id) const;         // id in [1, count()]
  StableId stableId(uint32_t id) const;
  uint32_t count() const noexcept;
};
```

- [ ] **Step 1: Write the failing tests**

`core.stable_id`: `stableIdOf("") == 0xcbf29ce484222325`, `stableIdOf("a") == 0xaf63dc4c8601ec8c`,
`stableIdOf("foobar") == 0x85944171f73967e8` (the published FNV-1a 64 vectors), checked with `static_assert` and
`CHECK`; `stableIdOf("game::Body") != stableIdOf("railgun::Body")`.

`core.id_registry`: "ids start at 1 in resolution order", "resolving again returns the same id", "find returns
UnresolvedId for an unknown id", "name and stableId return what was resolved".

`core.contract_death`, case `registry_collision`: resolve `(0x1234, "a::A")` then `(0x1234, "b::B")`; the assert text
names `a::A` and `b::B`. Register the executable with `oly_add_contract_death(MODULE core SOURCE contract_death.cpp
CASES registry_collision)`.

- [ ] **Step 2: Run them to verify they fail**

Run: `./spur test -R '^core\.'`
Expected: build fails, `oly/core/stable_id.hpp` not found.

- [ ] **Step 3: Implement the three headers and `id_registry.cpp`**

`IdRegistry` keeps a `std::vector` of `(stableId, name)` indexed by `id - 1` and an `std::unordered_map<StableId,
uint32_t>`; `resolve` is called once per handle, never per frame.

- [ ] **Step 4: Run the tests to verify they pass**

Run: `./spur test -R '^core\.'`
Expected: `100% tests passed`, `core.contract_death.registry_collision` included.

- [ ] **Step 5: Commit**

```bash
git add engine/runtime/core
git commit -m "feat(core): add stable ids, the identity trait and an id registry" -m "Co-Authored-By: Claude Opus 5.5 <noreply@anthropic.com>"
```

---

### Task 2: A component knows its stable id

**Files:**
- Modify: `engine/runtime/ecs/include/oly/ecs/component.hpp`, `engine/runtime/ecs/src/component.cpp`
  (`detail::registerType`)
- Create: `engine/runtime/ecs/tests/component_identity.cpp`; Modify: `ecs/tests/CMakeLists.txt`,
  `ecs/tests/contract_death.cpp`
- Docs: `docs/reference/cpp/world-and-entities.md` (the component id paragraph), `CHANGELOG.md` (`### Migration`)

**Interfaces:**
- Consumes: Task 1's `StableId`, `stableIdOf`, `Identity`, `HasIdentity`.
- Produces (namespace `oly::ecs`): `TypeInfo::stableId` (`core::StableId`, `NoStableId` outside the schema);
  `TypeInfo::name` is `Identity<U>::qualifiedName` when `HasIdentity<U>`, `core::typeName<U>()` otherwise;

```cpp
// The ComponentId of a registered type with that stable id. A schema type registers on its first componentId<T>().
std::optional<ComponentId> findComponentId(core::StableId stableId) noexcept;
```

- [ ] **Step 1: Write the failing tests**

In `component_identity.cpp`, with two test structs and hand-written `Identity` specializations (`"test::Body"`,
`"other::Body"`) and one struct without:
- "a type with an identity registers its qualified name and stable id"
- "two types with the same short name in two namespaces get two ComponentIds"
- "findComponentId finds a registered type and not an unknown id"
- "a type without an identity has NoStableId and its C++ name"

Death case `stable_id_collision`: a second test type whose `Identity` repeats `"test::Body"`; `componentId` of both
asserts, naming the qualified name and both C++ type names.

- [ ] **Step 2: Run them to verify they fail**

Run: `./spur test -R '^ecs\.'`
Expected: build fails on `TypeInfo::stableId`.

- [ ] **Step 3: Implement**

`makeTypeInfo<U>` fills `stableId` and `name` from `Identity<U>` when present. `registerType` records the stable id in
a map beside the `TypeInfo` table and asserts when the id is already taken.

- [ ] **Step 4: Run the tests to verify they pass**

Run: `./spur test -R '^ecs\.'`
Expected: `100% tests passed`.

- [ ] **Step 5: Commit**

```bash
git add engine/runtime/ecs docs/reference/cpp/world-and-entities.md CHANGELOG.md
git commit -m "feat(ecs): record the stable id of each schema component" -m "Co-Authored-By: Claude Opus 5.5 <noreply@anthropic.com>"
```

---

### Task 3: Namespaces and qualified names in `oly-schema` and the generated C++

This task moves every generated type into its C++ namespace, so every consumer of a generated type changes in it.
Flat `state`s and action ids stay as they are until Tasks 6 and 7; only their place moves (`game::actions::fire`,
`game::states::menu`). The TS emitter's output does not change until Task 4.

**Files:**
- Modify: `engine/schema/codegen/CMakeLists.txt` (`oly_add_module(NAME schema DEPENDS core)`),
  `codegen/include/oly/schema/{schema,generator,cpp_emitter}.hpp`, `codegen/src/{parser,validation,validation.hpp,merge,generator,cpp_emitter}.cpp`
- Create: `codegen/src/identity.cpp` (or extend `validation.cpp`) for stable ids and the collision check
- Modify tests: `codegen/tests/{parser,merge,cpp_emitter,generator}.cpp`; corpus: rename `merge/repeated_across_plugins`,
  `merge/repeated_component`, `merge/repeated_event` to `merge/ok_*` cases (now valid), add
  `merge/reserved_namespace/`, `merge/repeated_in_namespace/`, `invalid/reserved_plugin_type.oly`
- Modify: `cmake/OlyPlugin.cmake` (passes `--engine-plugin`), `cmake/OlyGame.cmake` (same, for the game)
- Migrate: `plugins/essentials2d/native/**`, `plugins/essentials3d/native/**`, `plugins/physics2d/native/**`,
  `engine/testing/fixture/plugins/**`, `engine/testing/fixture/systems.cpp`, `games/enxame/**/*.{cpp,hpp}`,
  `templates/game/common/native/*`, `cmake/tests/consumer/native/main.cpp`
- Docs: `engine/schema/format/README.md` (namespaces, qualified names, stable ids, reserved names; the `## Hash`
  section stays until Task 4), `docs/reference/cpp/schema.md`, `docs/reference/cpp/plugins.md`, `CHANGELOG.md`

**Interfaces:**
- Consumes: Task 1's `stableIdOf`; Task 2's `Identity` reading.
- Produces (namespace `oly::schema`):
  - `Type`, `Action` and `State` gain `std::string namespaceName` and `core::StableId stableId`; `Type::origin` is
    removed (`namespaceName` replaces it: `"game"` for the game's file).
  - `std::string qualifiedName(std::string_view namespaceName, std::string_view name)` → `"<namespace>::<name>"`.
  - `PluginSource` gains `bool engine`; `Schema::plugins` becomes `std::vector<PluginSource>` without the source text
    (`struct PluginInfo { std::string name; bool engine; }`).
  - `std::string cppNamespace(const PluginInfo&)` → `oly::<p>` or `<p>`; the game's is `game`.
  - `void checkStableIds(const Schema&, core::StableId (*hash)(std::string_view))` throws `SchemaError` naming both
    declarations of a collision, or a name whose id is `NoStableId`; `mergeSchemas` calls it with `core::stableIdOf`.
  - Generated game header, for `component Turret { reload: f32 }` and `action place: button` in the game:

```cpp
namespace game {
  struct Turret {
    float reload;
  };
  static_assert(sizeof(Turret) == 4 && alignof(Turret) == 4, "schema: layout of game::Turret diverges from oly-schema");
  static_assert(offsetof(Turret, reload) == 0, "schema: layout of game::Turret diverges from oly-schema");
}

namespace oly::core {
  template <>
  struct Identity<::game::Turret> {
    static constexpr std::string_view qualifiedName = "game::Turret";
  };
}

namespace game {
  namespace actions {
    inline constexpr oly::input::ButtonAction place{0};
  }
}
```

  A plugin header has the same shape under `oly::<p>` (engine) or `<p>` (public); the game header includes each
  plugin's header (`oly/<p>/schema.generated.hpp` or `<p>/schema.generated.hpp`). The declaration
  (`declareSchema`) and the registry name every type by its full C++ name (`::game::Turret`,
  `::oly::essentials2d::Position`). `declareEvent<T>` receives the qualified name.

- [ ] **Step 1: Write the failing schema tests**

`schema.parser` / `schema.merge`:
- "a game type's qualified name is game::<Name>"; "a plugin type's is <plugin>::<Name>, with no oly:: for an engine
  plugin"
- "the same name in two namespaces merges" (the three renamed corpus cases now load)
- "a name repeated in one namespace across kinds is refused" (`merge/repeated_in_namespace`: a component and an event
  named alike in one plugin file)
- "a plugin named game, app or oly is refused" (`merge/reserved_namespace/1-game.oly`)
- "Plugin is a reserved type name" (`invalid/reserved_plugin_type.oly`, first line
  `# expect: 2:11: "Plugin" is reserved: a namespace holds its plugin's class`)
- "two qualified names with one stable id are refused, naming both" — `checkStableIds` with a hash that returns
  `42` for every name; and "a name whose stable id is 0 is refused" with a hash that returns `0`
- "stable ids equal core::stableIdOf of the qualified name"

`schema.cpp_emitter`: the header contains the three blocks above in that order (find positions of `namespace game {`,
`namespace oly::core {`, the second `namespace game {`); "an engine plugin's types are in oly::<p>, a public plugin's in
<p>"; "the declaration declares events with their qualified names"; "the registry names types with leading ::".

`schema.generator`: "`--engine-plugin` and `--plugin` keep their interleaved order"; "with no game file, cpp-plugin
emits the last plugin's header".

- [ ] **Step 2: Run them to verify they fail**

Run: `./spur test -R '^schema\.'`
Expected: build fails on `namespaceName`, or the new cases fail.

- [ ] **Step 3: Implement the model, parser, validation, merge and command line**

`validateSchema` keeps one name set per file (one file is one namespace). `checkNamesAcrossFiles` is removed: each
file's namespace is distinct, and `mergeSchemas` refuses a plugin named `game`, `app` or `oly` and two plugins with
one name.

- [ ] **Step 4: Implement the C++ emitter in the order above, and run the schema tests**

Run: `./spur test -R '^schema\.'`
Expected: `100% tests passed`.

- [ ] **Step 5: Pass `--engine-plugin` from CMake**

`oly_add_plugin` emits `cpp-plugin` with `--engine-plugin <name>=<file>`; `_oly_add_game_target` passes
`--engine-plugin` for every plugin (all are engine plugins until Task 5).

- [ ] **Step 6: Migrate every consumer to qualified C++ names**

Qualify each generated type at its use: `oly::essentials2d::Position`, `game::Turret`, `game::actions::place`,
`game::states::menu`, no `using` directives. In the plugins' own sources (inside `namespace oly::<p>`) the
unqualified name still resolves. The Enxame's world hash folds the same bytes, so its recorded values must not change.

- [ ] **Step 7: Run every suite**

Run: `./spur test`, then `./spur games-test`, then the Enxame tests (Global Constraints).
Expected: `100% tests passed` three times, Enxame hashes unchanged.

- [ ] **Step 8: Format and commit**

```bash
git add -A engine cmake plugins games templates docs CHANGELOG.md
git commit -m "feat(schema)!: put every declaration in its namespace" -m "Co-Authored-By: Claude Opus 5.5 <noreply@anthropic.com>"
```

---

### Task 4: TS modules per namespace and resolution by stable id

The schema hash goes away; agreement is checked per type, and a WASM module may hold namespaces the client does not
import.

**Files:**
- Modify: `engine/environments/web/clients/typescript/codegen/src/typescript_emitter.cpp`, its tests
- Delete: `engine/schema/codegen/include/oly/schema/hash.hpp`, `codegen/src/hash.cpp`, `codegen/tests/hash.cpp`;
  `Schema::hash` goes
- Modify: `engine/runtime/capi/include/oly/capi/{c_api.h,schema_registry.hpp}`, `capi/src/c_api.cpp`,
  `capi/tests/{c_api,test_schema_registry}.cpp`, `capi/tests/foreign_client.c` (it calls `olySchemaComponentCount`,
  `olySchemaComponentId`, `olySchemaEventCount`, `olySchemaActionCount`, `olySchemaActionKind` and
  `olySchemaStateCount`; it moves to the resolve calls)
- Modify TS: `core/src/{generated,schema,runtime,module,errors,index}.ts`, `core/api/public-exports.txt`,
  `core/tests/unit/*.ts`; `engine/environments/web/host/js/src/game.ts` and its tests;
  `engine/testing/tests/wasm/*.ts`; `engine/testing/CMakeLists.txt` (`TYPESCRIPT` directory);
  `templates/game/web/**`; `cmake/OlyGame.cmake` (`TYPESCRIPT` outputs)
- Docs: `docs/reference/typescript/schema.md`, `docs/reference/c-api.md`, `docs/reference/cmake.md`,
  `engine/schema/format/README.md` (`## Hash` replaced by `## Stable ids`), `docs/reference/errors.md`, `CHANGELOG.md`

**Interfaces:**
- Consumes: Task 3's model and qualified names; Task 2's `findComponentId`.
- Produces, C API (`c_api.h`):

```c
#define OLY_UNRESOLVED 0xFFFFFFFFu

// The stable id crosses as two halves. OLY_UNRESOLVED when the module has no such declaration.
OLY_API uint32_t olyResolveComponent(uint32_t stableIdLow, uint32_t stableIdHigh);  // a ComponentId
OLY_API uint32_t olyResolveEvent(uint32_t stableIdLow, uint32_t stableIdHigh);      // the event's schema index
OLY_API uint32_t olyResolveAction(uint32_t stableIdLow, uint32_t stableIdHigh);     // an ActionId
OLY_API uint32_t olyResolveState(uint32_t stableIdLow, uint32_t stableIdHigh);      // a StateId (until Task 7)
OLY_API uint32_t olyActionKind(uint32_t action);
```

  Removed: `olySchemaHash`, `olySchemaComponentCount`, `olySchemaComponentId`, `olySchemaEventCount`,
  `olySchemaActionCount`, `olySchemaActionKind`, `olySchemaStateCount`. Kept: `olyComponentSize`,
  `olyComponentAlignment`, `olySchemaEventSize`, `olySchemaEventAlignment`. `olyResolveComponent` first calls
  `schemaComponentIds()` once, so every schema type is registered. `schema_registry.hpp`: `SchemaEvent`,
  `SchemaAction` and `SchemaState` gain `core::StableId stableId`; `schemaHash()` goes.
- Produces, generated TS (`<dir>/game.generated.ts`):

```ts
import { componentType, namespaceOf } from "@oly/core/generated";

export const Turret = componentType("game::Turret", 0x3e4b48106cfa3271n, { reload: "f32" }, { size: 4, alignment: 4, offsets: { reload: 0 } });

export default namespaceOf("game", [Turret]);
```

  (`0x3e4b48106cfa3271` is `stableIdOf("game::Turret")`; an emitter test pins it). Constructors take `(qualifiedName, stableId, ...)`;
  `schemaIndex` and `schemaOf` go; `namespaceOf(name, entries): Namespace`. Each type object has `stableId: bigint`
  and `name` (its qualified name).
- Produces, TS core: `loadRuntime(factory: OlyModuleFactory, namespaces: readonly Namespace[]): Promise<Runtime>`;
  `Runtime.namespaces`. The runtime resolves each type once when it loads and keeps a `Map` from type object to
  handle; a type from no namespace passed to `loadRuntime` is a `ContractError` (`type=<qualified name>: type does not
  belong to this runtime`).

- [ ] **Step 1: Write the failing tests**

C++ (`schema` and `schema_typescript` tests): "one module per namespace, named <namespace>.generated.ts"; "a constant
carries its qualified name and its stable id as a bigint literal"; "a namespace that declares nothing has no module".

C API (`capi.c_api`): "resolve finds each schema declaration and returns OLY_UNRESOLVED for an unknown id" over the
test registry, for each kind.

TS (`engine/testing/tests/wasm/load.test.ts`):
- "a client that imports one namespace loads" (only `game`, while the module also has `counting` and `doubling`)
- "a type missing from the module is named" (a hand-built `componentType("game::Ghost", ...)`; the message contains
  `game::Ghost`)
- "a type with another layout is named with both sizes"
- "an action of another kind is named"

- [ ] **Step 2: Run them to verify they fail**

Run: `./spur test -R '^(schema|capi)'`, then `./spur games-test`.
Expected: failures on the new cases.

- [ ] **Step 3: Implement the emitter, the C API, the registry and `OlyGame.cmake`'s directory outputs**

`_oly_add_game_target` lists one output per namespace with a `.oly` (the game and each plugin with a schema), so CMake
reruns the command when one is missing.

- [ ] **Step 4: Implement the TS runtime**

Split each `bigint` into `Number(id & 0xffffffffn)` and `Number(id >> 32n)` for the C API. The check runs in
`loadRuntime`; `SchemaMismatchError` names the qualified name and what differs.

- [ ] **Step 5: Move the TS users to namespaces**

The web host's `loadRuntime(module, namespaces)`, the fixture tests, the web template. Every import of
`fixture.generated.js` becomes imports of `fixture/schema/game.generated.js`, `doubling.generated.js`,
`counting.generated.js`.

- [ ] **Step 6: Run every suite**

Run: `./spur test`, `./spur games-test`, `./spur consumer-test`.
Expected: `100% tests passed` in each; `consumer-test` ends with its success line.

- [ ] **Step 7: Commit**

```bash
git add -A engine cmake templates docs CHANGELOG.md
git commit -m "feat(capi)!: identify declarations by stable id at the boundary" -m "Co-Authored-By: Claude Opus 5.5 <noreply@anthropic.com>"
```

---

### Task 5: Engine plugins, public plugins and plugins with no `install`

**Files:**
- Modify: `cmake/OlyPlugin.cmake`, `cmake/OlyGame.cmake`, `cmake/tests/plugin_order.cmake`
- Modify: `plugins/{essentials2d,essentials3d,physics2d}/native/CMakeLists.txt`,
  `engine/testing/fixture/plugins/{counting,doubling}/CMakeLists.txt` (`oly_add_engine_plugin`)
- Modify: `tools/check_boundaries.py`, `tools/test_check_boundaries.py`
- Create: `engine/testing/fixture/plugins/kinematics/` (engine plugin: `kinematics.oly` with
  `component Body { speed: f32 }`, `include/oly/kinematics/plugin.hpp`, `src/plugin.cpp` whose install adds nothing
  and counts installs), `engine/testing/fixture/plugins/thruster/` (public plugin: `thruster.oly` with
  `component Body { thrust: f32 }`, no `src/`, no `plugin.hpp`), `engine/testing/fixture/plugins/namespaces/`
  (`CMakeLists.txt`, `namespaces.oly` with `tag Ship`, `namespaces_test.cpp`); Modify: `engine/testing/CMakeLists.txt`
- Docs: `docs/reference/cmake.md`, `docs/how-to/write-a-plugin.md`, `docs/how-to/use-a-plugin.md`,
  `docs/explanation/architecture/plugins.md` (public and engine plugins, game plugins, plugins with no `install`),
  `CHANGELOG.md`

**Interfaces:**
- Consumes: Task 3's `--plugin` / `--engine-plugin`.
- Produces: `oly_add_engine_plugin(NAME <p> [SCHEMA <f>] DEPENDS <m...> [PLUGINS <p...>])` and
  `oly_add_plugin(NAME <p> [SCHEMA <f>] DEPENDS <m...> [PLUGINS <p...>])` as fixed in the decisions; the three
  `OLY_PLUGIN_*_<p>` properties; `setUpGame` includes and installs `<namespace>::Plugin` only for plugins whose
  `OLY_PLUGIN_INSTALL_<p>` is set; games link `OLY_PLUGIN_TARGET_<p>`.

- [ ] **Step 1: Write the failing tests**

`namespaces_test.cpp` (game `namespaces_fixture_game`, `PLUGINS kinematics thruster`, `ctest` name
`fixture.namespaces`):
- "two plugins' Body types coexist": `componentId<oly::kinematics::Body>() != componentId<thruster::Body>()`;
  `typeInfo(...).name` equals `"kinematics::Body"` and `"thruster::Body"`; an entity with both passes the invariants.
- "setUpGame installs the plugin with an install and skips the one without": after `setUpGame`,
  `engine.plugin<oly::kinematics::Plugin>()` is installed; that the game links with no `thruster::Plugin` defined is
  the other half of the proof.

`cmake/tests/plugin_order.cmake`: a plugin named `game` or `Bad` stops with a message naming the rule.

`test_check_boundaries.py`: "oly_add_engine_plugin outside plugins/ and engine/ fails" with
`games/g/CMakeLists.txt:1: oly_add_engine_plugin is only for plugins/ and engine/`; inside `plugins/` it passes.

- [ ] **Step 2: Run them to verify they fail**

Run: `./spur test -R '(fixture|cmake|lint)'`
Expected: configure fails on the unknown `oly_add_engine_plugin`, or the new cases fail.

- [ ] **Step 3: Implement the two functions, the game side and the lint**

Shared work goes to one internal `_oly_add_plugin_target`. A public plugin with `SCHEMA` emits with `--plugin`; an
engine one with `--engine-plugin`.

- [ ] **Step 4: Run every suite**

Run: `./spur test`, `./spur games-test`.
Expected: `100% tests passed`.

- [ ] **Step 5: Commit**

```bash
git add -A cmake plugins engine/testing tools docs CHANGELOG.md
git commit -m "feat(cmake): add public plugins, game plugins and plugins with no install" -m "Co-Authored-By: Claude Opus 5.5 <noreply@anthropic.com>"
```

---

### Task 6: Actions with per-process ids, declared by plugins

**Files:**
- Modify: `engine/runtime/input/include/oly/input/action_map.hpp`, `input/src/action_map.cpp`,
  `input/tests/{action_map,contract_death}.cpp` (`input` already depends on `core`)
- Modify: `engine/runtime/app/include/oly/app/engine.hpp`, `app/src/engine.cpp` (`declareAction`), `app/tests/actions.cpp`
- Modify: `engine/schema/codegen/src/{validation,cpp_emitter}.cpp` (plugins may declare actions; handles in the
  namespace), the TS emitter, their tests; corpus `merge/plugin_action/` becomes an `ok` case
- Modify: `engine/runtime/capi/src/{c_api,engine_api}.cpp`, `capi/include/oly/capi/engine_api.h` (comments),
  `capi/tests/*`; TS `core/src/{action_map,runtime}.ts`, `engine/testing/tests/wasm/actions.test.ts`
- Migrate: `game::actions::x` → `game::x` in `games/enxame/**`, `templates/game/common/native/*`, fixture
- Docs: `docs/reference/cpp/input.md`, `docs/reference/typescript/input.md`, `docs/reference/c-api.md`,
  `docs/reference/limits.md` (the line "A plugin `.oly` cannot declare actions or states" loses "actions"),
  `CHANGELOG.md`

**Interfaces:**
- Consumes: Task 1's `IdRegistry`, `stableIdOf`.
- Produces (namespace `oly::input`):

```cpp
// Per process, from 1. The same qualified name with another kind is a contract error (OLY_ASSERT).
ActionId resolveAction(core::StableId stableId, std::string_view qualifiedName, ActionKind kind);
ButtonAction buttonAction(std::string_view qualifiedName);
Axis2dAction axis2dAction(std::string_view qualifiedName);
PointerAction pointerAction(std::string_view qualifiedName);
ActionKind actionKind(ActionId action);              // of a resolved action
std::string_view actionName(ActionId action);        // its qualified name

class ActionMap {
 public:
  void declare(ActionId action);                     // a resolved action; twice is an OLY_ASSERT
  ButtonAction declareButton(std::string_view qualifiedName);   // resolve, then declare
  Axis2dAction declareAxis2d(std::string_view qualifiedName);
  PointerAction declarePointer(std::string_view qualifiedName);
  bool declared(ActionId action) const noexcept;
  uint32_t actionCount() const noexcept;             // declared actions
  // One entry per ActionId from 0 to the highest declared, an undeclared slot all zero.
  std::span<const ActionState> snapshot() const noexcept;
};
```

  Every other `ActionMap` call on an undeclared action asserts with
  `<operation>: action "<qualified name>" is not declared in this Engine`, or
  `<operation>: action id 0 is unresolved (a handle read before its initialization)`.
  `Engine::declareAction(ActionId)` forwards to `actions().declare`. Generated handle:
  `inline const oly::input::ButtonAction place = oly::input::buttonAction("game::place");` in the handles block;
  `declareSchema` calls `engine.declareAction(::game::place.id)` for every merged action, plugins first.
  `olyResolveAction` returns the per-process id; `olyEngineActionSnapshot` keeps its pointer, and TS reads slot
  `ActionId`.

- [ ] **Step 1: Write the failing tests**

`input.action_map`: "ids are per process and start at 1"; "an undeclared slot reads zero in the snapshot"; "the
snapshot has a slot per id up to the highest declared"; "two Engines declare different actions" (`app.actions`: each
refuses the other's handle, through death cases).
`input.contract_death`: `action_undeclared` (message names the qualified name), `action_unresolved` (a
`ButtonAction{0}`), `action_kind_mismatch` (one qualified name resolved as button, then as axis2d).
`schema.merge`: "a plugin declares an action; its handle is in the plugin's namespace".
TS `actions.test.ts`: "a plugin action binds and reads through TS" (an action declared by a fixture plugin's `.oly`:
add `action poke: button` to `counting.oly` and read it from TS).

- [ ] **Step 2: Run them to verify they fail**

Run: `./spur test -R '^(input|app|schema)\.'`
Expected: failures on the new cases.

- [ ] **Step 3: Implement the registry, the `ActionMap`, the emitters, the C API and TS**

The registry is a function-local static `core::IdRegistry` plus a vector of kinds. `ActionMap` storage grows to the
highest declared id; per-call work stays one index.

- [ ] **Step 4: Run every suite**

Run: `./spur test`, `./spur games-test`, then the Enxame tests.
Expected: `100% tests passed` in each, Enxame hashes unchanged.

- [ ] **Step 5: Commit**

```bash
git add -A engine games templates docs CHANGELOG.md
git commit -m "feat(input)!: resolve actions at run time and let plugins declare them" -m "Co-Authored-By: Claude Opus 5.5 <noreply@anthropic.com>"
```

---

### Task 7: State machines

**Files:**
- Modify: `engine/runtime/app/include/oly/app/{state,controls,engine,order,context,state_context,system_parameters}.hpp`,
  `app/src/{engine_states,controls,context,engine,state}.cpp`; Create: `app/include/oly/app/machine.hpp`,
  `app/src/machine.cpp`
- Modify tests: `engine/runtime/app/tests/{states,state_scope,system_order,system_parameters,systems,timing,recovery,contract_death}.cpp`;
  Create: `app/tests/machines.cpp`, `app/tests/support/machines.hpp` (hand-written machine types and
  `MachineDefinition` specializations for the suites)
- Modify: `engine/schema/**` (grammar `machine`, `state` removed; plugins may declare machines; corpus:
  `invalid/state_name.oly`, `too_many_states.oly`, `repeated_action_state.oly`, `valid/thirty_two_states.oly` rewritten
  for machines; `merge/plugin_state/` → `merge/plugin_machine/`, an `ok` case; `invalid/machine_type_collision.oly`)
- Modify: the TS emitter; `engine/runtime/capi/**`; TS `core/src/{engine,context,state_context,state_mask,runtime,schema,generated}.ts`;
  `engine/testing/fixture/fixture.oly` (`machine game { menu, playing, gameOver }`), `engine/testing/tests/wasm/states.test.ts`
- Modify: `plugins/essentials2d/native/tests/hierarchy.cpp`, `plugins/essentials3d/native/tests/hierarchy.cpp`
- Docs: `engine/schema/format/README.md`, `docs/reference/cpp/states.md`, `docs/reference/typescript/states.md`,
  `docs/reference/c-api.md`, `docs/reference/errors.md`, `docs/reference/limits.md` (32 states per machine; plugins
  declare machines), `CHANGELOG.md`

**Interfaces:**
- Consumes: Task 1's `IdRegistry`; Task 2's `componentId` of the machine type (its scope tag, used in Task 8).
- Produces (namespace `oly::app`):

```cpp
using MachineId = uint32_t;  // per process, from 1
using StateMask = uint32_t;

inline constexpr uint32_t MaxStatesPerMachine = 32;
inline constexpr uint32_t NoStateIndex = 0xFFFFFFFFu;

struct Machine {
  MachineId id;
};

struct State {
  MachineId machine;
  uint32_t index;  // NoStateIndex: the machine is not active
};

// Specialized by generated code: qualifiedName and std::array<std::string_view, N> states (qualified).
template <class M>
struct MachineDefinition;

// Resolves the machine of type M once (function-local static), registering its states and its scope tag.
template <class M>
Machine machineOf();
std::string_view machineName(Machine machine);
std::string_view stateName(State state);
uint32_t machineStateCount(Machine machine);
std::optional<State> findState(core::StableId stableId) noexcept;
std::optional<Machine> findMachine(core::StableId stableId) noexcept;

// A system parameter: requests a state of machine M. Declares a write of ecs::resourceId<StateRequest<M>>().
template <class M>
class StateRequest {
 public:
  void request(State state);  // state of another machine: OLY_ASSERT naming both machines
};

struct StepInfo {
  double time;
  float fixedDeltaTime;
  float interpolation;
  bool paused;
  const detail::MachineStates* machines;
  State state(Machine machine) const noexcept;
};
```

  `Engine`: `declareMachine(Machine)`; `bindSubMachine(Machine child, State parentState)`; `requestState(State)`;
  `State state(Machine) const`; `onEnter(State, name, function, userData)` / `onExit(...)`;
  `setSystemStates(SystemId, std::initializer_list<State>)`, `setSystemStateMask(SystemId, Machine, StateMask)` and the
  two handler variants; `SystemBuilder::inStates(std::initializer_list<State>)`. `StateContext::fromState()` /
  `toState()` return `State` (`index == NoStateIndex` on a start). `EngineContext::requestState(State)`,
  `state(Machine)`. `StateId`, `NoState`, `declareState` and `stateCount` are removed. Close-time errors:
  `frame: machine "<child>" is bound under two parents, "<a>" and "<b>"` and
  `frame: machines bound in a cycle: <a> -> <b> -> <a>`. Generated, for `machine waves { intermission, assault }`:
  `struct Waves {};` in the types block, `Identity<::waves::Waves>` = `"waves::waves#scope"` and
  `MachineDefinition<::waves::Waves>` in the specializations block, and in the handles block:

```cpp
inline const oly::app::Machine waves = oly::app::machineOf<Waves>();
inline const oly::app::State intermission{waves.id, 0};
inline const oly::app::State assault{waves.id, 1};
```

  C API: `olyResolveMachine(low, high)`; `olyResolveState(low, high, uint32_t* machineOut)` returns the index;
  `olyMachineStateCount(machine)`; `olyEngineRequestState(engine, machine, state)`; `olyEngineState(engine, machine)`
  (`OLY_NO_STATE` when inactive); `olyEngineSetSystemStates(engine, systemId, machine, stateMask)`, the handler one
  likewise; `olyEngineAdd{Native,Script}StateHook(engine, when, machine, state, name)`;
  `olyEngineBindSubMachine(engine, child, parentMachine, parentState)`. TS: `machineType(qualifiedName, stableId,
  stateNames)`, `stateType(qualifiedName, stableId, machine, index)`; `Engine.state(machine)`, `requestState(state)`,
  `bindSubMachine(machine, parentState)`, `inState(...states)` with the decision's OR/AND rule.

- [ ] **Step 1: Write the failing schema tests**

`schema.parser`: "a machine lists its states in order"; "a machine with no state is refused"; "33 states in one
machine are refused"; "a declared type named like a machine's type is refused"
(`invalid/machine_type_collision.oly`: `component Waves { a: u8 }` after `machine waves { a }`);
`schema.cpp_emitter`: the three generated pieces above, in their blocks.

- [ ] **Step 2: Write the failing `app` tests**

In `machines.cpp`, each test ends with `CHECK_INVARIANTS(world)`:
- "a root machine starts in its first state on the first frame, with its onEnter hooks"
- "a request before the first frame applies in stage 5 of the first step"
- "a sub-machine starts when its parent enters a state it is bound under and stops when the parent leaves it"
- "exit cascades deepest first, then the parent; entry runs the parent, then the children"
- "a child bound under both states restarts when its parent moves between them"
- "a request to a machine that stops in the same step is discarded"
- "requests of one step apply parent first"
- "inStates is OR within a machine and AND across machines"
- "two systems that request two machines in one phase need no order; two that request one machine do"
- "StepInfo::state reads each machine; inactive reads NoStateIndex"
- "32 states in one machine use the highest bit of its mask"

`contract_death`: `machine_second_parent`, `machine_cycle` (both at the first `frame`), `machine_undeclared` (request
with a machine the `Engine` did not declare, message names it), `request_other_machine` (`StateRequest<A>` given a state
of `B`).

Rewrite `states.cpp` and `state_scope.cpp` onto one machine declared from `support/machines.hpp`: the behaviour they
pin stays, except "initial state enters in stage 5 of the first step", which becomes the first two `machines.cpp`
tests.

- [ ] **Step 3: Run them to verify they fail**

Run: `./spur test -R '^(schema|app)\.'`
Expected: build fails on `Machine`.

- [ ] **Step 4: Implement the registry, the parser and emitters, then the `Engine`**

The `Engine` keeps a `std::vector<MachineEntry>` indexed by `MachineId` (declared flag, current index, requested
index, parent binding, hooks, children per state) and, once registration closes, the machines in tree order. A system
or handler keeps its conditions as a small vector of `(MachineId, StateMask)`. The implicit scope follows the first
declared root machine (the bridge; Task 8 removes it).

- [ ] **Step 5: Implement the C API and TS, and migrate the fixture and TS tests**

`states.test.ts` follows `states.cpp`; the web fixture adds a test that binds a machine under `game::playing` from TS.

- [ ] **Step 6: Run every suite**

Run: `./spur test`, `./spur games-test`, then the Enxame tests.
Expected: `100% tests passed` in each.

- [ ] **Step 7: Commit**

```bash
git add -A engine plugins docs CHANGELOG.md
git commit -m "feat(app)!: replace flat states with state machines" -m "Co-Authored-By: Claude Opus 5.5 <noreply@anthropic.com>"
```

---

### Task 8: Explicit scope

**Files:**
- Modify: `engine/runtime/app/include/oly/app/{context,system_parameters,scheduler,engine}.hpp`,
  `app/include/oly/app/detail/task_queue.hpp`, `app/src/{context,engine_states,scheduler,task_queue}.cpp`
- Delete: `engine/runtime/app/include/oly/app/detail/state_scoped.hpp`
- Modify tests: `app/tests/{state_scope,task_queue,contract_death}.cpp`
- Modify: `engine/runtime/capi/**` (`olyContextPersist` and `olyEnginePersistTask` removed; `olyDirectSpawn` no longer
  scopes); TS `core/src/{direct_context,system_context,scheduler}.ts`, `engine/testing/tests/wasm/*.ts`
- Docs: `docs/reference/cpp/states.md` (scope), `docs/reference/cpp/schedule.md`, `docs/reference/typescript/states.md`,
  `docs/reference/typescript/schedule.md`, `docs/reference/c-api.md`, `docs/reference/limits.md` (two `Engine`s share
  each machine's tag), `CHANGELOG.md`

**Interfaces:**
- Consumes: Task 7's `Machine` and the scope tag `componentId<M>()` the registry recorded.
- Produces: `Commands::scopeTo(ecs::Entity, Machine)` (deferred add of the machine's scope tag);
  `DirectContext::scopeTo(ecs::Entity, Machine)` (direct; the entity must be alive); `Scheduler::scopeTo(TaskHandle,
  Machine) -> bool` (false when the task is not pending). `persist` goes from all three. Spawns and tasks are born
  unscoped. On a machine's change of state (its own or by cascade) the `Engine` destroys every entity with that
  machine's tag and cancels, with discard, every task scoped to it. C API: `olyContextScopeTo(engine, index,
  generation, machine)`, `olyEngineScopeTaskTo(engine, slot, generation, machine)`. TS: `scopeTo(entity, machine)` on the
  contexts, `scheduler.scopeTo(task, machine)`.

- [ ] **Step 1: Write the failing tests**

`state_scope.cpp`, rewritten (each ends with `CHECK_INVARIANTS(world)`):
- "spawns are born unscoped while a machine is active"
- "an entity scoped to a machine is destroyed when the machine changes state"
- "an entity scoped to a sub-machine is destroyed when the parent's cascade stops it"
- "an entity scoped to one machine survives another machine's change"
- "scopeTo in a system in the step of a change: the tag lands at the flush and the entity goes at stage 5"
- "a task scoped to a machine is cancelled with discard once; an unscoped one stays"
- "a discard that schedules a scoped task during the cleanup is also cancelled"
- every existing case that still applies (`onExit` creations, cascading observers), moved to `scopeTo`
`contract_death`: `scope_inactive_machine`, `scope_undeclared_machine`.
TS: `states.test.ts` "scopeTo from a system, a handler and a task".

- [ ] **Step 2: Run them to verify they fail**

Run: `./spur test -R '^app\.'`
Expected: build fails on `scopeTo`.

- [ ] **Step 3: Implement**

The `Engine` keeps one lazily created `QueryById` per machine scope tag (as `scopedQuery_` today, which goes). The task
queue's `scoped` flag becomes a `MachineId` (`0`: unscoped).

- [ ] **Step 4: Run every suite**

Run: `./spur test`, `./spur games-test`.
Expected: `100% tests passed`.

- [ ] **Step 5: Commit**

```bash
git add -A engine docs CHANGELOG.md
git commit -m "feat(app)!: scope entities and tasks to a machine explicitly" -m "Co-Authored-By: Claude Opus 5.5 <noreply@anthropic.com>"
```

---

### Task 9: One plugin binary, two install orders (row 5)

**Files:**
- Create: `engine/testing/fixture/plugins/lights/` (engine plugin: `lights.oly` with `machine light { off, on }` and
  `action toggle: button`; `include/oly/lights/plugin.hpp` with resource `PressCount`; `src/plugin.cpp`: a system in
  its own phase that switches `light` on each press of `toggle` and counts presses)
- Create: `engine/testing/fixture/plugins/bells/` (the same shape: `machine bell { silent, ringing }`,
  `action ring: button`)
- Create: `engine/testing/fixture/plugins/order/` (`CMakeLists.txt` with two games, `order.oly` with `tag Marker`,
  `order_test.cpp` compiled into both); Modify: `engine/testing/CMakeLists.txt`

**Interfaces:**
- Consumes: Tasks 5–7.
- Produces: games `order_lights_first_game` (`PLUGINS lights bells`) and `order_bells_first_game`
  (`PLUGINS bells lights`), ctest `fixture.order.lights_first` and `fixture.order.bells_first`, both linking the one
  `oly_lights` and one `oly_bells` library.

- [ ] **Step 1: Write the test**

`order_test.cpp` (each ends with `CHECK_INVARIANTS(world)`):
- "each plugin's action and machine work": bind `oly::lights::toggle` and `oly::bells::ring` to two keys, press both,
  run frames; `oly::lights::light` is `on`, `oly::bells::bell` is `ringing`, each `PressCount` is 1.
- "a plugin's machine binds under another plugin's state": `bindSubMachine(oly::bells::bell, oly::lights::on)`; the bell
  runs only while the light is on.
- "the install order is the list's": compare the two plugins' first `SystemId`s against a compile definition
  `ORDER_LIGHTS_FIRST` set by the CMake of each game, so each binary proves it got its own order.

- [ ] **Step 2: Run it and make it pass**

Run: `./spur test -R '^fixture\.'`
Expected: `100% tests passed`, both `fixture.order.*` included.

- [ ] **Step 3: Commit**

```bash
git add engine/testing
git commit -m "test(fixture): run one plugin binary in two install orders" -m "Co-Authored-By: Claude Opus 5.5 <noreply@anthropic.com>"
```

---

### Task 10: `physics2d::Body`

**Files:**
- Create: `plugins/physics2d/physics2d.oly` (`component Body { velocityX: f32, velocityY: f32 }`)
- Modify: `plugins/physics2d/native/CMakeLists.txt` (`SCHEMA`), `native/include/oly/physics2d/plugin.hpp`,
  `native/src/plugin.cpp`; Create: `native/tests/integration.cpp`; Modify: `native/tests/CMakeLists.txt`
- Modify: `games/enxame/tests/check_phase_order.cmake` (the new system)
- Docs: `docs/explanation/architecture/plugins.md#physics2d`, `docs/reference/limits.md` (the physics line), `CHANGELOG.md`

**Interfaces:**
- Produces: `oly::physics2d::Body`; system `integrate` (name `"physics2d.integrate"`) in `Physics`:
  `Query<essentials2d::Position, const Body>`, `Position += velocity * fixedDeltaTime`.

- [ ] **Step 1: Write the failing test**

`physics2d.integration`: "a body moves by its velocity each step"; "an entity with no Body does not move". Each ends with
`CHECK_INVARIANTS(world)`.

- [ ] **Step 2: Run it to verify it fails, implement, run it to verify it passes**

Run: `./spur test -R '^physics2d\.'`
Expected first: build fails on `Body`; then `100% tests passed`.

- [ ] **Step 3: Run the Enxame tests**

Expected: `100% tests passed`, hashes unchanged (no scenario spawns a `Body`).

- [ ] **Step 4: Commit**

```bash
git add plugins/physics2d games/enxame/tests docs CHANGELOG.md
git commit -m "feat(physics2d): integrate Position by Body" -m "Co-Authored-By: Claude Opus 5.5 <noreply@anthropic.com>"
```

---

### Task 11: `camera2d`

**Files:**
- Create: `plugins/camera2d/camera2d.oly` (`action pan: axis2d`, `action zoomIn: button`, `action zoomOut: button`),
  `plugins/camera2d/native/{CMakeLists.txt,include/oly/camera2d/plugin.hpp,src/plugin.cpp,tests/CMakeLists.txt,tests/camera.cpp}`;
  Modify: `plugins/CMakeLists.txt`
- Modify: `games/enxame/enxame.oly` (drops `pan`, `zoomIn`, `zoomOut`), `games/enxame/native/resources.hpp` (drops
  `Camera`), `games/enxame/native/scenario.cpp`, `games/enxame/desktop/window_game.cpp`, every `Camera` reader,
  `games/enxame/cmake/game.cmake` (`PLUGINS physics2d camera2d`), `games/enxame/tests/check_phase_order.cmake`
- Docs: `docs/explanation/architecture/plugins.md` (new `camera2d` section), `docs/reference/limits.md` (camera line),
  `CHANGELOG.md`

**Interfaces:**
- Produces (namespace `oly::camera2d`): resource `struct Camera { float x = 0.0f; float y = 0.0f; float zoom = 1.0f; };`
  inserted by `install` when the `World` has none; system `moveCamera` in `app::Update`, with the Enxame's values
  (`PanSpeed` 400, `ZoomRate` 1.5, zoom clamped to [0.05, 8]); handles `pan`, `zoomIn`, `zoomOut`.

- [ ] **Step 1: Write the failing tests**

`camera2d.camera` (each ends with `CHECK_INVARIANTS(world)`): "pan moves the camera by PanSpeed / zoom per second";
"zoomIn and zoomOut stay within the clamp"; "two Engines on one World share one Camera".

- [ ] **Step 2: Run them to verify they fail, implement the plugin, run them to verify they pass**

Run: `./spur test -R '^camera2d\.'`
Expected first: configure fails on the missing plugin; then `100% tests passed`.

- [ ] **Step 3: Move the Enxame onto it**

Scenarios set the camera with `world.resource<oly::camera2d::Camera>() = {...}`; the desktop binds
`oly::camera2d::pan`, `zoomIn` and `zoomOut` to the same keys and no longer registers `moveCamera`. Every scenario now
runs `moveCamera` with no input: record it for Task 16.

- [ ] **Step 4: Run the Enxame tests**

Expected: `100% tests passed`, hashes unchanged.

- [ ] **Step 5: Commit**

```bash
git add -A plugins games/enxame docs CHANGELOG.md
git commit -m "feat(camera2d): add the camera plugin and move the Enxame onto it" -m "Co-Authored-By: Claude Opus 5.5 <noreply@anthropic.com>"
```

---

### Task 12: `waves`, a game plugin with a machine

**Files:**
- Create: `games/enxame/plugins/waves/{CMakeLists.txt,waves.oly,include/waves/plugin.hpp,src/plugin.cpp}`;
  `waves.oly` is `machine waves { intermission, assault }`
- Modify: `games/enxame/cmake/game.cmake` (`add_subdirectory(plugins/waves)` before `oly_add_game`, `PLUGINS ...
  waves`), `games/enxame/native/{waves.cpp,systems.hpp,resources.hpp,scenario.cpp,headless.cpp}`,
  `games/enxame/tests/check_phase_order.cmake`

**Interfaces:**
- Inside `namespace waves` the machine variable hides the namespace (decisions): the plugin writes `assault`, the game
  writes `waves::assault`.
- Produces (namespace `waves`): resource `struct WaveClock { uint32_t stepsPerWave = 60; uint32_t stepInWave = 0;
  uint32_t wavesCompleted = 0; };`, inserted by `install` when absent; set `struct Clock {}`; system `advanceWaves`
  (`UpdateBefore`, in `Clock`): at `stepInWave == 0` it requests `assault`; at `stepsPerWave - 1` it requests
  `intermission` and counts the wave; then it advances `stepInWave`.
- Game: `runWaves` splits into `spawnWave` (`.inStates({waves::intermission})`, spawns at `stepInWave == 0`) and
  `clearWave` (`.inStates({waves::assault})`, destroys at the last step), both `.before<waves::Clock>()`. The spawn
  count per wave stays in a game resource. S8 sets `WaveClock::stepsPerWave` from its frozen `WaveParameters`. The
  spawn and destroy happen in the same steps, in the same order, as before: the workload is unchanged (rule 7).

- [ ] **Step 1: Run the Enxame tests before the change and keep the S8 hash and run outputs**

Expected: `100% tests passed`; note `enxame.hash.S8` and the S8 wave records of `enxame.run.S8`.

- [ ] **Step 2: Write the plugin and move the game onto it**

- [ ] **Step 3: Run the Enxame tests**

Expected: `100% tests passed`, `enxame.hash.S8` unchanged, the S8 records (archetypes, live entities per wave)
unchanged.

- [ ] **Step 4: Commit**

```bash
git add -A games/enxame
git commit -m "refactor(enxame): drive the waves with the waves plugin's machine" -m "Co-Authored-By: Claude Opus 5.5 <noreply@anthropic.com>"
```

---

### Task 13: The mod `railgun`

**Files:**
- Create: `games/enxame/plugins/railgun/{CMakeLists.txt,railgun.oly,include/railgun/plugin.hpp,src/plugin.cpp}`;
  `railgun.oly` is `component Body { life: f32 }` and `action fire: button`; `PLUGINS physics2d camera2d`
- Modify: `games/enxame/cmake/game.cmake`, `games/enxame/native/scenario.cpp` (`moveProjectiles` gains
  `.before<railgun::Railgun>()`), `games/enxame/desktop/window_game.cpp` (binds `railgun::fire` to Space, draws slugs),
  `games/enxame/tests/check_phase_order.cmake`
- Docs: `docs/reference/limits.md` (the line "A plugin declared by a game is not supported yet" goes)

**Interfaces:**
- Produces (namespace `railgun`): set `struct Railgun {}`; systems in `UpdateAfter`, in `Railgun`: `fireRailgun` spawns,
  on each press of `railgun::fire`, a slug with `oly::essentials2d::Position` at the camera centre,
  `oly::physics2d::Body{SlugSpeed, 0}` and `railgun::Body{SlugLife}`; `expireSlugs` lowers `life` by the step and
  destroys a slug at zero. `physics2d` integrates the slugs.

- [ ] **Step 1: Write the mod and wire it**

- [ ] **Step 2: Run the Enxame tests**

Expected: `100% tests passed`, hashes unchanged; `enxame.headless` runs the desktop game with the mod for 120 frames.

- [ ] **Step 3: Commit**

```bash
git add -A games/enxame docs
git commit -m "feat(enxame): add the railgun mod with its own Body" -m "Co-Authored-By: Claude Opus 5.5 <noreply@anthropic.com>"
```

---

### Task 14: The game template

**Files:**
- Modify: `templates/game/**` (`game::Player`, `game::move`, `oly::essentials2d::Position` in the native template;
  the web template's imports of `game.generated.js` and `essentials2d.generated.js`), `cmake/tests/consumer/**`,
  `docs/reference/game-template.md`

- [ ] **Step 1: Run the consumer tests**

Run: `./spur consumer-test`, then `./spur subproject-test`.
Expected: both end with their success line. Tasks 3, 4 and 6 kept the template compiling; this task closes what they
left and the template's docs.

- [ ] **Step 2: Commit**

```bash
git add -A templates cmake/tests docs
git commit -m "docs(template): use namespaced schema names" -m "Co-Authored-By: Claude Opus 5.5 <noreply@anthropic.com>"
```

---

### Task 15: Documentation

**Files:**
- Modify: `docs/explanation/architecture/schema-and-codegen.md`, `docs/explanation/architecture/plugins.md`,
  `docs/explanation/concepts/{schema,states,plugins}.md`, `docs/explanation/architecture/decisions.md` (rows: stable
  ids by qualified name; internal and external ids; machines and explicit scope; the two plugin functions),
  `docs/reference/glossary.md` (qualified name, stable id, namespace, machine, sub-machine, scope),
  `docs/reference/limits.md`, `docs/how-to/gameplay-recipes.md`, `docs/how-to/typescript/gameplay-recipes.md`,
  `CHANGELOG.md`

- [ ] **Step 1: Rewrite the pages**

`limits.md` loses: "A plugin `.oly` cannot declare actions or states", "A plugin with no `install` is not supported
yet", "A plugin declared by a game is not supported yet"; "The 32-state limit counts the merged schema" becomes the
per-machine limit; the camera line goes. `CHANGELOG.md` moves this phase's `### Migration` entries that break a game
into `### Breaking` and writes the migration list: types under `game::` and `<plugin>::`, `state` replaced by
`machine`, `persist` removed and `scopeTo`, `schemaHash` removed, `TYPESCRIPT` a directory, `oly_add_engine_plugin`.

- [ ] **Step 2: Run the link check and the lints**

The link checker is not a ctest test (`docs/reference/contributor/docs-style.md`); it runs by hand.

Run: `./spur dev python3 -I tools/check_links.py --root .`, then `./spur test -R '^oly\.lint'`.
Expected: the checker prints nothing and exits 0; then `100% tests passed`.

- [ ] **Step 3: Commit**

```bash
git add docs CHANGELOG.md
git commit -m "docs: describe namespaces, machines and game plugins" -m "Co-Authored-By: Claude Opus 5.5 <noreply@anthropic.com>"
```

---

### Task 16: The cost of the scenarios, recorded

Every scenario now runs `moveCamera`, `advanceWaves`, `physics2d.integrate`, `fireRailgun` and `expireSlugs` (roadmap
rule 4: recorded, not gated).

**Files:**
- Create: `docs/reference/benchmarks/enxame/5eec212-<head>-S*.json` (copied from the compare results)
- Modify: `docs/reference/benchmarks/enxame/README.md` (a phase 2a section: the ratios, the systems added)

- [ ] **Step 1: Run the comparison on the host**

```bash
cd "$(git rev-parse --show-toplevel)"
head=$(git rev-parse --short HEAD)
sh games/enxame/compare/compare.sh 5eec212 "$head"
```

Expected: a folder `games/enxame/build/compare-results/<stamp>-5eec212-<head>/` with one JSON per scenario and size;
the script removes its worktrees itself (`git worktree list` shows none of them after it).

- [ ] **Step 2: Record the ratios and commit**

```bash
git add docs/reference/benchmarks/enxame
git commit -m "docs(bench): record the phase 2a scenarios against phase 0" -m "Co-Authored-By: Claude Opus 5.5 <noreply@anthropic.com>"
```
