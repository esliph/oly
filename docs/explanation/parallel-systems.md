# Parallel systems

[Docs](../README.md#explanation)

A system says what it touches through its parameters: the components its queries read and write, the resources it reads and writes, whether it records structural changes. The engine reads that declaration when registration closes, refuses systems that could race, and then runs the systems of a phase side by side on a pool of threads, with a result that does not depend on how many threads there are. This page explains why the declaration comes from the signature, why conflicts are refused instead of ordered silently, and how the engine keeps a threaded run equal to a serial one.

The rules a game relies on (which systems conflict, which run alone, what a parallel callback may do) are in [Parallel systems](../reference/contract/parallel.md).

## The signature is the declaration

A system is a free function, and every parameter is one of a closed set of kinds. `Query<Position, const Velocity>` declares a write of `Position` and a read of `Velocity`; `Lookup<const Health>` a read of `Health` by entity; `Res<Score>` a write of a resource; `Commands` deferred structural changes; `Events<E>` emitting `E`; `const StepInfo&` the clock. A parameter of any other kind does not compile.

The engine trusts this declaration in release builds, with no check while systems run. That is the reason it comes from the signature and nowhere else. A design where a system declared some access and could still reach the `World` through a context, with a debug-build assert to catch the difference, was rejected: a wrong declaration would show only on a path that happened to run in a debug build, and become a data race in a release one. With the signature as the only door, the compiler refuses an access the declaration does not name.

State that is not a component follows the same rule. It is a resource of the `World`, reached through `Res<T>`, so it takes part in the conflict check like a component. The engine's own controls work the same way: requesting a state is a write of that machine's `StateRequest`, pausing is a write of `PauseRequest`, reading the actions is a read of the `ActionMap`.

Two doors stay open on purpose. A system that takes `World&` is **exclusive**: it may touch anything, so it conflicts with every system of its phase and runs alone. A TypeScript system has no C++ signature and is exclusive for the same reason. And a resource that holds a pointer to the `World` bypasses the declaration; the engine cannot see it ([Known limitations](../reference/limits.md)).

## Conflicts are refused, not ordered

When registration closes, at the first `frame`, the engine compares every pair of systems in a phase that have no order between them. If one writes what the other reads or writes, it refuses both, naming the systems and the type, and lists every such pair at once.

It could instead break the tie by name and run them in some order. That was rejected because the tie-break would be silent: two systems that read and write the same component would get an order nobody chose, and a renamed system could change the game's behaviour. A refused pair is fixed by one constraint that says what the game means.

One pair needs no constraint: two systems restricted to states of one machine with no state in common. A state changes only between two phase runs, so no run reaches both, and an order between them would say nothing about the game.

A query filter does not make two accesses disjoint. Two systems that write `Position`, one `With<Enemy>` and one `With<Bullet>`, still conflict. Proving disjointness from filters, or from the archetypes that exist at run time, would let more systems overlap but would make the check harder to read and, in the second case, impossible to decide when registration closes. The accepted cost is a constraint between systems that could have run side by side.

## How a phase runs on threads

The `Engine` owns a pool of threads (`EngineConfig::threadCount`; the calling thread is one of them). Two kinds of work share it, both fork and join inside one phase.

**Systems side by side.** The systems of a phase are cut into segments. Inside a segment, a system is ready when every system ordered before it has finished, and a free thread takes the ready system that comes first in dispatch order. With one thread, that rule reproduces the dispatch order exactly.

**One query across threads.** A system can split one large loop with `eachParallel`. The rows are cut into blocks of a fixed number of rows of one table, and threads take blocks from a shared counter until none is left. With these schema entries:

```
# <game>.oly
component Velocity { x: f32, y: f32 }
tag Enemy
resource Score { escaped: u32 }
```

```cpp
struct Escaped {
  oly::ecs::Entity entity;
};

void moveEnemies(oly::app::Query<oly::essentials2d::Position, const game::Velocity, oly::ecs::With<game::Enemy>> enemies, oly::app::Res<game::Score> score, const oly::app::StepInfo& step) {
  const oly::app::BlockOutputs<Escaped> escaped = enemies.eachParallel<Escaped>([&](oly::app::BlockContext<Escaped>& block, oly::ecs::Entity entity, oly::essentials2d::Position& position, const game::Velocity& velocity) {
    position.x += velocity.x * step.fixedDeltaTime;
    position.y += velocity.y * step.fixedDeltaTime;

    if (position.x < 0.0f) {
      block.output(Escaped{entity});
    }
  });

  score->escaped += escaped.count();
}
```

The callback writes only the rows of its block. Anything that would touch shared state, here the score, goes to the block's output and is handled after the loop, on one thread, in block order. The engine cannot check what a callback writes; this is the one place where the game keeps the contract by hand.

The pool has no work stealing. The work that needed threads was one large, uniform loop, which a shared counter splits well with far less concurrent code than per-thread queues. The decision is to revisit stealing when per-job timing shows threads idle behind a contended counter, or when render work brings many small uneven tasks.

`Render` and the other frame phases stay on the thread that called `frame`, because their systems call SDL, the GPU and Dear ImGui. On the web, the core runs the same scheduler on one thread.

## The same result on any thread count

A threaded run must give the same `World`, bit for bit, as a serial one: tests, replays and saves depend on it. Three rules make it so.

- **Each system records into its own buffers.** Its deferred changes and its events go to its own command buffer and event staging. When the phase ends, the engine appends them in dispatch order and flushes once, as if one thread had run the systems in order. A parallel query does the same with its blocks, in block order.
- **The order of blocks never depends on the pool.** The block size is a constant, so the list of blocks, table by table and row by row, is the same on 1 thread or 16.
- **Only a system that runs alone allocates.** Spawning reserves an entity id, and scheduling a task reserves a handle. A system that takes `Commands` or `Tasks` runs alone in its phase, at its place in the dispatch order, so ids and handles come out in the same order on any thread count. A block of a parallel query can add, remove and destroy, but not spawn; what it wants created goes to its output.

The third rule is a scheduling rule, not a registration error: a game gains no constraint from it. Its cost is that such a system never overlaps another, which matters for a phase full of them ([Cost model](cost-model.md#threads)).

## See also

- [Parallel systems](../reference/contract/parallel.md), [Engine, loop and systems in C++](../reference/cpp/engine-and-systems.md), [Queries in C++](../reference/cpp/queries.md)
- [Run systems in parallel](../how-to/run-systems-in-parallel.md)
- [Jobs](architecture/jobs.md): how the pool and the parallel query are built
