# Errors

[Reference](../README.md#reference) · Fix without an error: [Fix common problems](../how-to/fix-common-problems.md)

Every message a game reaches through ordinary misuse of the public API, the build and the `oly` command, copied from the code that prints it. `<name>` stands for text the code fills in; search for the words around it. An entity is written `<index>:<generation>`.

- [C++](#c): the configure, schema and compile messages, then the `OLY_ASSERT` messages and the exceptions of the C++ code.
- [TypeScript](#typescript): the `ContractError`, `SchemaMismatchError` and `Error` messages of `@oly/core`, `@oly/web-host` and the web template.
- [oly](#oly): the messages of the `oly` command.

A C++ row gives the TypeScript form of the same mistake in the column **In TypeScript**, and a TypeScript row gives the C++ form in **In C++**. `none` means that language has no check or message for it.

## C++

### At build time

The CMake and `oly-schema` messages are the same in every environment: a web game's `oly build` shows them too. They have no TypeScript form.

#### CMake

CMake stops the configure with `CMake Error at <file>:<line> (message):` followed by the message.

| Message | Origin | Cause | Fix |
|---|---|---|---|
| `<target>: oly_add_game needs DIMENSION 2d\|3d` | `oly_add_game` | the call has no `DIMENSION` | add `DIMENSION 2d` or `DIMENSION 3d` |
| `<value>: DIMENSION is 2d or 3d` | `oly_add_game` | `DIMENSION` has another value | write `2d` or `3d` |
| `<target>: oly_add_game needs ENVIRONMENT web\|native` | `oly_add_game` | the call has no `ENVIRONMENT` | add `ENVIRONMENT web` or `ENVIRONMENT native` |
| `<target> is a <environment> game, but this build is <environment>` | `oly_add_game` | the game's `ENVIRONMENT` is not the environment of the configure | build the game with `oly build`, or guard the call with `if(OLY_ENVIRONMENT STREQUAL "<environment>")` |
| `<target>: <plugin> comes from DIMENSION; do not list it in PLUGINS or DEV_PLUGINS` | `oly_add_game` | `essentials2d` or `essentials3d` is in `PLUGINS` or `DEV_PLUGINS` | remove it from the list |
| `development plugin <plugin> is also in PLUGINS` | `oly_add_game` | a plugin is in both lists | keep it in one list |
| `plugin <plugin> is in PLUGINS and depends on the development plugin <dev>` | `oly_add_game` | a `PLUGINS` entry reaches a `DEV_PLUGINS` entry, so a distribution would ship it | move `<plugin>` to `DEV_PLUGINS`, or `<dev>` to `PLUGINS` |
| `OLY_DISTRIBUTION is for native builds, not for Emscripten`, `OLY_DISTRIBUTION needs CMAKE_BUILD_TYPE Release, not '<type>'` | configure | the option is on in a web build or in another build type | configure a native `Release` build |
| `oly_game_assets: <target> is not a target; call oly_game_assets after oly_add_game`, `oly_game_assets: <target> needs DIRECTORY <folder>` | `oly_game_assets` | the call comes before `oly_add_game`, or has no `DIRECTORY` | call it after `oly_add_game`, with the folder |
| `the asset folder <folder>, declared with oly_game_assets, does not exist` | `cmake --install` of a package | the declared folder is missing when the package is installed | build what fills it (the targets in `DEPENDS`), or fix the folder |
| `CMAKE_OBJCOPY is not set`, `CMAKE_STRIP is not set`, `CMAKE_OBJDUMP is not set` | `cmake --install` of a package | the toolchain has no binutils tool next to its compiler | install binutils for the target |
| `<executable> has no build id: the game's target must link with -Wl,--build-id=sha1` | `cmake --install` of a package | the game was not linked by `oly_add_game` in a distribution | build it with `-DOLY_DISTRIBUTION=ON` |
| `unknown plugin <plugin>` | `oly_add_game` | a name in `PLUGINS` has no `oly_add_plugin` before the game, or names a plugin this build leaves out (`inspector` in a web build, `inspector_imgui` without the native host) | fix the name, or turn the plugin on only in a build that has it |
| `plugin <name>: unknown plugin <dependency>` | `oly_add_plugin` | a name in the plugin's `PLUGINS` has no `oly_add_plugin` before it | add the dependency's folder to the build before the plugin |
| `plugin cycle: <a> -> <b> -> <a>` | `oly_add_game` | the plugins named depend on each other in a loop | remove one dependency of the loop |
| `plugin name <name> is reserved: game, app and oly` | `oly_add_plugin` | the plugin is named `game`, `app` or `oly` | rename the plugin |
| `plugin name <name> must match [a-z][a-z0-9_]*` | `oly_add_plugin` | the name has a capital, a `-` or a leading digit | rename the plugin |
| `plugin <name>: no src/*.cpp; an engine plugin defines oly::<name>::Plugin` | `oly_add_engine_plugin` | the engine plugin's folder has no `src/*.cpp` | add the source that defines `oly::<name>::Plugin` |
| `oly-schema not found at <path>: pass -DOLY_SCHEMA_TOOL=<path to oly-schema>` | `oly_add_game`, `oly_add_plugin` | a web build that fetches the engine has no `oly-schema` at that path | build with `oly build`, or pass `-DOLY_SCHEMA_TOOL=<path to oly-schema>` |
| `oly-schema not found at <path>: run './spur schema-tool' (or './spur ts') before configuring a web build` | `oly_add_game`, `oly_add_plugin` | a web configure of the engine checkout without `oly-schema` | run `./spur schema-tool` |
| `OLY_BUILD_NATIVE_HOST is for native builds, not for Emscripten` | engine options | `OLY_BUILD_NATIVE_HOST=ON` in an Emscripten configure | turn `OLY_BUILD_NATIVE_HOST` off for web builds |
| `OLY_BUILD_GAMES on a native build requires OLY_BUILD_NATIVE_HOST` | engine options | games on a native build without the native host | turn `OLY_BUILD_NATIVE_HOST` on |
| `OLY_SANITIZE and OLY_SANITIZE_THREAD exclude each other` | engine options | both sanitizer options are on | turn one off |
| `CMake <found> is older than the minimum <minimum> (toolchain.env)` | toolchain check | the CMake that configures is older than `toolchain.env` allows | install CMake `<minimum>` or newer |
| `GCC <found> is older than the minimum <minimum> (toolchain.env)`, `MinGW GCC <found> is older than the minimum <minimum> (toolchain.env)` | toolchain check | the compiler is older than `toolchain.env` allows | install GCC (or MinGW GCC) `<minimum>` or newer |
| `Ninja <found> is older than the minimum <minimum> (toolchain.env)` | toolchain check | the Ninja generator is older than `toolchain.env` allows | install Ninja `<minimum>` or newer |
| `Emscripten <found> is not the tested version <tested> (toolchain.env): install emsdk <tested>, or configure with -DOLY_ALLOW_UNTESTED_TOOLCHAIN=ON` | toolchain check | the Emscripten is not the one `toolchain.env` names | install emsdk `<tested>` |
| `untested Emscripten <found> is not the tested version <tested> (toolchain.env)` (a `CMake Warning`) | toolchain check | the same, configured with `-DOLY_ALLOW_UNTESTED_TOOLCHAIN=ON`; the build goes on | install emsdk `<tested>` to remove the warning |
| `<file> has no <key> (toolchain.env)` | toolchain check | the engine's `toolchain.env` lost a line | restore `toolchain.env` from the engine release |
| `Oly <version>: the prebuilt package is not used: <reason>` | `find_package(Oly)` | the package does not fit the compiler or the options. Through `FetchContent` it is a status line and the engine is built from source; with `REQUIRED` it stops | nothing, or remove the cause in [the table of reasons](cmake.md#the-prebuilt-engine) |
| `Oly has no plugin <name>` | `find_package(Oly COMPONENTS ...)` | a component that is not a plugin of the engine | fix the name ([Plugins](plugins/README.md)) |
| `the game already has an SDL3 target, and the prebuilt Oly brings its own: configure with -DOLY_USE_SYSTEM_SDL3=ON to build the engine against yours` | `find_package(Oly)` | the game found or fetched SDL3 before the engine | remove the game's SDL3, or configure with `-DOLY_USE_SYSTEM_SDL3=ON` |
| `the SDL3 of OLY_USE_SYSTEM_SDL3 was installed without its license, which a distribution ships: pass -DOLY_SDL3_LICENSE_FILE=<file>` | configure | a distribution against an SDL3 with no `share/licenses/SDL3/LICENSE.txt` | pass the path of SDL3's `LICENSE.txt` |
| `the engine package bundles its own SDL3: turn OLY_USE_SYSTEM_SDL3 or OLY_INSTALL off` | engine options | both options are on | turn one off |
| `oly.env has no OLY_VERSION` | the game's `CMakeLists.txt` | the game's `oly.env` has no `OLY_VERSION=` line | write `OLY_VERSION=<version>`, or run `./oly upgrade <version>` |

#### oly-schema

`oly-schema` reports the first error only, as `<file>.oly:<line>:<column>: <message>`, and writes no file. The rules are in [The `.oly` schema language](../../engine/schema/format/README.md#naming-rules-and-limits).

| Message | Cause | Fix |
|---|---|---|
| `cannot read <file>` | the `SCHEMA` path names no readable file | fix the path |
| `unexpected character '<character>'` | a character the language does not have | delete it |
| `expected a declaration, found <token>`, `<expected>, found <token>`, `expected "," or "}" after field <name>, found <token>` (also `after state`, `after value`) | the line does not follow the grammar | fix the syntax at that column |
| `unknown declaration "<keyword>"; use component, tag, event, action, machine, struct, enum, resource or asset` | a misspelt keyword | use one of the keywords listed |
| `action <name>: unknown kind "<kind>"; use button, axis2d or pointer` | an action of another kind | use `button`, `axis2d` or `pointer` |
| `invalid type name "<name>": use PascalCase ([A-Z][A-Za-z0-9]*)` | a component, tag, event, struct, enum, resource or asset name that is not `PascalCase` | rename it in `PascalCase` |
| `invalid field "<name>" in <Type>: use camelCase ([a-z][A-Za-z0-9]*) and avoid C++ reserved words` (also `invalid enum value`, and `invalid <kind> "<name>": ...` for an action, a machine or a state) | the name is not `camelCase`, or is a C++ keyword | rename it in `camelCase` |
| `"Plugin" is reserved: a namespace holds its plugin's class` | a type named `Plugin` | rename the type |
| `component <Name> has no fields: use tag <Name>` | a component with no field | declare it as a `tag` |
| `<kind> <Name> has no fields: <a kind> needs at least one field` | an event, a struct or a resource with no field | add a field |
| `enum <Name> has no value: an enum needs at least one`, `machine <name> has no state: a machine needs at least one` | an empty enum or machine | add a value or a state |
| `machine <name> has <n> states; the maximum is 32` | more than 32 states in one machine | split the machine |
| `repeated name "<name>"` | one file declares the name twice, in any kinds, or a machine whose type name (its name with the first letter in upper case) is taken | rename one declaration |
| `repeated field "<field>" in <Type>`, `repeated value "<value>" in enum <Enum>` | a field or an enum value declared twice | rename one |
| `enum value "<value>" in <Enum> repeats a name of the file` | an enum value is also the name of a declaration | rename the value |
| `unknown type "<name>" for field <field> in <Type>; use a scalar (f32, f64, i8, u8, i16, u16, i32, u32, i64, u64, entity), or a struct or enum declared above` | the field's type is not declared | fix the type name |
| `<name> is declared after field <field> in <Type>: declare it first` | the field names a struct, an enum or (in a handle) an asset declared below it | move the struct or enum above its use ([Declared before use](../../engine/schema/format/README.md#declared-before-use)) |
| `<kind> <Name> cannot contain itself` | a struct holds a field of its own type | remove the field |
| `<name> is a <kind>; a field takes a scalar, a struct or an enum` | the field's type is a component, tag, event, resource, action or machine | use a struct instead |
| `field <field> in <Type>: an array element is a scalar, a struct, an enum or a handle, not an array` | an array of arrays | wrap the inner array in a struct |
| `array length "<text>" of field <field> in <Type>: use an integer from 1 to 65535` | an array length outside the range | use a length from 1 to 65535 |
| `<kind> <Name> is larger than 2147483647 bytes` | the type's size is too large | shrink its arrays |
| `field <field> in <Type> names namespace <namespace>, which this file cannot see` | the field names a plugin the file does not depend on ([Namespaces and qualified names](../../engine/schema/format/README.md#namespaces-and-qualified-names)) | add that plugin to `PLUGINS` |
| `<namespace> has no struct or enum <name>` | the namespace does not declare the type | fix the name |
| `the handle names <name>, which is not an asset` | `handle<...>` names a type of the file that is not an `asset` | declare `asset <name>`, or name an asset |
| `unknown asset "<name>" for the handle of field <field> in <Type>; declare it with asset <name> above` | `handle<...>` names nothing the file declares | declare the asset above the field |
| `<namespace> has no asset <name>` | `handle<namespace::name>` names something the namespace does not declare as an asset | fix the name |
| `<name> is an asset; a field takes handle<<name>>` | a field's type is an asset itself | write `handle<<name>>` |
| `"<first>" and "<second>" share the stable id 0x<id>`, `"<name>" has the stable id 0, which means no id` | two qualified names hash to one 64-bit id, or one hashes to 0 | rename one declaration |

#### Compile errors

These come from a `static_assert` in a public header: the compiler shows the text inside its error. They have no TypeScript form unless the column says otherwise.

| Message | Origin | In TypeScript | Cause | Fix |
|---|---|---|---|---|
| `tag in Query<Ts...> is not allowed; use With<Tag>/Without<Tag> (R-QY-2)` | `ecs` `Query` | `query type=<Type>: a tag cannot go in read or write; use with/without` | a tag in the query's component list | move it to `With<Tag>` |
| `Query<Ts...> accepts only T or const T` | `ecs` `Query` | none | a reference or `volatile` type in the query | write `T` or `const T` |
| `get<Tag> is not allowed`, `tryGet<Tag> is not allowed` | `ecs` `World` | none | `get` or `tryGet` of a tag | use `has` |
| `spawn<Ts...>: repeated types` | `ecs` `World` | `spawn type=<Type>: type repeated in types` | one type twice in `spawn` | list each type once |
| `imply<T, T>: a component cannot imply itself`, `imply<T, Implied>: Implied must be nothrow default constructible` | `ecs` `World` | none | `imply` of a type by itself, or of a type without a `noexcept` default constructor | imply another type |
| `component requires a noexcept move constructor (R-TI-3)`, `component requires alignof <= 64 (R-TI-3)` | `ecs` | none | a hand-written component type | declare the component in the `.oly` |
| `Lookup<Tag> is not allowed; use Lookup<const Tag>, which gives has only` | `app` | none | a `Lookup` of a tag without `const` | write `Lookup<const Tag>` |
| `addSystem: this parameter type is not a system parameter (Query, Lookup, Res, Commands, Events, Tasks, const StepInfo&, const SystemInfo&, ecs::World&)` | `app` | none | a system parameter of another type | use one of the types listed |
| `addSystem: a system takes at most 16 parameters` | `app` | none | a system with more than 16 parameters | split the system |
| `Events<E>: the event must be trivially copyable`, `BlockContext::emit: the event must be trivially copyable`, `declareEvent: the event must be trivially copyable`, `declareEvent: event alignment larger than the queue's` | `app` | none | an event type that is not a schema event | declare the event in the `.oly` |
| `eachParallel: the Output must be trivially copyable` | `app` | none | the `Output` of `eachParallel` or `eachBlockParallel` is not trivially copyable | use a plain struct as `Output` |
| `TaskPayload: the payload must be trivially copyable`, `TaskPayload: payload larger than 32 bytes`, `TaskPayload: payload alignment larger than 8` | `app` | none | a task payload outside the limits | pass a smaller plain struct, or an entity |
| `installPlugin: the plugin must derive from oly::app::Plugin`, `installPlugin: the plugin must be default constructible` | `app` | none | `installPlugin<P>` with a type that is not a plugin | derive `P` from `oly::app::Plugin` |
| `addPhase: the schedule is FixedStep, Frame or Rebuild` | `app` | none | `addPhase` with another schedule tag | pass `FixedStep{}`, `Frame{}` or `Rebuild{}` |
| `runGame: the game must derive from oly::native_host::Game`, `runGame: the game must be default constructible` | native host | none | `runGame<G>` with a `G` that is not a game | derive `G` from `oly::native_host::Game` with a default constructor |

### At run time

In a build with asserts on, a contract violation stops the process on `OLY_ASSERT`, which writes `OLY_ASSERT failed: <condition> | <message> (<file>:<line>)` to stderr and aborts. A game's own `OLY_ASSERT(condition, format, arguments...)` takes a `std::format` format string, checked at compile time, and formats it only when the condition fails. `oly build`, `oly test` and `oly run` build in `Debug`, with asserts on. `oly build --release` builds in `Release`: the contract is not checked and a violation is undefined behaviour, except the problems that the checks of [the first frame](contract/loop.md#the-first-frame) find, which fail in every build. A role with several providers and no choice, or with a choice nobody provided, is not one of them: with asserts off it resolves to null. The engine's presets are in [Commands](contributor/commands.md).

The table gives the `<message>` part.

#### `ecs`

| Message | Origin | In TypeScript | Cause | Fix |
|---|---|---|---|---|
| `get e=<index>:<generation> type=<Type>`, `getById e=<index>:<generation> type=<Type>` | `World::get`, `Lookup::get` | `<operation> e=<index>:<generation> type=<Type>: dead entity`, `...: entity does not have the component` | `get` on a dead entity or on one without the component | check `isAlive` and `has`, or use `tryGet` |
| `add e=<index>:<generation> type=<Type>`, `remove e=<index>:<generation> type=<Type>`, `destroy e=<index>:<generation> during iteration=<n>`, `spawn during iteration=<n>` | `World` | `<operation> e=... type=...: dead entity`, `...: structural change during eachBlock` | a change to a dead entity, or a direct structural change inside a query loop or an observer | record the change with `Commands` (in an observer, `ObserverContext::commands()`) |
| `command after destroy e=<index>:<generation>` | `CommandBuffer` | none | an `add` or a `remove` recorded for an entity after its `destroy`, in the same flush; a repeated `destroy` is ignored | record no `add` or `remove` for an entity after destroying it |
| `remove e=<index>:<generation> type=<Type> implied by <Type>` | `World` | none | removing an implied component while its implier stays | remove the implying component |
| `onAdd type=<Type> during iteration=<n>`, `onRemove type=<Type> during iteration=<n>`, `observeById type=<Type> during iteration=<n>`, `removeObserver id=<id> during iteration=<n>` | `World` | none | an observer registered or removed inside a query loop or another observer | register observers at start-up |
| `removeObserver id=<id>: unknown or already removed` | `World` | none | the `ObserverId` was removed before, or does not come from this `World` | remove each id once |
| `observeById: unknown component id=<id>` | `World` | none | a `ComponentId` that was never registered | take the id from `componentId<T>()` |
| `imply type=<Type> during iteration=<n>`, `imply type=<Type> after an archetype contains it` | `World` | none | `imply` inside a query loop or an observer, or after an entity already has `T` | call `imply` at start-up, before spawning |
| `insertResource type=<Type> already inserted` | `World` | none | a second `insertResource` of one type | insert each resource once; change the existing one with `resource<T>()` |
| `resource type=<Type> not inserted` | `World::resource` | none | the resource was never inserted | insert it first, or use `tryResource` |
| `single: <Query type> with <n> rows; expected 1`, `trySingle: <Query type> with <n> rows; expected 0 or 1` | `Query` | `single: query with <n> rows; expected 1`, `trySingle: query with <n> rows; expected 0 or 1` | `single` found 0 or several rows, `trySingle` found several | use `trySingle` where 0 is valid |
| `eachBlock: <Query type> has a Changed filter, which only each and eachIn honor` (also `eachBlockIn`, `single`, `trySingle`) | `Query` | none | a span or single-row call on a query with `Changed<T>` | iterate it with `each`, or drop the `Changed` |
| `get e=<index>:<generation> type=<Type> tick=<tick> above the change tick=<tick>` (also `tryGet`), `<operation>: <Query type> ticks.current=<tick> above the change tick=<tick>` | `World::get`, `World::tryGet`, `Query` | none | a tick that the `World` has not reached yet | mark with a tick from `changeTick()` or `advanceChangeTick` |
| `changeTickOf e=<index>:<generation> type=<Type>` | `World::changeTickOf`, `Lookup::changed` | none | a dead entity or one without the component | check `has` first |

#### `app`: registration and the schedule

The schedule is built at the first `frame` call. Each problem it finds is one line that starts with `frame: `, and all of them are in one message: an `OLY_ASSERT` with asserts on, a `std::runtime_error` from every `frame` call with asserts off.

| Message | Origin | In TypeScript | Cause | Fix |
|---|---|---|---|---|
| `addSystem: system "<name>" registered during frame`, `on: handler "<name>" registered during frame`, `declareEvent: event "<name>" declared during frame`, `declareMachine: machine "<name>" declared during frame`, `onEnter: hook "<name>" registered during frame` (also `onExit`) | `Engine` | `<operation> system=<name>: registration during frame` (`handler=<name>`, `hook=<name>`) | the call ran inside a system, handler, hook or task | register at start-up |
| `setSystemStates: state restriction during frame`, `setHandlerStates: state restriction during frame` | `Engine` | `inState <subject>: state restriction during frame` | `inState` inside a frame | restrict at start-up |
| `<operation>: "<name>" registered after the first frame` (`addSystem`, `addPhase`, `phase`, `set`, `inSet`, `orderSystems`), `declareMachine: machine "<name>" declared after the first frame`, `bindSubMachine: binding after the first frame` | `Engine` | `<operation> system=<name>: registration after the first frame`, `bindSubMachine machine=<name>: binding after the first frame` | the call ran after the first `frame` | register before the first `frame` |
| `before/after: system=<id> out of range (<n> systems)` | `SystemBuilder`, `olyEngineOrderSystemByName` | none | a `systemId` that no `olyEngineAdd...System` call of this engine returned | pass the id the call returned |
| `olyEngineOrderSystemByName system=<id>: null otherSystem` | `olyEngineOrderSystemByName` | none | a `NULL` name | pass the name of the other system |
| `addSystem: system "<name>" already registered` | `Engine` | none | two systems of one `Engine` share a name | give each system its own name |
| `declareEvent: event "<name>" already declared`, `declareMachine: machine "<name>" already declared`, `declare: action "<name>" already declared in this Engine` | `Engine`, `ActionMap` | none | a schema declaration made by hand after `setUpGame` | declare nothing by hand |
| `declareSchema: the Engine already declares events, actions or machines` | `setUpGame` (generated) | none | `setUpGame` called twice, or after a declaration by hand | call `setUpGame` once, first |
| `declareReflection: the reflection table is already declared`, `declareReflection: declared after the first frame call` | `Engine` | none | `declareReflection` called by hand on an `Engine` that `setUpGame` set up, or after `frame` | do not call `declareReflection` |
| `installPlugin: plugin "<Type>" installed after the first frame call` | `Engine` | none | `installPlugin` after `frame` | turn the plugin on with `PLUGINS` |
| `installPlugin: plugin "<Type>" already installed` | `Engine` | none | the plugin installed by hand and by `setUpGame`, or twice | install it once |
| `setUpGame: config set for plugin "<Type>", which the game does not turn on` | `setUpGame` (generated), `PluginConfigs::checkAllTaken` | none | `PluginConfigs::set<P>` or `Game::configurePlugins` for a plugin the game does not turn on | add the plugin to `PLUGINS`, or remove the `set` |
| `profiler::Plugin::start: Config::frames must be at least 1` | `profiler` | none | `Config::frames` is 0 | set `frames` to 1 or more |
| `plugin: plugin "<Type>" not installed` | `Engine::plugin` | none | the game does not turn the plugin on, or `setUpGame` has not run | add the plugin to `PLUGINS` and call `setUpGame` first |
| `addPhase: phase "<name>" already declared`, `phaseId: phase "<name>" not declared` | `Engine` | none | a phase declared twice, or asked for before `addPhase` | declare each phase once with `addPhase` |
| `<operation>: type "<Type>" is used as both a phase and a set` (`set`, `inSet`, `addSystem`), `frame: "<Type>" is both a phase and a set` | `Engine` | none | one type used as a phase and as a system set | use two types |
| `setWhilePaused: frame system "<name>" cannot be whilePaused` (also `rebuild system`) | `Engine` | `whilePaused system=<name>: not valid for a system in the render phase` (also `the rebuild phase`) | `whilePaused` on a system of a `Frame` or `Rebuild` phase | keep the system out of `whilePaused` |
| `frame: system "<name>" of phase "<P>" of the frame cannot be whilePaused` (also `of the rebuild`) | `Engine` | none | the same, when `addPhase` declared the phase after the `whilePaused` call | keep the system out of `whilePaused` |
| `frame: cycle of system constraints in phase "<P>": <a> -> <b> -> <a>` | `Engine` | none | the constraints of a phase's systems form a loop; the script systems of a phase of a TypeScript game are also ordered by registration, so the loop may include an edge no `before`/`after` wrote | remove one `before`/`after` of the loop, and register script systems in the order they run |
| `frame: cycle of phase constraints: <A> -> <B> -> <A>` | `Engine` | none | the constraints between phases form a loop | remove one `before`/`after` of the loop |
| `frame: phases "<A>" and "<B>" of the fixed step have no order between them` (also `of the frame`, `of the rebuild`) | `Engine` | none | two phases of one schedule have no path of constraints between them | add `before` or `after` to one of them |
| `frame: phases "<A>" and "<B>" are in different schedules` | `Engine` | none | a constraint joins phases of two schedules | order phases only inside one schedule |
| `frame: phase constraint names "<Q>", which is not declared`, `frame: system "<name>" is in phase "<P>", which is not declared` | `Engine` | none | a constraint or a system names a phase no `addPhase` declared | declare the phase, or turn on the plugin that declares it |
| `frame: constraint names set "<S>", which has no member`, `frame: constraint names system "<name>", which is not registered`, `frame: constraint names a function that is never registered` | `Engine` | none | a `before`/`after` names nothing registered | fix the name, or register what it names |
| `frame: system "<a>" (phase "<X>") must run before "<b>" (phase "<Y>"), but phase "<Y>" runs before "<X>"` | `Engine` | none | a constraint between systems of two phases contradicts the order of the phases | delete the constraint, or move one system |
| `frame: systems "<a>" and "<b>" of phase "<P>" have no order and both access component "<Type>" (<a> writes, <b> reads)` (also `resource "<Type>"`, and `reads`/`writes` per side) | `Engine` | none | two systems of one phase access the same component or resource, at least one writes, and no constraint orders them | add `before`/`after` between them, move one to another phase, or restrict both to states of one machine that do not overlap |
| `frame: systems "<a>" and "<b>" of phase "<P>" have no order and "<a>" is exclusive` | `Engine` | none | a system that takes `ecs::World&` shares its phase with a system it has no constraint with | add `before`/`after` between them, move one to another phase, or restrict both to states of one machine that do not overlap |
| `frame: systems "<a>" and "<b>" of phase "<P>" have no order and ...; a state restriction changed, so both may run in one state` (one line per conflict) | `Engine` | none | a restriction changed after the first `frame`, and two systems with no order that only their states kept apart may now run in one state; every `frame` fails until it is corrected | restrict both to states that do not overlap again |
| `frame: system "<name>" needs resource "<Type>", which is not inserted` | `Engine` | none | a `Res<T>` parameter names a resource nobody inserted | insert the resource before the first `frame` |
| `frame: system "<name>" needs frame resource "<Type>", which is not inserted` | `Engine` | none | a `FrameRes<T>` parameter names a frame resource nobody inserted | call `insertFrameResource` before the first `frame` |
| `frame: system "<name>" of phase "<P>" of the frame takes "<parameter>", which reaches the World; a render phase takes snapshots, frame resources, StepInfo and LateActions` (for `ExtractInto<T>`: `..., which only an extraction phase may write`) | `Engine` | none | a render system takes `Query`, `Lookup`, `Res`, `Commands`, `Events`, `Tasks`, `StateRequest`, an `ecs::World&` or `ExtractInto<T>` | read the value in an `Extract` system, copy it into a snapshot and read the snapshot in the render phase |
| `frame: system "<name>" of phase "<P>" of the fixed step takes "<parameter>", which only extraction and render phases may take` (also `of the rebuild`) | `Engine` | none | a fixed-step or rebuild system takes a `FrameRes` | move the system to an extraction or render phase, or keep the value in the `World` |
| `insertFrameResource: frame resource "<Type>" already inserted` (also `frameResource: ... not inserted`) | `Engine` | none | a second insert of a type, or a read of one never inserted | insert each type once, before reading it |
| `frameService: role "<Role>" has several providers (<names>) and the game chose none`, `frameService: role "<Role>" has no provider "<name>" to use as the choice` | `Engine` | none | a frame role with several providers and no `chooseFrameService`, or a choice no one provided | call `chooseFrameService<Role>` with the name of a provider |
| `provideFrameService: role "<Role>" already provided by "<provider>"` | `Engine` | none | a provider name used twice for one role | give each provider of a role its own name |
| `provideFrameService: role "<Role>" provider "<provider>" provided after the role was resolved`, `chooseFrameService: ... chosen after the role was resolved` | `Engine` | none | the call came after the first `frameService<Role>()` or `frame` | provide and choose before the role resolves |
| `frameService: cycle between role "<A>" and role "<B>": a factory of "<B>" asked for the role that is resolving` | `Engine` | none | two factories ask for each other's role | make one of the factories not ask for the other role |
| `frame: system "<name>" emits event "<Type>", which is not declared` | `Engine` | none | an `Events<T>` parameter names an event that is not in the schema | declare the event in the `.oly` |
| `frame: machine "<name>" is bound under two parents, "<first>" and "<second>"`, `frame: machines bound in a cycle: <names>` | `Engine` | none | `bindSubMachine` gave a machine two parents, or bound machines in a loop | bind each machine under one parent |
| `Engine: fixedHz=<value> must be positive`, `Engine: maxStepsPerFrame must be positive`, `Engine: maxEventRounds must be positive` | `Engine` | `createEngine fixedHz=<value>: must be a positive number`, `createEngine maxStepsPerFrame=<value>: must be a positive integer`, `createEngine maxEventRounds=<value>: must be a positive integer` | an `EngineConfig` field is zero or negative | pass positive values |
| `JobPool: threadCount=<n> needs threads, which this web build lacks` | `core` | none: the TypeScript client creates its `Engine` with one thread | `threadCount` above 1 in a WASM build | pass `threadCount` 0 or 1 on the web |
| `setTimingEnabled: called during frame` | `Engine` | none | the call ran inside a system, handler, hook or task | switch timing between frames |

#### `app`: frames, events, states and tasks

| Message | Origin | In TypeScript | Cause | Fix |
|---|---|---|---|---|
| `frame: time <now> less than the previous <previous>` | `Engine::frame` | `frame: time=<now> less than the previous frame's (<previous>)` | the time passed to `frame` went backwards | pass a monotonic clock |
| `on: handler "<name>" for event "<Type>" not declared`, `emit: event "<Type>" not declared` | `Engine`, contexts, `BlockContext` | none | the event is not in the schema, or `setUpGame` has not run | declare the event in the `.oly` and call `setUpGame` first |
| `events: type "<Type>" is not the event type of handler "<name>"` | `HandlerContext::events` | none | `events<T>()` with another type than the handler's event | read the handler's own event type |
| `dispatchEvents: limit of <n> event rounds exceeded; pending: <events>` | `Engine` | none | handlers emit events in a chain longer than `maxEventRounds` ([Events](contract/events.md)) | break the chain, or raise `maxEventRounds` |
| `<operation>: machine "<name>" is not declared in this Engine` | `Engine`, contexts, `Scheduler` | `machine=<qualified name>: machine does not belong to this runtime` | a machine that no `.oly` of the game or of a plugin it turns on declares | declare the machine in a `.oly` the game builds |
| `<operation>: machine id 0 is unresolved (a handle read before its initialization)` (also `action id 0`) | `Engine`, `ActionMap` | none | a generated handle read by a namespace-scope initializer of another file | read the handle in `install`, `onStart` or a system |
| `scopeTo: machine "<name>" is not active`, `scopeTo e=<index>:<generation> machine="<name>": the machine is not active` | `DirectContext`, `Scheduler`, `Commands` | `scopeTo machine=<qualified name>: machine is not active` | `scopeTo` a machine that is in no state, such as a sub-machine whose parent is outside the bound state | scope to a machine that is active |
| `request: state "<state>" is of machine "<machine>", not of the machine "<expected>" of this StateRequest` | `StateRequest<M>` | none | a state of another machine passed to `request` | request a state of `M` |
| `schedule: delay=<value> negative or not finite`, `schedule: interval=<value> negative or not finite`, `every: interval=<value> must be positive and finite` | `Scheduler` | `after: delay=<value> negative or not finite`, `every: interval=<value> must be positive and finite` | a negative, infinite or `NaN` time, or an `every` interval of 0 | pass a finite time; a positive interval |
| `payload: type "<Type>" differs from the scheduled "<Type>"` | `TaskContext::payload` | none | `payload<P>()` with another type than the one scheduled | read the payload with its scheduled type |

#### `app`: parallel queries

The access conflicts between systems are in [registration and the schedule](#app-registration-and-the-schedule). The rules of a parallel loop: [Parallel systems](contract/parallel.md).

| Message | Origin | In TypeScript | Cause | Fix |
|---|---|---|---|---|
| `eachParallel/eachBlockParallel: nested inside a parallel loop of the same system (query <Query type>); a block cannot start a parallel loop` | `Query::eachParallel`, `Query::eachBlockParallel` | none | a parallel loop started from inside a block of another parallel loop of the same system | run the inner loop after the outer one returns |
| `<operation> e=<index>:<generation> type=<Type>: the running parallel loop writes this component; its blocks read it only through the reference or span they receive` | `Lookup::get`, `Lookup::tryGet`, `Lookup::changed` | none | a callback of `eachParallel` or `eachBlockParallel` reads, through a `Lookup`, a component its loop iterates without `const` | use the reference or span of the callback for its own row; to read a neighbour, copy the component before the loop ([Read a neighbour](../how-to/run-systems-in-parallel.md#5-read-a-neighbour)) |
| `<operation>: <Query type> type=<Type>: the running parallel loop writes this component; its blocks read it only through the reference or span they receive` | `Query::each`, `eachBlock`, `single`, `trySingle` | none | the same read through another `Query` of the system, which iterates the component or filters by its `Changed` | the same |
| `eachParallel: the Query does not come from a system parameter`, `eachBlockParallel: the Query does not come from a system parameter` | `Query` | none | a parallel loop on a query that is not a system parameter | take the query as a system parameter |

#### `app`: save and restore

| Message | Origin | In TypeScript | Cause | Fix |
|---|---|---|---|---|
| `save: called inside a frame` | `Engine::save` | `save: called inside a frame; save between frames` | `save` inside a system, handler, hook or task | save between two `frame` calls |
| `save: no reflection table declared; setUpGame declares it, or call declareReflection`, `restore: no reflection table declared; setUpGame declares it, or call declareReflection` | `Engine` | none | `save` or `restore` before `setUpGame` | call `setUpGame` first |
| `save: events pending: <types>`, `save: <n> scheduled tasks pending; tasks are not saved`, `save: machine "<machine>" has a state request pending` | `Engine::save` | none (the same assert stops the WASM) | an event, a task or a state request has not run | save when nothing is pending |
| `save: type=<Type> has no stable id: only schema types are saved`, `save: type=<Type> is not in the reflection table` | `Engine::save` | none | a component or resource that is not a schema type | declare it in the `.oly` |
| `save: the resource "<name>" is not in the World`, `restore: the resource "<name>" is not in the World` | `Engine::save`, `Engine::restore` | none | a resource given to `saveResource` was never inserted | insert the resource where you call `saveResource` |
| `save: the resource "<name>" wrote <n> bytes, more than the 4294967295 a save holds for one` | `Engine::save` | none | the `write` given to `saveResource` made too many bytes | save less, or split the resource in two |
| `saveResource: "<name>" registered after the first frame call`, `saveResource: "<name>" registered after restore` | `Engine::saveResource` | none | `saveResource`, or the plugin that calls it, comes after `frame` or `restore`, so the save could not give the resource back | call it in the plugin's `install`, and install every plugin before `restore` |
| `saveResource: "<name>": type <Type> is already saved as "<name>"`, `saveResource: "<name>": the name is already registered`, `saveResource: "<name>" names a schema type` | `Engine::saveResource`, `Engine::declareReflection` | none | the type or the name is already in use | register each type once, under its own `<plugin>::<Type>` name |
| `restore: called after the first frame call` | `Engine::restore` | `restore: called after the first frame; restore before the first frame` | `restore` after `frame` | restore into a new `World` and `Engine` before the first `frame` |
| `restore: the Engine was already restored`, `restore: the World already held an entity` | `Engine::restore` | none | a second `restore`, or a `World` that spawned an entity | restore once, into a `World` that never held an entity |

A save the build cannot read is not an assert. `restore` returns it in `LoadReport::refusal` (TypeScript: `LoadReport.refusal`, the same text) and changes nothing ([Save and restore](contract/save-and-restore.md)).

| Refusal | Cause | Fix |
|---|---|---|
| `not a save: the magic is wrong` | the bytes are not a save | pass the bytes `save` returned |
| `the save is format version <n> and this build reads versions <n> to <n>` | the save comes from an engine with another save format | load it with an engine of that format |
| `the save is truncated: it ends inside <part>` (`the header`, `the type table`, `the allocator`, `the engine part`, `the assets`, `the resources`, `the C++ resources`, `the archetypes`), `the save has <n> bytes after its last section` | the bytes were cut or appended to | store and read the save whole |
| `the clock of the save is not valid` | the bytes of the clock are damaged | load another save |
| `the type <Type> is a <kind> in the save and a <kind> in this build` | a component became a tag, a resource or the reverse | keep the kind, or start without the save |
| `the field <Type>.<field> changed its type, which a load does not convert` | a field kept its name and changed its scalar type, array length, struct or the asset type of its handle | give the field a new name |
| `the field <Type>.<field> names a type that this build or the save does not describe` | a struct or enum field whose type is gone | keep the type in the `.oly` |
| `the component <Type> is not trivially copyable in this build`, `the component <Type> does not have the size of its schema type in this build`, `the resource <Type> cannot be loaded from bytes in this build` | the C++ type registered under the schema name is not the generated one | use the generated type |
| `the saved state <state> of the machine <machine> no longer exists` | a state was renamed or removed from the `.oly` | keep the state, or start without the save |
| `the saved machine <machine> is bound under a state that its parent machine is not in` | the sub-machine bindings changed since the save | restore the binding, or start without the save |
| `the field <Type>.<field> holds the handle <slot>:<generation>, which is not an index into the <n> assets of the save`, `the field <Type>.<field> holds a handle to the saved asset <path>, which is of another asset type`, `the save names the asset <path> twice` | the handles or the assets of the save are damaged | load another save |
| `the save names the asset path <path>, which leaves the asset root` | a saved path is absolute or has a `..` component | load another save |
| `the C++ resource <name> of the save cannot be read: <error>` | the `read` given to `saveResource` refused the saved bytes | load another save, or make `read` accept the bytes older builds wrote |
| any other text | the save is damaged | load another save |

#### `input`

| Message | Origin | In TypeScript | Cause | Fix |
|---|---|---|---|---|
| `<operation>: action "<name>" has kind <n>, expected <n>` (0 button, 1 axis2d, 2 pointer) | `ActionMap` | `<operation> action=<name>: action of kind <kind>, expected <kind>` | an action read or bound with the method of another kind | use the method of the action's kind |
| `<operation>: action "<name>" is not declared in this Engine` | `ActionMap` | `action=<qualified name>: action does not belong to this runtime` | an action that no `.oly` of the game or of a plugin it turns on declares | declare the action in a `.oly` the game builds |
| `bind: invalid usage 0 (action '<name>')`, `buttonDown: invalid usage 0`, `buttonUp: invalid usage 0` | `ActionMap` | `<operation> button=<name>: button outside the W3C table` | a button with usage `0` | use the `oly::input::Key` and `MouseButton` values |
| `pointerMove: non-finite value (x=<x>, y=<y>)` | `ActionMap` | `pointerMove x=<x> y=<y>: non-finite value` | `NaN` or an infinite pointer position | pass finite coordinates |

#### Plugins

| Message | Origin | In TypeScript | Cause | Fix |
|---|---|---|---|---|
| `add e=<index>:<generation> type=<Type>: parent e=<index>:<generation> is dead`, `add e=<index>:<generation> type=<Type>: an entity cannot be its own parent`, `add e=<index>:<generation> type=<Type>: parent e=<index>:<generation> is a descendant of the entity` | `essentials2d`, `essentials3d` | the same text: the plugin runs in the WASM | a `Parent` that names a dead entity, the entity itself or one of its descendants ([Transforms](../explanation/transforms.md)) | parent to a live entity outside the entity's subtree |
| `install type=<Type>: the World already had it installed; essentials installs once per World` | `essentials2d`, `essentials3d` | none | `essentials` installed on a `World` that already had it, by this or an earlier `Engine` | create a new `World` for each `Engine` |
| `setFrameReceiver: a receiver is already set` | `sdl_renderer::Device`, `render2d::Device` | none | a second [frame receiver](cpp/engine-and-systems.md#framereceiver) set while one is set | pass `nullptr` first, or set one receiver |

#### `camera2d`

| Message | Origin | In TypeScript | Cause | Fix |
|---|---|---|---|---|
| `screenToWorld: Viewport <w>x<h> is not above 0`, `worldToScreen: ...`, `visibleArea: ...` | `screenToWorld`, `worldToScreen`, `visibleArea` | none | the game did not write the `Viewport` | write the logical size of the window to the resource `Viewport` |
| `advanceCamera: SimulationSettings minimumZoom=<value> maximumZoom=<value> is not a zoom range above 0` | `advanceCamera` | none | `minimumZoom` not above 0, or `maximumZoom` under it | pass `0 < minimumZoom <= maximumZoom` |
| `insideBounds: CameraBounds minX=<value> minY=<value> maxX=<value> maxY=<value> are inverted` | `insideBounds`, `advanceCamera`, `frameCamera` | none | a minimum above its maximum | pass minimums not above the maximums |
| `insideBounds: CameraBounds are finite and Viewport <w>x<h> is not above 0` | `insideBounds`, `advanceCamera`, `frameCamera` | none | finite bounds and no `Viewport` | write the logical size of the window to the resource `Viewport` |
| `trySingle` of `ecs::With<CameraTarget>` and `WorldTransform` matches more than one entity | `moveCamera`, `frameCamera`, `extractCamera` | none | two entities with `CameraTarget` | leave the tag on one entity |

#### `math`

| Message | Origin | In TypeScript | Cause | Fix |
|---|---|---|---|---|
| `smoothstep: low and high are both <value>` | `smoothstep` | none | `low == high` | pass two different edges |
| `approach: rate=<value> is negative`, `approach: deltaTime=<value> is negative` | `approach` | none | a negative argument | pass values of 0 or more |
| `turnTowards: maxTurn=<value> is negative` | `turnTowards` | none | a negative `maxTurn` | pass 0 or more |
| `normalize: math::Vector2 has length 0` | `normalize` | none | the zero vector has no direction | use `normalizeOr` |
| `normalize: math::Vector3 has length 0` | `normalize` | none | the zero vector has no direction | test the length before the call |
| `moveTowards: maxDistance=<value> is negative` | `moveTowards` | none | a negative `maxDistance` | pass 0 or more |
| `wrap: low=<value> is not under high=<value>` | `wrap` | none | an empty range | pass `low` under `high` |
| `fraction: low and high are both <value>` | `fraction` | none | `low == high` | pass two different edges |
| `remap: fromLow and fromHigh are both <value>` | `remap` | none | `fromLow == fromHigh` | pass two different edges |
| `interceptTime: projectileSpeed=<value> is not above 0` | `interceptTime` | none | a projectile that does not move | pass a speed above 0 |
| `springStep: frequency=<value> is not above 0` | `springStep` | none | a spring that does not move | pass a frequency above 0 |
| `springStep: damping=<value> is outside 0..1` | `springStep` | none | a `damping` under 0 or above 1 | pass 0 to 1 |
| `springStep: deltaTime=<value> is negative` | `springStep` | none | a negative `deltaTime` | pass 0 or more |
| `below: count is 0` | `below` | none | there is no integer under 0 | pass a `count` of 1 or more |

#### `crowd2d`

| Message | Origin | In TypeScript | Cause | Fix |
|---|---|---|---|---|
| `PointGrid: cellSize=<value> is not finite and above 0` | `PointGrid` | none | a cell with no size | pass about the usual search radius |
| `PointGrid::add: (<x>, <y>) is not finite or is more than 2^30 cells from the origin` | `PointGrid::add` | none | a `NaN`, an infinite or a runaway position | keep the positions finite, or leave out the agent |
| `PointGrid::forEachWithin: center (<x>, <y>) is not finite or is more than 2^30 cells from the origin` | `PointGrid::forEachWithin` | none | a `NaN`, an infinite or a runaway center | pass a finite center near the points |
| `PointGrid::forEachWithin: radius=<value> is not finite and at least 0` | `PointGrid::forEachWithin` | none | a negative, `NaN` or infinite radius | pass 0 or more |
| `PointGrid::forEachWithin: no build after the last add or clear` | `PointGrid::forEachWithin` | none | the grid changed and was not built | call `build` after the last `add` |
| `separation: reach=<value> is not above 0` | `separation` | none | a `reach` of 0, negative or `NaN` | pass the distance where the push ends |
| `Flock: separationReach=<value> is not above 0` | `Flock` | none | a `separationReach` of 0, negative or `NaN` | pass the distance where the push ends |

#### `canvas2d`

| Message | Origin | In TypeScript | Cause | Fix |
|---|---|---|---|---|
| `polygon: <count> points, fewer than 3` | `Canvas::polygon` | none | a shape with no area | pass 3 points or more |
| `polygon: <count> colors for <count> points` | `Canvas::polygon` | none | one color per point is required | pass as many colors as points, or one color |
| `ellipse: <count> segments, fewer than 3` | `Canvas::ellipse` | none | fewer than 3 segments make no area | pass 3 or more |

#### `text2d`

A `.ttf` path that does not load fails its asset with one of the messages of [The font asset](plugins/text2d.md#the-font-asset).

| Message | Origin | In TypeScript | Cause | Fix |
|---|---|---|---|---|
| `measure: size=<value> is not a finite size above 0` | `measure` | none | a `TextStyle::size` of 0 or less, infinite or `NaN` | pass a finite size above 0, or none |
| `write: size=<value> is not a finite size above 0` | `Writer::write` | none | a `TextStyle::size` of 0 or less, infinite or `NaN` | pass a finite size above 0, or none |

#### `sdl_renderer`

`Device::present` stops with `std::runtime_error`, `SDL read pixels: <SDL error>`, when it cannot read the frame for a [frame receiver](cpp/engine-and-systems.md#framereceiver).

#### `recorder`

While the game records, `frame` stops with `std::runtime_error`, and `Plugin::finish` throws the same for a file it cannot complete.

| Message | Origin | In TypeScript | Cause | Fix |
|---|---|---|---|---|
| `recorder: no GpuDevice: a recording needs a renderer plugin and a window` | `recorder.beginImage` | none | an output is on and no `GpuDevice` resolved | turn on `sdl_renderer` or `render2d`, and record with a window (the `dummy` or `offscreen` driver for a run with no display) |
| `recorder: cannot create the event log <path>`, `recorder: cannot write the event log <path>` | `recorder.beginImage`, the frame receiver, `Plugin::finish` | none | the folder of the path does not exist, or the disk refused the write | create the folder, or free the disk |
| `recorder: cannot start the encoder <program>: <SDL error>` | `recorder.beginImage`, the frame receiver | none | the program is not on the `PATH`, or cannot run | install `ffmpeg`, or set `Config::encoder` |
| `recorder: the encoder <program> stopped reading at image <number>` | the frame receiver, `Plugin::finish` | none | the encoder ended during the recording; its own message is in the error output | fix what that message says: a folder that does not exist, an argument, `-t` in `encoderArguments` |
| `recorder: the window changed from <width>x<height> to <width>x<height> during the video` | the frame receiver, `Plugin::finish` | none | a video has one size | keep the window still, or record with the `dummy` or `offscreen` driver |
| `recorder: the encoder <program> ended with code <code>`, `recorder: the encoder <program> ended by signal <signal>`, `recorder: cannot wait for the encoder <program>` | `Plugin::finish` | none | the encoder did not finish the file; its own message is in the error output | fix what that message says |
| `recorder: no image for the video <path>`, `recorder: no image for the event log <path>` | `Plugin::finish` | none | no frame was drawn: the run stayed hidden or ended before the first frame | record with a window that is shown, or with the `dummy` driver |
| `recorder: cannot create the folder <path>: <system error>`, `recorder: cannot write the still <path>` | `recorder.beginImage`, the frame receiver, `Plugin::finish` | none | the folder is a file, or the disk refused the write | pass a folder that can be written |
| `recorder: the still at <seconds> s was never reached` | `Plugin::finish` | none | the run ended before that time; the last image is one image before the end | record longer, or ask for an earlier time |
| `recorder: stillSeconds holds <value>, which is not finite and at least 0` | `Plugin::install` | none | a negative or infinite time | pass 0 or more |
| `recorder: two values of stillSeconds have the same file name <name>` | `Plugin::install` | none | two times closer than a hundredth of a second | keep one of them |
| `recorder: stillSeconds is set and stillFolder is empty` | `Plugin::install` | none | stills with no folder | set `stillFolder` |
| `recorder: framesPerSecond must be above 0` | `Plugin::install`, `runOptions` | none | a `Config` with 0 images a second | set a rate above 0 |
| `recorder: framesPerSecond=<rate> needs <steps> fixed steps per image, and maxStepsPerFrame is <max>` | `Plugin::install` | none | the rate is so low that a frame would discard time | raise the rate or `EngineConfig::maxStepsPerFrame` |
| `runOptions: seconds=<value> is not finite and at least 0` | `runOptions` | none | a negative or infinite duration | pass 0 or more |
| `EventLog::add: name "<name>" is empty or holds a comma, a quote or a line break` | `EventLog::add` | none | a name that would break the CSV | use a plain name |

#### `render2d`

The device stops with `std::runtime_error`, `<what>: <SDL error>`, where `<what>` names the SDL call that failed (`SDL GPU device`, `SDL GPU claim window`, `SDL GPU swapchain parameters`, `SDL GPU command buffer`, `SDL GPU swapchain texture`, `SDL GPU target`, `SDL GPU submit`, and with a [frame receiver](cpp/engine-and-systems.md#framereceiver), `SDL GPU download buffer`, `SDL GPU fence`, `SDL GPU map`). A machine with no Vulkan driver stops at `SDL GPU device`.

An `.atlas` file that does not load fails its asset with one of the messages of [The `.atlas` file](plugins/render2d.md#the-atlas-file).

| Message | Origin | In TypeScript | Cause | Fix |
|---|---|---|---|---|
| `checkTriangles: a batch with firstIndex=<first> and indexCount=<count> goes past the <size> indices` | `render2d.checkTriangles` | none | a `TriangleBatch` names indices the list does not have | set the range to indices the same system appended |
| `checkTriangles: index <position> names vertex <vertex> of <size>` | `render2d.checkTriangles` | none | an index names a vertex the list does not have | add the list's vertex count to each index before appending it |

#### Native host

| Message | Origin | In TypeScript | Cause | Fix |
|---|---|---|---|---|
| `usage: <program> [--frames <n>]` (exit code 64) | `runGame<G>` | none | an unknown argument, or a `--frames` value that is not a whole number above 0 | pass `--frames <n>` with `n` above 0, or no argument |
| `<title>: <message>` (exit code 1) | `runGame<G>` | none | a `std::exception` left the game's constructor, `onStart` or a frame; `<title>` is the window title | fix what `<message>` names |
| `<title>: SDL_InitSubSystem(video): <SDL error>`, `<title>: SDL window: <SDL error>` (exit code 1) | `Window` | none | the machine has no display or video driver | run on a desktop session, or set `SDL_VIDEO_DRIVER=dummy` for a headless run |
| `Window::addEventFilter called from inside a filter, type=Window`, `Window::removeEventFilter id=<id> called from inside a filter, type=Window` | `Window` | none | an event filter added or removed from inside a filter | add and remove filters outside the filters |
| `Window::removeEventFilter id=<id> is not registered, type=Window` | `Window` | none | the id was removed before, or does not come from this `Window` | remove each filter once |

## TypeScript

`ContractError` means the API was called in a way it does not allow; `SchemaMismatchError` means the WASM lacks a declaration the TypeScript imports, or declares it with another layout or kind. The client checks in release builds too ([TypeScript client](typescript/README.md)). The CMake and `oly-schema` messages are in [At build time](#at-build-time).

| Message | Origin | In C++ | Cause | Fix |
|---|---|---|---|---|
| `SchemaMismatchError`: `the WASM module differs from the TS namespaces: <problem>; ...; recompile the WASM or regenerate the TS`, where a problem is `<kind>=<qualified name>: the module declares no such <kind>` (`type`, `event`, `action`, `machine`, `state`, `struct`, `enum`, `resource`) or a difference: `size <n> and alignment <n> in WASM, size <n> and alignment <n> in TS`, `hasPadding <value> in WASM, hasPadding <value> in TS`, `kind <kind> in WASM, kind <kind> in TS`, `<n> fields in WASM, <n> in TS`, `field <n>: <field> in WASM, <field> in TS`, `<n> states in WASM, <n> in TS` | `loadRuntime` | none | the WASM was built from another schema than the generated TypeScript | run `oly build`, then reload the page |
| `the WASM module does not export olyWebHostInstallScriptInvoker: link the game with oly::web_host` | `loadRuntime` | none | the module was not linked by `oly_add_game` with `ENVIRONMENT web` | build the game with `oly build` |
| `<url>: the module does not export an Emscripten factory as default` (`Error`) | `runGame` | none | the `module` option names a file that is not the game's `.mjs` | pass the URL of the game's `.mjs` |
| `<operation> e=<index>:<generation> type=<Type>: dead entity` | `World`, contexts | `get e=<index>:<generation> type=<Type>`, `add e=... type=...` | the entity was destroyed | check `isAlive` before using a stored handle |
| `<operation> e=<index>:<generation> type=<Type>: entity does not have the component` | `World`, contexts | `get e=<index>:<generation> type=<Type>` | `get` or `set` of a component the entity lacks | check with `has` |
| `scopeTo entity=<index>:<generation>: dead entity` | contexts | none | `scopeTo` of a destroyed entity | scope the entity while it is alive |
| `<operation> e=... type=...: unknown field "<name>"`, `...: unknown field "<name>" in <Struct>` | `World`, contexts | none: a C++ field name is checked at compile time | a field the component or struct does not declare | use the names of the schema |
| `<operation> e=... type=...: field "<name>" holds an index of <Enum> in [0, <n>) and the value is <value>`, `...: field "<name>" holds <n> elements and the value has <n>` | `World`, contexts | none | an enum value out of range, or an array of another length | pass a value index of the enum, or an array of the field's length |
| `set field=<name> type=<Enum>: <value> is not an index in [0, <n>)`, `at field=<name> index=<index>: out of range, the array holds <n> elements` | `Query` block fields | none | a write outside the enum, or an array index out of range | pass an index inside the range |
| `spawn type=<Type>: type repeated in types`, `spawn type=<name>: value for a component that is not in types` | `World`, contexts | `spawn<Ts...>: repeated types` (compile error) | a type twice in `spawn`, or a value for a type not listed | list each type once, with its values |
| `<operation> e=... type=...: direct structural change during frame; use context.spawn/destroy/add/remove` | `World` | none | `engine.world.spawn/destroy/add/remove` inside a system | use the `context` methods |
| `<operation> e=... type=...: structural change during eachBlock` | `World` | `add e=... type=...`, `destroy e=... during iteration=<n>` | a direct structural change inside a query loop | collect the entities and change them after the loop |
| `<operation> type=<Type>: block used outside the eachBlock callback` | `Query` block | none | a `Block` kept and used after its callback | read what you need inside the callback |
| `write type=<Type>: type is not in the query's write (only in read or outside it)`, `<operation> type=<Type>: type is not in the query` | `Query` block | none | `block.write(T)` for a type in `read`, or a type the query does not name | put the type in `write` (or `read`) |
| `query type=<Type>: a tag cannot go in read or write; use with/without`, `query type=<Type>: type repeated in read/write` | `World.query` | `tag in Query<Ts...> is not allowed; ...` (compile error) | a tag in `read` or `write`, or one type twice | move the tag to `with`; list each type once |
| `single: query with <n> rows; expected 1`, `trySingle: query with <n> rows; expected 0 or 1` | `Query` | `single: <Query type> with <n> rows; expected 1` | `single` found 0 or several rows, `trySingle` found several | use `trySingle()` where 0 is valid |
| `read type=<Type>: EventBatch used outside the handler call` | `EventBatch` | none | a batch kept after its handler | copy the values inside the handler |
| `<operation> system=<name>: SystemContext used outside the system call` (also `handler=`/`HandlerContext`, `task=`/`TaskContext`, `hook=`/`StateContext`) | contexts | none | a closure kept the context and used it later | use the context passed to the current call |
| `<operation> machine=<qualified name>: machine is not active` | contexts, `Scheduler` | `scopeTo: machine "<name>" is not active` | `scopeTo` a machine that is in no state | scope to a machine that is active |
| `<operation> system=<name>: registration during frame` (also `handler=<name>`, `hook=<name>`) | `Engine` | `addSystem: system "<name>" registered during frame` | `addSystem`, `on`, `onEnter` or `onExit` inside a frame | register at start-up |
| `<operation> system=<name>: registration after the first frame` | `Engine` | `<operation>: "<name>" registered after the first frame` | `addSystem`, `before` or `after` after the first `frame` | register before the first `frame` |
| `addSystem system=<name>: a TypeScript system takes the World, which Phase.Render does not reach; draw in Phase.Extract` | `Engine` | `frame: system "<name>" of phase "<P>" of the frame takes "<parameter>", which reaches the World; ...` | `addSystem` with `Phase.Render` | register the system in `Phase.Extract` |
| `<operation> system=<name>: a system cannot be ordered against itself`, `<operation> system=<name>: the other registration belongs to another Engine` | `SystemRegistration` | `frame: cycle of system constraints in phase "<P>": ...` | `before`/`after` with the same registration, or with one of another `Engine` | order against another system of the same `Engine` |
| `<operation> system=<name>: the name of the other system is empty` | `SystemRegistration` | `frame: constraint names system "", which is not registered` | `before("")` or `after("")` | pass the name of a system |
| `<operation> system=<name>: invalid phase=<phase>` | `Engine` | none | a phase that is not a `Phase` value | pass a `Phase` value |
| `whilePaused system=<name>: not valid for a system in the render phase` (also `the rebuild phase`) | `SystemRegistration` | `setWhilePaused: frame system "<name>" cannot be whilePaused` | `whilePaused` on a `Render` or `RebuildDerived` system | keep the system out of `whilePaused` |
| `inState <subject>: state restriction during frame` | registrations | `setSystemStates: state restriction during frame` | `inState` inside a frame | restrict at start-up |
| `<operation> <subject>: the last frame was interrupted by an exception; call frame before registering` | `Engine` | none | a system threw and the engine has not run a frame since | call `frame` once, then register |
| `frame: called from inside a system or handler (frame is not reentrant)` | `Engine` | none | `engine.frame` inside a frame | call `frame` from the loop only |
| `frame: time=<now> is not a finite number` | `Engine` | none | `NaN` or `Infinity` passed to `frame` | pass a finite time |
| `frame: time=<now> less than the previous frame's (<previous>)` | `Engine` | `frame: time <now> less than the previous <previous>` | the time passed to `frame` went backwards | pass a monotonic clock (`performance.now()`, rAF timestamps) |
| `save: called inside a frame; save between frames` | `Engine.save` | `save: called inside a frame` | `save` inside a system, handler, hook or task | save between frames |
| `restore: called after the first frame; restore before the first frame` | `Engine.restore` | `restore: called after the first frame call` | `restore` after `frame` | restore before the first `frame` |
| `addNativeSystem name=<name>: no native system with that name (declare it with OLY_SYSTEM)` (also `addNativeHandler ... (declare it with OLY_HANDLER)` and `<operation> name=<name>: no native state hook with that name (declare it with OLY_STATE_HOOK)`) | `Engine` | none: the C API returns `OLY_INVALID_SYSTEM`, `OLY_INVALID_HANDLER` or `OLY_INVALID_STATE_HOOK` | a misspelt name, a `.cpp` outside the game's sources, or an old WASM | fix the name and rebuild |
| `addNativeHandler name=<name> event=<Type>: the native handler is for another event type` | `Engine` | none | `addNativeHandler` with another event than the `OLY_HANDLER` declares | pass the handler's event |
| `type=<qualified name>: type does not belong to this runtime` (also `event=`, `action=`, `machine=` with `event`, `action`, `machine`) | `Runtime` | none | an entry of a namespace not passed to `loadRuntime` | pass its namespace to `loadRuntime` |
| `createEngine fixedHz=<value>: must be a positive number`, `createEngine maxStepsPerFrame=<value>: must be a positive integer`, `createEngine maxEventRounds=<value>: must be a positive integer` | `Runtime` | `Engine: fixedHz=<value> must be positive` | a config field that is zero, negative or not a number | pass positive values |
| `after: delay=<value> negative or not finite`, `every: interval=<value> must be positive and finite` | `Scheduler` | `schedule: delay=<value> negative or not finite` | a negative or non-finite time, or an `every` interval of 0 | pass a finite time; a positive interval |
| `<operation>: the callback must be a function`, `<operation>: handle from another Engine or invalid` | `Scheduler` | none | a task callback that is not a function, or a `TaskHandle` of another `Engine` | pass a function; use the handle of this `Engine` |
| `<operation> action=<name>: action of kind <kind>, expected <kind>` | `ActionMap` | `<operation>: action "<name>" has kind <n>, expected <n>` | an action read or bound with the method of another kind | use the method of the action's kind |
| `<operation> button=<name>: button outside the W3C table` | `ActionMap` | `bind: invalid usage 0 (action '<name>')` | a key name that does not exist (`"W"` for `"KeyW"`) | use `KeyboardEvent.code` names; check with `isButtonName` |
| `pointerMove x=<x> y=<y>: non-finite value` | `ActionMap` | `pointerMove: non-finite value (x=<x>, y=<y>)` | `NaN` or an infinite pointer position | pass finite coordinates |
| `<operation>: Engine already disposed`, `<operation>: World already disposed` | `Engine`, `World` | none | a call after `dispose()` | keep the engine alive while the game runs |
| `dispose: World belongs to the Engine; use engine.dispose()` | `World` | none | `engine.world.dispose()` | call `engine.dispose()` |
| `dispose: Engine in frame; dispose after the frame`, `dispose: World in iteration (eachBlock); dispose after the loop` | `Engine`, `World` | none | `dispose` inside a frame or a query loop | dispose after the frame |
| `canvas with id "<id>" not found on the page` (`Error`) | `runGame` | none | the `canvas` option finds no element, or an element that is not a `<canvas>` | give the `<canvas>` that id, or pass the element |
| `Error starting the game: <message>` (page text) | `runGame` | none | a step of `runGame` threw `<message>`, which `runGame` also rejects with | fix what `<message>` names |
| `stop: game in frame; stop after the frame` | `BrowserGame` | none | `stop()` inside a system, handler, hook or task | call `stop()` from a page event handler |
| `the browser did not provide a 2D context for the canvas` (`Error`) | the template's `MyGame.onStart` | none | `canvas.getContext("2d")` returned `null` | create one kind of context per canvas |

## oly

The launcher's messages start with `oly: `; a command's start with `oly <command>: `. Both exit with 64 for a wrong use and 1 for a failure. They have no C++ or TypeScript form.

| Message | Origin | Cause | Fix |
|---|---|---|---|
| `unsupported host <name>: oly runs on Linux and on Windows in Git Bash` | launcher, every command | macOS or another system | use Linux, or Git Bash on Windows |
| `not inside an Oly game: no oly.env in <folder> or above` | launcher, `oly upgrade` | the current folder is not inside a game | `cd` into the game, or make one with `oly new` |
| `<folder>/oly.env has no OLY_VERSION`, `OLY_VERSION in <folder>/oly.env is not a valid version: <version>` | launcher | `oly.env` lost the line, or the version has a character other than a letter, a digit, `.` or `-` | write `OLY_VERSION=<version>` |
| `<version> is not a valid version`, `--version needs a value` | `oly new`, `oly upgrade`, `oly self-update` | the version has a character other than a letter, a digit, `.` or `-`, or is missing | pass a release version |
| `<folder> pins <version>, newer than the latest release <latest>: pass the version, as oly upgrade <version>` | `oly upgrade` | no version was passed, and the game is ahead of the latest release | pass the version ([`oly upgrade`](cli.md#oly-upgrade)) |
| `could not read the latest version from <url>` | `oly new`, `oly doctor` outside a game, `oly upgrade`, `oly self-update` | the latest release could not be reached | check the network, or name the version: `oly new --version <version>`, `oly upgrade <version>` |
| `could not read the version from project(Oly VERSION) in <checkout>/CMakeLists.txt` | launcher, [local mode](cli.md#local-mode) | `OLY_ENGINE_DIR` names a folder that is not an engine checkout | point `OLY_ENGINE_DIR` at the checkout |
| `OLY_ENGINE_DIR is not a directory: <path>` | launcher, every command | the checkout path is wrong | fix the path |
| `could not install the engine package from <url>` | `oly build`, `oly test`, `oly run`, `oly package` | the download failed or the archive is cut; nothing of it stays | check the network and that release `v<version>` has that file, then run the command again |
| `OLY_PACKAGE_DIR has no engine package: <folder>` | the same commands | the variable names a folder with no `lib/cmake/Oly/OlyConfig.cmake` | unset it: only the images set it |
| `could not install oly-tools <version> from <url>` | launcher | the download failed: no network, a version that was never released, or a wrong `OLY_RELEASE_URL` | check the network and that release `v<version>` exists |
| `could not create <folder>`, `could not move oly-tools <version> into <folder>` | launcher | `~/.oly` is not writable | make `~/.oly` (or `OLY_HOME`) writable |
| `oly-tools <version> has no launcher to copy into <folder>` | `oly upgrade` | the release predates the launcher in `oly-tools` | pick a newer version |
| `could not replace <folder>/oly with the launcher of <version>` | `oly upgrade` | the cached launcher is cut or does not parse, the folder is read-only, or `<folder>/oly` is a folder | move a folder named `oly` away, or delete `~/.oly/versions/<version>`, then run `oly upgrade <version>` again |
| `usage: oly self-update` | `oly self-update` | an argument | run it with none |
| `this is a game's oly: run ./oly upgrade, which moves the launcher and the engine together` | `oly self-update` | the running file is a game's `./oly` | run `./oly upgrade` |
| `there is no file to update: download oly to a file first` | `oly self-update` | the launcher came through a pipe | download `oly` to a file |
| `this oly comes from a checkout of the engine: update the checkout with Git` | `oly self-update` | the launcher is the one of an engine checkout | update the checkout |
| `could not replace <file>: its folder is not writable` | `oly self-update` | no write permission | make the folder writable |
| `could not replace <file> with the launcher from <url>` | `oly self-update` | the temporary file beside `<file>` could not be made, the download failed, or the copy is cut or does not parse; the file is unchanged | check the network and the free disk space, then run it again |
| `could not rewrite <file>` | `oly upgrade` | `oly.env` or `package.json` is read-only | make the file writable |
| `usage: oly new <directory> --environment web\|native [--name <name>]` | `oly new` | no directory, or two | pass one directory |
| `--name needs a value` | `oly new` | `--name` has no value or an empty one | pass `--name <name>` |
| `--environment is web or native` | `oly new`, `oly doctor` | `--environment` is missing (`oly new`), has no value or another value | pass `--environment web` or `--environment native` |
| `unknown option: <option>` | `oly new`, `oly doctor` | an option the command does not take | remove it |
| `game name must match [a-z][a-z0-9-]*: <name> (pass --name <name>)`, or `(pick another game name)` after `--name` | `oly new` | the name has a capital, a space or a `_`, or starts with a digit | pass `--name`, or another name |
| `<name> is a CMake or engine target name: pass --name <name>`, or `pick another game name` after `--name` | `oly new` | `test`, `all`, `clean`, `help`, `install`, `package`, `oly` and `oly-*` are target names | pass `--name`, or another name |
| `<folder> already has files that oly new writes:`, then one path per line | `oly new` | the folder holds a file `oly new` would write; nothing is written | move those files, or pick another folder |
| `<path> is not a directory` | `oly new` | the target is a file | pick another path |
| `npm install failed: the files are in <folder>, run ./oly sync there` | `oly new` (web) | npm could not install the packages | fix what npm printed, then run `./oly sync` in the folder |
| `could not create a temporary folder`, `could not create <folder>`, `could not copy the launcher of <version>` | `oly new` | a folder is not writable, or the disk is full | fix what the line above says and run it again |
| `could not copy the game into <folder>: delete what oly new wrote there, then run it again` | `oly new` | a file could not be written: no permission, or the disk is full | fix what the line above says, delete the files `oly new` wrote, and run it again |
| `oly.env has no <key>`, `oly.env: OLY_ENVIRONMENT is web or native` | `oly build`, `oly test`, `oly run` | `oly.env` lost a line, or `OLY_ENVIRONMENT` has another value | restore the line from the [template](game-template.md) |
| `oly.env pins <version> but package.json has other @oly tarballs: run oly upgrade <version>` | `oly build` (web) | the two files name different engine versions | run `oly upgrade <version>` ([Upgrade the engine](../how-to/upgrade-the-engine.md)) |
| `EMSDK is not set: install emsdk <version> and source emsdk_env.sh` | `oly build` (web, on the host) | `emsdk_env.sh` was not sourced in this shell | run `source <emsdk>/emsdk_env.sh`, or build with `--docker` |
| `the host tools do not match toolchain.env (see above)` | `oly build`, `oly test`, `oly run` (on the host) | a line of the check above it is not `ok` | install what that line says, or build with `--docker` |
| `--platform is windows` | `oly build`, `oly test`, `oly run` | `--platform` with another value, or none | pass `--platform windows` |
| `--platform windows is for native games`, `--release is for native games` | `oly build`, `oly test`, `oly run` | the option on a web game | build a web game without it |
| `a package is always a release: drop --release` | `oly package` | `--release` was passed | remove it |
| `oly package is for native games` | `oly package` | the game is a web game | package a native game |
| `oly.env has no OLY_GAME_VERSION`, `OLY_GAME_VERSION must match [0-9A-Za-z][0-9A-Za-z.+-]*: <version>` | `oly package` | the key is missing, or the version has a character the file name must not carry | set it in `oly.env`, as `1.0.0` |
| `building the package failed (see above)`, `the install wrote no symbols: <folder> is empty`, `creating <name>.zip failed` | `oly package` | a step of the build or of the install failed; the lines above say which | fix that step and run it again. The previous package is intact |
| `could not remove dist/<name>: close the game if it runs. The old zip is kept` | `oly package` | on Windows, a running game holds the old folder | close the game |
| `usage: oly symbolize <crash.log> [--symbols <folder>] [--docker\|--host]`, `--symbols needs a folder`, `--symbols is not a folder: <path>` | `oly symbolize` | no log, two logs, or `--symbols` without a folder | pass one log and a folder |
| `cannot read the crash log: <path>`, `not an Oly crash log: the first line of <path> is not 'oly crash log 1'`, `the crash log has an invalid <field>: <value>`, `the crash log has an invalid frame line` | `oly symbolize` | the file is missing, is not a log of this format, or a field has a character that no log of the engine writes | pass the log the game wrote, unchanged |
| `the crash log has no build id: the executable had none, so no symbols can match it` | `oly symbolize` | the crashed executable had no build id | package the game with `oly package`, which links one |
| `no symbols of build id <id>: looked for <path>. The folder is made by oly package` | `oly symbolize` | `dist/` has no symbols of that build: a clean checkout, another machine, or another version | pass the folder with `--symbols`, or find the `...-symbols` folder of that package |
| `no addr2line reads Windows files: install mingw-w64, or use --docker`, `no objdump reads Windows files: ...`, `could not read the ImageBase of <file>` | `oly symbolize` | a Windows log on a host with no MinGW binutils | install `mingw-w64`, or run with `--docker` |
| `a desktop window cannot open in the container: run <path> on the host` | `oly run` | `oly run --docker` on a native game | run it on the host: `oly run --host` |

## See also

- [The `oly` command](cli.md#oly-doctor): `oly doctor` prints `ok`, `old`, `untested`, `missing` or `wrong` for each tool.
- [Fix common problems](../how-to/fix-common-problems.md): problems that give no message.
- [The `.oly` schema language](../../engine/schema/format/README.md#errors): how `oly-schema` reports an error.
- [TypeScript client](typescript/README.md): the error classes.
