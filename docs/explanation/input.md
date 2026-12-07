# Input

[Docs](../README.md#explanation)

Gameplay never reads a key. It reads **actions**, such as `move`, `aim` or `shoot`, declared in the schema, and the game binds physical buttons to them. This page explains why the engine puts that layer between the keyboard and the systems, why input is captured once per step, and why the host only pushes events.

What a game relies on (the three kinds of actions, when `pressed`, `held` and `released` are true, when input is captured) is in [Input](../reference/contract/input.md).

## Why actions instead of keys

A system that tests `Key::Space` has hard-coded a control scheme. A system that reads the `jump` action does not know which key, how many keys or which device produced it, so the same code serves:

- rebinding, by changing a table instead of the systems ([Rebind a key](../how-to/gameplay/rebind-a-key.md));
- several buttons for one action, such as the arrows and WASD;
- a test, a replay or a touch overlay, which push the same input calls a window does.

Actions are typed by kind: a button, a 2D axis or a pointer. The C++ handles are distinct types, so reading an axis as a button does not compile. The schema declares the actions, so a plugin can declare its own (a camera plugin declares `pan`), and the game binds keys to any action, its own or a plugin's.

## Keys are physical positions

A key is identified by where it sits on the keyboard, not by the letter printed on it: the W3C `KeyboardEvent.code`, not `key`. WASD stays under the same fingers on AZERTY, Dvorak or any other layout, which is what movement keys are for.

The engine encodes a physical button as a USB HID usage, page and usage in one 32-bit number. Those values are the same as SDL scancodes, so the native host forwards a scancode with no translation table, and the browser host maps `code` names to the same numbers.

## Captured once per step

The host can deliver input at any time, between frames or in the middle of one. The engine queues the edges and turns them into action state once per fixed step, at its start, before any system runs. Every system and handler of a step then reads the same values, whatever order they run in and whatever thread they run on.

Capturing per step, and not per frame, also keeps a quick tap from being lost. A key pressed and released between two steps shows up in the next step as both pressed and released. It may never show as held, which is why one-shot actions read `pressed` and continuous ones read `held`.

Capture runs while the game is paused, so a paused game can still read the key that resumes it.

## The host only pushes

The core never asks the host about input. The host calls `buttonDown`, `buttonUp`, `pointerMove` and `releaseAll` as things happen, and the core decides what they mean. Keyboard auto-repeat is ignored in the core, so the host filters nothing. When the window or the tab loses focus, a key release may never arrive, so the host calls `releaseAll`; when the game is hidden, the engine releases everything itself.

Input lives in its own module, `input`, which knows neither the ECS nor the `Engine`. The edge rules (what a tap shorter than a step looks like, what auto-repeat does) are tested on their own, with no loop and no `World`.

## Actions and declared access

Inside a system, the action map is a resource: `Res<const oly::input::ActionMap>` to read the actions, `Res<oly::input::ActionMap>` to rebind them. Rebinding is a write, so it takes part in the conflict check like any other write, and two systems that rebind and read in the same phase need an order between them ([Parallel systems](parallel-systems.md)).

## See also

- [Input](../reference/contract/input.md), [Input in C++](../reference/cpp/input.md)
- [`input`: actions](architecture/input.md): how the module is built
