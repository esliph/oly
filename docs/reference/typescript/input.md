# Input in TypeScript

[TypeScript client](README.md) · Contract: [Input](../contract/input.md) · C++: [Input in C++](../cpp/input.md)

The three kinds of actions, when `pressed`, `held` and `released` are true, how the axis is normalized and when input is captured are in the [contract](../contract/input.md). The examples use these entries of `game.oly`:

```
action move: axis2d
action jump: button
action aim: pointer
```

## Action kinds and ids

### `ActionKind`

```ts
type ActionKind = "button" | "axis2d" | "pointer";
```

### `ActionType`

```ts
interface ActionType<Name extends string = string, Kind extends ActionKind = ActionKind> {
  readonly kind: "action";
  readonly actionKind: Kind;
  readonly name: Name;
  readonly stableId: bigint;
}
```

An `action` of the schema, from its generated module. `actionKind` is its kind.

### `ButtonAction`, `Axis2dAction`, `PointerAction`

```ts
type ButtonAction = ActionType<string, "button">;
type Axis2dAction = ActionType<string, "axis2d">;
type PointerAction = ActionType<string, "pointer">;
```

An action of one kind. A call that takes an action of another kind does not compile; one that receives it at run time throws `ContractError` (`<operation> action=<name>: action of kind <kind>, expected <kind>`).

### `Engine.actions`

```ts
get actions(): ActionMap;
```

On `Engine` and on every context: the same `ActionMap`. Every method of the `ActionMap` throws `ContractError` after `engine.dispose()` and for an action of another runtime (`action=<name>: action does not belong to this runtime`).

## Bind buttons

### `ActionMap.bind`

```ts
bind(action: ButtonAction, button: ButtonName): void;
bind(action: Axis2dAction, binding: Axis2dBinding): void;
```

Binds a button to a button action, or four buttons to an axis action. Binding the same button, or the same four buttons, to the action again adds nothing. The binding takes effect from the next capture. A button outside the table throws `ContractError` (`bind button=<name>: button outside the W3C table`).

```ts
engine.actions.bind(jump, "Space");
engine.actions.bind(jump, "KeyW");
engine.actions.bind(move, { up: "KeyW", down: "KeyS", left: "KeyA", right: "KeyD" });
engine.actions.bind(move, { up: "ArrowUp", down: "ArrowDown", left: "ArrowLeft", right: "ArrowRight" });
```

### `Axis2dBinding`

```ts
interface Axis2dBinding {
  readonly up: ButtonName;
  readonly down: ButtonName;
  readonly left: ButtonName;
  readonly right: ButtonName;
}
```

### `ActionMap.clearBindings`

```ts
clearBindings(action: ActionType): void;
```

Removes every binding of the action.

### `ActionMap.isBound`

```ts
isBound(button: ButtonName): boolean;
```

`true` when any action has a binding that uses the button.

### `ButtonName`

```ts
type ButtonName = keyof typeof buttonUsages;
```

The names of the physical buttons: the W3C `KeyboardEvent.code` names for the keyboard, and `MouseLeft`, `MouseRight` and `MouseMiddle` for the mouse. The table is `buttonUsages`, internal to the client, in `engine/environments/web/clients/typescript/core/src/buttons.ts`, the same table as `oly::input::Key` and `MouseButton` in C++.

### `isButtonName`

```ts
function isButtonName(name: string): name is ButtonName;
```

`true` when `name` is in the table.

## Deliver host input

[`attachBrowserInput`](web-host.md#attachbrowserinput) calls these methods in the browser. A test or a replay calls them between two `frame` calls.

### `ActionMap.buttonDown` and `ActionMap.buttonUp`

```ts
buttonDown(button: ButtonName): void;
buttonUp(button: ButtonName): void;
```

Presses or releases a physical button. A button already in that state is ignored. A button outside the table throws `ContractError` (`<buttonDown|buttonUp> button=<name>: button outside the W3C table`).

### `ActionMap.pointerMove`

```ts
pointerMove(x: number, y: number): void;
```

Moves the pointer, in canvas pixels. A coordinate that is not finite throws `ContractError` (`pointerMove x=<x> y=<y>: non-finite value`).

### `ActionMap.releaseAll`

```ts
releaseAll(): void;
```

Releases every held button.

## Read actions in systems

### `ActionMap.button`

```ts
button(action: ButtonAction): ButtonState;
```

Returns the state of a button action in the current step.

### `ButtonState`

```ts
interface ButtonState {
  readonly pressed: boolean;
  readonly held: boolean;
  readonly released: boolean;
}
```

### `ActionMap.axis2d`

```ts
axis2d(action: Axis2dAction): Vector2;
```

Returns the direction of an axis action in the current step.

### `Vector2`

```ts
interface Vector2 {
  readonly x: number;
  readonly y: number;
}
```

### `ActionMap.pointer`

```ts
pointer(action: PointerAction): PointerState;
```

Returns the position of a pointer action in the current step.

### `PointerState`

```ts
interface PointerState {
  readonly x: number;
  readonly y: number;
  readonly valid: boolean;
}
```

`valid` is `false` until a pointer position has arrived.

