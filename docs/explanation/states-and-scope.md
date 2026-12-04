# States and scope

[Docs](../README.md#explanation)

A game moves between modes: a menu, a round being played, a game-over screen. Oly models them as **state machines** declared in the schema, and lets a machine own what should disappear when it changes state. This page explains why a change of state waits for the end of the step, why a game has several machines instead of one list of states, and why clean-up belongs to the machine and is never implied.

What a game relies on (one state per machine, when a change applies, the order of hooks and clean-up, systems restricted to states) is in [States](../reference/contract/states.md).

## A change waits for the end of the step

Any system, handler, task or hook can request a state, but the state does not change at the call. The request is kept, the last request of the step to a machine wins, and the change runs once, after the step's phases and events. A system restricted to `playing` therefore never sees the game half in `playing` and half in `gameOver`: every system of a step runs under the same states.

A request made inside an enter or exit hook waits for the next step. That keeps a step from running a loop of changes, each triggering the next.

Requesting the state a machine is already in is a full change: it exits, cleans up and enters again. Restarting a round is that request, and needs no special case.

## Several machines

A game declares as many machines as it needs, and each is in one state at a time. A machine can be bound under a state of another machine: it exists only while its parent is in that state, starts in its first state when the parent enters, and stops when the parent leaves. A machine bound under no state is a root and starts in its first state on the first `frame`.

One flat list of states was the first design, and it broke with plugins. A plugin that brings its own states (a wave plugin with `intermission` and `assault`) would replace the game's states, or need to name them. With machines, the plugin owns its machine and never names the game's; the game binds the plugin's machine under its own `playing`, and the waves start and stop with the round.

A system restricted to states keeps one bit mask per machine it names, which is why a machine has at most 32 states. Requesting a state is a write of that machine's request, so two systems that request states of different machines do not conflict ([Parallel systems](parallel-systems.md)).

## Why states own the clean-up

When a round ends, the enemies, bullets and pickups of the round must go, and the timer that spawns waves must stop. Without help, every game writes that reset by hand and forgets one kind of entity.

Oly lets a machine own it. A game **scopes** an entity or a scheduled task to a machine with `scopeTo`. When that machine changes state, or stops because its parent left, the engine destroys the entities scoped to it and cancels the tasks scoped to it, running their discard. "Play again" is then a state request: the old round's entities and timers are gone before the new round's enter hooks run, and there is no reset code.

Scope is explicit. Nothing is scoped by default; an entity or a task stays until the game destroys or cancels it, or scopes it. An earlier design scoped everything spawned while a state was active, with a way to opt out. With several machines that default has no good answer to "scoped to which machine?", and an implicit rule that destroys entities is the kind a game discovers by losing one. A call that names the machine says what dies with what.

## How scope is stored

Each machine has a **scope tag**, a tag generated with the machine. Scoping an entity adds the tag; clean-up runs a query over the tag and destroys what it finds. The engine keeps no list of scoped entities, which would grow with every bullet and need compaction, and the clean-up is a query like any other.

The cost is in the archetypes. An entity with the tag lives in a different table from the same entity without it, so a game that scopes some entities of a combination and not others has twin archetypes. The tag is part of the schema, so a save holds it and a restored world keeps its scope ([Save and reflection](save-and-reflection.md)).

Two `Engine`s on one `World` share each machine's tag: a change of state in one cleans up the entities the other scoped to the same machine.

## See also

- [States](../reference/contract/states.md), [States in C++](../reference/cpp/states.md)
- [Menu, playing and game over](../how-to/gameplay/menu-playing-game-over.md), [Restart the game](../how-to/gameplay/restart-the-game.md)
- [Game clock](game-clock.md): tasks scoped to a machine
