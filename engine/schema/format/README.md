# The `.oly` schema language

A `.oly` file describes the data layout of one game: its components, tags, events, resources, structs, enums, assets, actions and state machines. There is one file
per game, named `<game>.oly`, and it is the single source of the layout for every environment: `oly-schema` reads it and
emits the code of each client (C++, TypeScript, ...), so the layout is never written twice.

## Grammar

```
file        = { declaration } ;
declaration = component | event | tag | action | machine | struct | enum | resource | asset ;
component   = "component" word "{" [ fields ] "}" ;
event       = "event" word "{" [ fields ] "}" ;
tag         = "tag" word ;
action      = "action" word ":" kind ;
machine     = "machine" word "{" word { "," word } [ "," ] "}" ;
struct      = "struct" word "{" [ fields ] "}" ;
resource    = "resource" word "{" [ fields ] "}" ;
enum        = "enum" word "{" word { "," word } [ "," ] "}" ;
asset       = "asset" word ;
fields      = field { "," field } [ "," ] ;
field       = word ":" fieldType ;
fieldType   = element | "[" element ";" word "]" ;
element     = scalar | handle | reference ;
handle      = "handle" "<" reference ">" ;
reference   = word [ "::" word ] ;
scalar      = "f32" | "f64" | "i8" | "u8" | "i16" | "u16" | "i32" | "u32" | "i64" | "u64" | "entity" ;
kind        = "button" | "axis2d" | "pointer" ;
word        = ( letter | digit | "_" ) { letter | digit | "_" } ;
```

## Lexical rules

- Space, tab and line breaks separate tokens and are otherwise free, so a field list may span several lines.
- `[`, `]`, `;`, `<`, `>` and `::` (two colons with nothing between them) are tokens; a single `:` stays the field separator.
- `#` starts a comment that runs to the end of the line.
- Keywords are recognized only at the start of a declaration, so a field may be named `machine`, `tag` or `asset`. `handle`
  is a keyword only as a field's type, so a field may be named `handle` too.
- A word is `[A-Za-z0-9_]+`: `1abc` is one word and reaches the naming rule, which rejects it with its own message.

## Naming rules and limits

| Rule | Applies to |
|---|---|
| PascalCase, `[A-Z][A-Za-z0-9]*` | component, tag, event, struct, enum, resource and asset names |
| camelCase, `[a-z][A-Za-z0-9]*`, and not a C++ reserved word | fields, actions, machines, states and enum values |
| at least one field (use `tag` for none) | components, events, structs and resources |
| at least one value, no value repeated in the enum, no value that is a name of the file | enums |
| an integer literal from 1 to 65535 | the length of an array |
| a scalar, a struct, an enum or a handle, never an array | the element of an array |
| declared earlier in the file, and not the declaring struct itself | a struct or an enum named by a field |
| an asset declared earlier in the file, or an asset of a namespace the file sees | the asset of a `handle<...>` |
| no fields | an asset |
| at most 2147483647 bytes | the size of a type |
| no repeated field inside a type | fields |
| no name repeated across the whole file | every declaration |
| at least one state, at most 32 | states of one machine |
| the type of a machine is its name with the first letter in upper case, and takes a name of the file | machines |

The names become C++ identifiers, hence the reserved-word rule. A target language may add its own restrictions in its
emitter; the language core knows none.

## Namespaces and qualified names

One file is one namespace: the plugin's name for a plugin's file, `game` for the game's, `app` for the engine's own
([`app.oly`](../../runtime/app/app.oly), `oly-schema --app`). Every declaration has the
qualified name `<namespace>::<Name>` (`game::Turret`, `essentials2d::Position`; an engine plugin's has no `oly::`), so
the same name may be declared in two namespaces. The no-repeated-name rule applies inside one file, across kinds: a
component and an event named alike in one file are refused.

| Reserved | Where |
|---|---|
| `game`, `app` and `oly` | a plugin's name |
| `Plugin` | a type name, in every namespace: a plugin's namespace holds its `Plugin` class |

A plugin's name is `[a-z][a-z0-9_]*`.

## Stable ids

Every declaration has a 64-bit stable id: the FNV-1a of the bytes of its qualified name (`core::stableIdOf`). A
qualified name whose id is `0`, or that shares its id with another qualified name, is refused, and the error names both
declarations. A client resolves each declaration it imports by this id and compares nothing else.

## Order

Each group keeps its declaration order, and that order is its id order: `ComponentId` for components and tags (one
group), dispatch order for events, the declaration order for actions, machines and assets (their ids come from the qualified name at run time) and the order of the states inside a machine for its states. Declarations of different groups
may be interleaved freely.

## Layout

Fields take natural alignment in declaration order. `entity` has 8 bytes and alignment 4, `u64` and `i64` 8 bytes and
alignment 8. A struct field takes the struct's size and alignment, an array its element's alignment and `N` times its
size, and an enum its storage: `u8` up to 256 values, `u16` up to 65536, `u32` above. A handle has 8 bytes and alignment 4
(`oly::assets::Handle<T>`: a slot and a generation, two `u32`). An asset has no layout: the game writes its C++ type, and a
field holds a handle to it, never the asset itself. A type's size is rounded up to its
largest alignment. A type has padding when its fields fill less than its size, or a struct it holds has padding.

## Declared before use

A field names a `struct` or an `enum` declared earlier in its file, and a `handle<...>` an `asset` declared earlier in its
file or in a namespace the file sees (`handle<Atlas>`, `handle<railgun::Ammo>`). A struct cannot contain itself, which rules out cycles.
A reference to another namespace is written `<namespace>::<Name>`, and an unqualified name means the file's own namespace; the file's own namespace may also be written as the qualifier (`game::ItemStack` in the game's file), with the same meaning and the same declared-before rule as the unqualified name. Every file sees the engine's `app` namespace (`app::Clock`). A plugin's file also sees the namespaces of the plugins it declares it uses (`oly-schema --uses`, transitively), and the game's file sees every plugin it turns on. Without `--app` and `--plugin`, no other namespace is visible.

## Errors

An error is reported as `<file>:<line>:<column>: <message>`, with 1-based line and column (the column counts bytes).
Only the first error is reported, and the build fails without writing any file.

## Corpus

`corpus/valid/` holds files that must parse. Each file in `corpus/invalid/` states its error on the first line, as
`# expect: <line>:<column>: <message>`, and has its declarations from line 2. A new rule adds a file there.
