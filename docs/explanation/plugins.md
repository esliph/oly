# Plugins

[Docs](../README.md#explanation)

A **plugin** is engine-level functionality that a game turns on in its build: its own schema, the systems that act on it, and the state those systems keep. Transforms, 2D physics, a 2D camera and the inspector are plugins. This page explains how a game turns one on without writing code to install it, who owns a plugin and its state, and why no rule of the engine depends on the order plugins install in.

## Turned on in the build, installed by the engine

A game lists the plugins it wants in `oly_add_game(... PLUGINS ...)`. From that list, CMake orders the plugins after their dependencies, passes each plugin's `.oly` to `oly-schema`, and writes `setUpGame`: the function that declares the merged schema in an `Engine` and installs the plugins in that order. A game never calls `installPlugin` itself; the options of a plugin reach it through the `PluginConfigs` the game passes to `setUpGame` ([Options](#options-a-config-at-install-settings-while-the-game-runs)).

Putting the list in one place, the build, is what keeps the languages in step. The C++ registry and the TypeScript schema are generated from the same merged schema, so they always agree on which plugins exist. It also means a plugin needs no line of game code: adding it to the list is the whole change.

From then on, a game uses a plugin through data. It adds the plugin's components to its entities, sets the plugin's resources, binds the plugin's actions, and the plugin's systems do the rest.

The core does not depend on any plugin, and it is complete without them. A plugin depends on the core and on the plugins it declares, and includes only their public headers, so a plugin builds the same way inside this repository and in a game's ([Modules and boundaries](architecture/modules-and-boundaries.md)).

## A dimension is a plugin

Every game names its dimension: `DIMENSION 2d` turns `essentials2d` on, `3d` turns `essentials3d` on. They bring `Position`, `Rotation`, `Scale`, `Parent` and `WorldTransform` ([Transforms](transforms.md)). A plugin per dimension, instead of one set of types in the core, keeps 2D-only and 3D-only rules out of the core, and a 2D game pays nothing for quaternions. The cost is that a game cannot opt out of the essentials of its dimension.

The same rule shapes the rest of the roadmap: physics, render and transforms depend on the dimension, so they live in plugins per dimension, and the core stays open to 3D.

## Who owns what

The `Engine` owns the plugin instances. It constructs each one, calls its `install` once, and destroys them in reverse install order, so a plugin outlives every plugin installed after it, which may use it.

A plugin's state does not live in its instance. It lives in resources of the `World`, which the plugin's systems declare as `Res<T>`. That way the access of a plugin's systems is visible to the conflict check like any other system's ([Parallel systems](parallel-systems.md)), the state can be saved when the schema declares it, and the instance keeps only what its destructor needs.

What its destructor needs is the list of observers it registered. Systems, handlers and hooks belong to the `Engine` and end with it, but observers belong to the `World`, and the `World` outlives the `Engine`. A plugin that left its observers behind would have the `World` call into a destroyed object, so its destructor removes them. Before any plugin is destroyed, the engine discards the pending scheduled tasks, so a task's discard can still reach the plugin its payload points to.

## Order never depends on install order

Plugins install before the game registers its systems, and the install order follows dependencies, not anything the game controls. So the engine never uses install order to order systems: phases and systems are ordered by constraints, then by name ([The loop](the-loop.md#phases)). A plugin that must see what the game's `Update` systems did declares a phase of its own after `Update`, the way `physics2d` declares `Physics` and `essentials2d` declares `Propagation`.

Names do not collide either. Each plugin's `.oly` is its own namespace, so two plugins may each declare a `Body`, and an action or a machine of a plugin is resolved by its qualified name when the program starts. A plugin compiled once works in any game, whatever the other plugins are and in whatever order they install. Event handlers, state hooks, scheduled tasks and observers still run in registration order ([Known limitations](../reference/limits.md)).

## Options: a config at install, settings while the game runs

A game exposes options to its player and passes them to the engine and its plugins. Some apply at once, such as vsync. Others apply only after the game restarts, such as the size of a buffer or a thread count. A plugin takes both through two types, so every plugin is tuned the same way ([Plugins in C++](../reference/cpp/plugins.md#config-and-settings)):

- **`Config`**, passed to `installPlugin` and read once when the plugin installs. A change applies at the next start of the game. The generated `setUpGame` hands each plugin the `Config` the game set for it in a `PluginConfigs`, or its defaults.
- **`Settings`**, a resource the plugin inserts from C++ and applies while the game runs. A system or the game changes it, and the plugin applies the change at a point it documents.

A game fixes its own defaults in C++, in the values it puts in `Config`. CMake arguments (`PLUGINS render2d{vsync=OFF}`) would have no type, and an error would surface in generated code far from the line that caused it.

The options stay out of the schema. The `.oly` declares the types a game's data is made of, which the save, the inspector and the TypeScript client see. How a plugin is tuned is not game data, and a player's choice is not game state: it belongs in the player's own file, which the game reads before `setUpGame` and writes from its options menu. The cost is that a `Settings` is C++ only: the C API and the TypeScript client do not reach it, so a web game gets the defaults.

`Settings` is a resource, not a setter on the plugin, because a system declares its access to a resource, and the scheduler orders a write from an options menu against the plugin's readers. A setter called from a system on the pool would race with the plugin.

### The side rule

A `Settings` lives on the side of the frame where the plugin applies it. A render-phase system can reach only frame resources, and a step system reaches only `World` resources, so a frame-side plugin (a device, a draw pass) keeps its `Settings` as a frame resource and a simulation-side plugin keeps it in the `World`. A menu drawn with ImGui runs on the frame side, so it changes the frame-side options it most needs, display first. The limit is that a frame-side system cannot change a simulation-side `Settings`, nor the reverse. A bridge between the two is a later change, when a game needs one.

The engine follows the same split: `EngineConfig` is its `Config`, and `DisplaySettings` is its first `Settings`. Vsync is one field there, whichever renderer the game chose, so a write never does nothing because the game chose the other renderer ([Host devices](architecture/host-devices.md#the-display-request)).

## A plugin provides a role

A plugin that offers an implementation others may swap, such as an asset source, provides it as a service: a role (a class others use through its interface) and a named provider of that role. `install` calls `provideService<Role>("name", implementation)`. Two plugins may provide the same role, and the game picks with `chooseService<Role>("name")`, so the choice never depends on the install order. One provider needs no choice; several with none stop the first `frame`, naming the role and the providers. The role resolves once, and then `Service<Role>` is a resource of the `World` that systems read as `Res<const Service<Role>>`, which reaches only the `const` methods of the role ([Services](../reference/cpp/engine-and-systems.md#services)). The cost of the choice is paid once, at resolution, never per call.

## Engine plugins and a game's own

The engine's plugins live in `plugins/` and keep the `oly::` namespace (`oly::essentials2d`). A game's own plugins, and a third party's, use `oly_add_plugin` in their own repository and take the plugin's name as their namespace. Both kinds are listed in `PLUGINS` the same way. A plugin may also be only a schema with no `install`, which shares types between games.

On the web, a client uses a plugin through its components, which the generated schema lists. A plugin's own C API and TypeScript parts have a fixed shape but no build support yet: when they come, they expose only calls that work per batch or per system, never per entity, for the reason in [Web boundary](web-boundary.md).

## See also

- [Use a plugin](../how-to/use-a-plugin.md), [Write a plugin](../how-to/write-a-plugin.md)
- [Plugins](../reference/plugins/README.md), [Plugins in C++](../reference/cpp/plugins.md), [CMake](../reference/cmake.md)
- [Plugins](architecture/plugins.md): how the mechanism is built
