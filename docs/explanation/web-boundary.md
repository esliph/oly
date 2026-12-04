# Web boundary

[Docs](../README.md#explanation)

On the web, the core runs as WASM and a game may write systems, handlers and hooks in TypeScript. Every call between the two languages crosses a boundary with a fixed cost, and the data sits in WASM memory, where C++ reaches it directly and TypeScript reaches it through views. This page explains why work crosses that boundary per block, per batch or per system, never per entity, and how a web game splits its work between the two languages.

## What a crossing costs

The measurements in [Benchmark results](../reference/benchmarks/README.md) set the scale:

- a call from C++ into a TypeScript system costs about 40 to 50 ns;
- a C++ loop over a column inside WASM costs about 0.6 to 1.3 ns per entity;
- the same loop in TypeScript, through the per-element accessors of a view, is 10 to 15 times slower; through `raw()` typed arrays it comes within 1.1 to 1.5 times a hand-written `Float32Array` loop.

One crossing is worth dozens of entities of C++ work. A design that crossed once per entity would spend most of a step on the boundary itself, which is why the architecture states it as a rule: on a hot path, a client crosses per block, per batch or per system, never per entity.

## How the engine keeps crossings few

Each mechanism of the TypeScript client is shaped by that rule:

- **A system crosses once per step.** The core calls back into JavaScript through one imported function that picks the system by kind and id, not through a function table that grows with every registration.
- **A query crosses once per table.** `eachBlock` hands TypeScript the row count and the address of each column, and the callback reads the rows through typed-array views over WASM memory, with no copy.
- **A handler crosses once per batch.** The event queues live in WASM memory with the schema's layout, so C++ emits without crossing, and a TypeScript handler reads the whole batch through views ([Events](events.md#why-batches)).
- **Actions cross not at all.** The snapshot of the actions sits at a stable address, and TypeScript reads it through a view.

Views are valid only inside the callback that received them. A structural change moves rows, and when WASM memory grows the old `ArrayBuffer` is detached; keeping a view past its callback would read moved or freed bytes. One-off reads such as `get` and `single` return copies instead, and cross a few times per call, which is fine for "the player's position" and wrong in a loop.

## Where each kind of work runs

The split follows how often the work touches an entity.

| Work | Language | Why |
|---|---|---|
| per entity, every step: movement, collision, AI, weapons, tight math | C++ | no crossing per entity, and the compiler sees whole columns |
| per system or per batch, or a few times per step: drawing, the HUD, menus | TypeScript | one crossing is paid for many entities |
| rules that change often and touch few entities: score, waves | TypeScript | a change needs no C++ build |
| code that talks to the page: bindings shown in the UI, audio, storage | TypeScript | it needs the browser |

Both kinds of system can share a phase. A TypeScript system has no C++ signature, so the engine cannot see what it touches; it is treated as exclusive, conflicts with every other system of its phase, and runs alone on the thread that called `frame`. A web game orders it against its neighbours, or gives the TypeScript work a phase of its own ([Parallel systems](parallel-systems.md)).

A game can also run only TypeScript systems, which suits a prototype, or only C++ systems with no client at all, which is a desktop game.

## See also

- [Keep the hot path fast](../how-to/keep-the-hot-path-fast.md)
- [Engine, loop and systems in TypeScript](../reference/typescript/engine-and-systems.md), [Queries in TypeScript](../reference/typescript/queries.md)
- [TypeScript packages](architecture/ts-packages.md), [The C API](architecture/capi.md)
