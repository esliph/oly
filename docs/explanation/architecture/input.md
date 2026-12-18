# `input`: actions

[Docs](../../README.md#explanation) · [Oly architecture](README.md)

Code in `engine/runtime/input/`. Spec: `docs/superpowers/specs/2026-11-09-game-engine-design.md`, §4.5. What a game relies on is in [Input](../../reference/contract/input.md); why the engine reads actions instead of keys is in [Input](../input.md).

`oly::input::ActionMap` knows neither the ECS nor the `Engine`, and `input` depends only on `core`. The edge rules are therefore testable with no loop and no `World`, and the boundary lint keeps `input` from depending on the ECS.

- **Actions**: button, 2D axis and pointer, with a dense per-process `ActionId` and typed handles (`ButtonAction`, `Axis2dAction`, `PointerAction`): reading an axis as a button does not compile. A schema action's handle resolves its qualified name when the program starts, so a plugin's generated header does not depend on a game's install order; the `Engine` declares the actions of its schema in `declareSchema`.
- **Physical buttons**: `PhysicalButton` is a USB HID usage, `(page << 16) | usage`. Keyboard is page `0x07`, mouse is page `0x09`. The identity is the physical position of the key (the W3C `KeyboardEvent.code`), and the values are the same as SDL scancodes, so the native host needs no translation table.
- **Host input**: `buttonDown`, `buttonUp`, `pointerMove` and `releaseAll`, at any time. Edges go into a queue with no limit: only human events fill it, and every capture empties it. Auto-repeat and a `keyup` that arrives after a `releaseAll` are ignored.
- **Capture**: once per fixed step, also while paused, in `Engine::captureActions`. Edges become `pressed` and `released` for a single step; a tap shorter than a step shows up as both. The axis normalizes the diagonal and has `y` pointing down, like the canvas.
- **Bindings**: can change at any time; the change takes effect on the next capture. In a system, rebinding is a write of the `ActionMap` resource and reading is a read, so both take part in the conflict check.
- **Snapshot**: `ActionState { float x; float y; uint32_t flags; }`, 12 B per `ActionId`, from 0 to the highest declared (an undeclared slot is zero). Its address is stable in the `OlyEngine`, so the TS client reads the actions through heap views, without crossing the boundary ([capi.md](capi.md)).

The host is not a platform interface: the core never asks the host anything, it only receives the events the host pushes. On the desktop, `oly::native_host` translates SDL events; the `Window` frame resource of the `Engine` offers each SDL event to its event filters before the action map. The pointer reaches the logical area through `app::letterbox` of the window's pixel size and logical size and through the pixel density, so the picture and the pointer agree to the pixel ([Host devices](host-devices.md)). In the browser, `attachBrowserInput` does the pushing ([TypeScript packages](ts-packages.md#olyweb-host)).
