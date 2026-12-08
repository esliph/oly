# Assets

[Docs](../README.md#explanation)

An asset is data that is not code: an atlas, a tileset, a chunk of a map, read from a path. A game asks for one by its path and gets a handle at once; the bytes arrive later, read on loader threads. This page explains why the handle is a plain value whose leases the game counts by hand, why a finished load lands at one point of the step, what deterministic mode buys, and why hot reload polls.

The API is in [Assets in C++](../reference/cpp/assets.md).

## Why a handle is a plain value

A `Handle<T>` is a slot and a generation, 8 bytes, trivially copyable. A component can hold one and stay what the ECS expects of a component: moved by `memcpy` between archetypes, written into a save as an index into the save's table of assets ([Save and reflection](save-and-reflection.md#asset-handles-an-index-not-a-slot)), described by the reflection.

The common alternative, a handle that counts its own copies (Bevy's strong handle), makes every component that holds one non-trivial. Each archetype move then runs a constructor and a destructor that touch an atomic counter, the save cannot copy the component's bytes, and the moment an asset dies depends on which thread destroyed the last copy. The engine's ECS is built on the opposite assumption, so the handle stays a value.

A value can outlive its asset. The generation catches that: freeing an asset bumps the generation of its slot, and a handle with an old generation reads as `NotLoaded` and gets `nullptr` from `Assets<T>`, even after another path takes the slot.

## Why leases are explicit

With a plain handle, the count of who keeps an asset alive lives in the server. It changes only through a **lease**: each `load` takes one, `acquire` takes another, `release` gives one back. The game releases what it loaded, by hand, as it destroys what it spawned.

The count changes at a known point, not whenever a copy dies. A system stages its `+1` and `-1`, and the engine applies them together at the flush, every `+1` before every `-1`. A count is a sum, so the order of the systems that staged the changes does not matter, and a release and an acquire of one handle in one batch never free the asset between them. An asset at 0 is freed at the next apply point, never in the middle of a phase.

The price is the one of any manual count: a missing `release` keeps an asset alive, and one `release` too many stops the engine on an assert that names the path.

## Why one apply point

Loader threads read bytes and run loaders while the systems run. Their results do not reach the `World` then: they wait in a queue, and the **apply point** takes them once per step, on the main thread, before the first phase's systems. There a finished load enters `Assets<T>`, its state becomes `Loaded` or `Failed`, its event is listed, and every asset with no lease left is freed.

So a system never sees an asset appear or vanish while it runs, `Assets<T>` is written by one thread at one time like any resource, and the slots and generations a game gets depend only on its sequence of loads and releases, not on the number of loader threads. Slots are assigned on the calling thread at `load`, and a freed slot is reused lowest first, so 0, 1 or 4 loader threads give the same handles. A dependency is not given a handle on the loader thread for the same reason: the loader only names it, and the apply point gives the dependencies their slots in (parent slot, index) order.

## What deterministic mode buys

Without it, the step in which an asset becomes ready depends on how fast its thread ran. A simulation that reads the asset then diverges between two runs of the same input. In deterministic mode the apply point waits until every load requested before it has a result: a load made in step N is ready in step N+1, every time. Replays, tests and benchmarks use it; a game usually does not, since it trades a stall at the apply point for that guarantee.

Either way the assets are outside the replay's hash: `Assets<T>` and the server have no stable id, so an asset becoming ready never changes the `World` the hash sees.

## Why hot reload polls

A changed file reloads behind the same handle, so a game running in development sees an edited atlas without a restart, and nothing that holds the handle has to know. The server finds the change by polling the stamps of the loaded files at an interval, not through the system's file notifications: `inotify` on a folder mounted into Docker on WSL2 does not report writes made from Windows, and MinGW has no `inotify`. Polling works the same everywhere, and its cost grows only with the files of the live assets.

The poll runs on the first loader thread and reads only the source and a copy of the watched files with their stamps, which the apply point hands to it; slots are touched only on the main thread. A changed file becomes ordinary loads, and their results land at the apply point like any other: the data is swapped in place, so the slot and generation stay, and a `Modified` event names the handle. A reload that fails is not worse than no reload: the old data stays and the error is reported, so a half-written file during an edit does not take the asset away.
