# Input

[Reference](../../README.md#reference) · Why: [Input](../../explanation/input.md)

The three kinds of actions, when each value is true, and when the engine captures the input. The calls: [Input in C++](../cpp/input.md), [Input in TypeScript](../typescript/input.md).

## The three kinds of actions

| Kind | Value | Bound to |
|---|---|---|
| `button` | `pressed`, `held`, `released` | any number of physical buttons |
| `axis2d` | `x` and `y`, each -1, 0 or 1, or ±0.70710678 on a diagonal | any number of groups of four buttons: up, down, left, right |
| `pointer` | `x`, `y` and `valid` | nothing: it follows the pointer the host delivers |

- An action has one kind. Reading it as another kind, and binding it with a binding of another kind, are contract errors.
- An action id is given by its qualified name, once per process, from 1. It is the same in every `Engine` of the process and is not for persisting.
- An `Engine` reads only the actions it declares; any other call with an undeclared action, and any call with the id 0 (a handle read before it was resolved), is a contract error. Declaring an action inside `frame` is a contract error.

## When input is captured

- The host delivers input between two `frame` calls: button down, button up, pointer move, release all.
- The engine captures it once per fixed step, in stage 1, paused steps included ([The loop](loop.md#the-fixed-step)). Every task, system, handler and hook of that step reads the same values.
- The extraction phases read the values of the last step captured, so in a frame with no step they read those of an earlier frame. A render phase reads input as [`LateActions`](../cpp/engine-and-systems.md#lateactions), captured again on every frame.
- Input delivered during a frame is captured by the next step.

## When a button action is true

A capture replays every button change delivered since the previous capture, in order, and sets:

| Value | True when |
|---|---|
| `pressed` | the action went from no bound button down to one down during this capture |
| `released` | the action went from one bound button down to none down during this capture |
| `held` | a bound button is down at the end of this capture |

- A press and a release between two captures give `pressed` and `released` in the same step, and `held` `false`.
- A button down that is already down, and a button up that is not down, are ignored: key repeat gives one `pressed`.
- Release all releases every button that is down: each held action shows `released` at the next capture. Hiding the `Engine` and a restore release all.

## The 2D axis

- `x` is right minus left, `y` is down minus up: `y` grows toward the bottom of the screen.
- A side counts when any of its bound buttons is down, in any group of the action.
- When `x` and `y` are both non-zero, both are multiplied by 0.70710678.

| Buttons down | Value |
|---|---|
| right | `x: 1, y: 0` |
| up | `x: 0, y: -1` |
| up and right | `x: 0.70710678, y: -0.70710678` |
| left and right | `x: 0, y: 0` |

## The pointer

- `x` and `y` are the last position the host delivered, in the host's units.
- `valid` is `false` until the first position arrives, then stays `true`.

## Bindings

- A binding changes at any time, inside a step too, and takes effect from the next capture.
- Binding a button again to the same action, or the same group of four to the same axis, does nothing.
- An action bound to a button that is already down shows `held` from the next capture, with no `pressed`.
- A button with usage 0 is a contract error.
