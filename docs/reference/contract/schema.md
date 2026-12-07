# Schema

[Reference](../../README.md#reference) · Why: [Schema](../../explanation/schema.md)

What a game relies on when its `.oly` file meets the engine's and the plugins' files. The language itself (grammar, naming rules, namespaces, stable ids, the order of each group, the layout, the errors) is [The `.oly` schema language](../../../engine/schema/format/README.md). The generated code: [Schema in C++](../cpp/schema.md), [Schema in TypeScript](../typescript/schema.md).

## The order of the merged schema

The build merges the files of one game into one schema, in this order:

1. the engine's `app` namespace;
2. each plugin the game turns on, in dependency order, which is the order `setUpGame` installs them;
3. the game's file.

Each group keeps this order, and inside one file its declaration order ([Order](../../../engine/schema/format/README.md#order)). The merged order is:

- the order of the reflection table;
- the order `setUpGame` declares the events in, which is the dispatch order of their types ([Events](events.md#handler-order)): the events of the plugins come before the game's;
- the order of the states inside each machine, which gives each state its index.

## Ids

| Declaration | Id at run time | Same in every process |
|---|---|---|
| component, tag | `ComponentId`, given on the first use of the type in the process | no |
| resource | `ResourceId`, given on the first use of the type in the process | no |
| event | `EventTypeId`, the position in the merged event order of one `Engine` | in every build of the same merged schema |
| action, machine | an id given by the qualified name, once per process, from 1 | no |
| state | its machine's id and its index in the machine | the index, in every build of the same machine |
| every declaration | its stable id, from its qualified name | yes |

- A client resolves each declaration it imports by its stable id ([Stable ids](../../../engine/schema/format/README.md#stable-ids)). Renaming a declaration changes its stable id; reordering does not.
- A save names its types, machines and states by qualified name and its fields by name; it holds no `ComponentId`, `ResourceId` or state index ([Save and restore](save-and-restore.md#a-save-from-another-build)).

## Layout across languages

- Every language's generated code has the layout of [Layout](../../../engine/schema/format/README.md#layout). The generated C++ header checks the size, the alignment and each field offset of each type at compile time.
- A component, an event and a resource are trivially copyable in every language.
- A `resource` is a `World` resource, not a component: it is never in a query.

## Types that come from plugins

- A game's file sees the `app` namespace and the namespace of every plugin it turns on; a plugin's file sees `app` and the plugins it declares it uses ([Declared before use](../../../engine/schema/format/README.md#declared-before-use)).
- The same name may be declared in two namespaces. In one file, a repeated name is an error.
- The C++ namespace of a type is `game` for the game's, `<plugin>` for a plugin's, and `oly::<plugin>` for an engine plugin's and for `app` (`oly::app::Clock`); its qualified name never has `oly::`.
- The dimension's plugin (`essentials2d` or `essentials3d`) is turned on by `DIMENSION`, and the game's file does not declare its types ([CMake](../cmake.md)).
