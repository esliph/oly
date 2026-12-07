# The web host in TypeScript

[TypeScript client](README.md) · Contract: [The loop](../contract/loop.md) · Desktop: [Native host](../native-host.md)

The package `@oly/web-host` is the web host: it loads the WASM module, drives the loop in a browser tab and delivers keyboard and mouse input to the engine. A game derives `Game` and starts with `runGame`, as the [game template](../game-template.md) does. `runGame` calls the three other functions; a game that drives the loop itself calls them directly.

```ts
import { attachBrowserInput, Game, moduleFactoryFromUrl, runGame, runInBrowser } from "@oly/web-host";
```

## `Game`

```ts
abstract class Game {
  readonly options: GameOptions;
  protected constructor(options: GameOptions);
  abstract onStart(engine: Engine, canvas: HTMLCanvasElement): void;
}
```

The class a game derives. The constructor passes the options to `super`; the class holds the game's own state. `runGame` calls `onStart` once, on an engine with its plugins installed, before the first frame. `onStart` is synchronous: `runGame` does not await it. It receives the canvas, not a drawing context.

```ts
class MyGame extends Game {
  constructor() {
    super({ canvas: "game", module: "./<game>.mjs", namespaces: [essentials2d, game], width: 640, height: 360 });
  }

  onStart(engine: Engine, canvas: HTMLCanvasElement): void {
    const context = canvas.getContext("2d");

    if (context === null) {
      throw new Error("the browser did not provide a 2D context for the canvas");
    }

    startGameplay(engine, context);
  }
}
```

## `GameOptions`

```ts
interface GameOptions {
  readonly canvas: string | HTMLCanvasElement;
  readonly module: string | URL;
  readonly namespaces: readonly Namespace[];
  readonly width?: number;
  readonly height?: number;
  readonly engine?: EngineConfig;
}
```

| Field | Meaning |
|---|---|
| `canvas` | the `<canvas>` element, or the `id` of one in the page |
| `module` | the URL of the game's `.mjs`, relative to the page |
| `namespaces` | the generated namespaces the game uses: its own, and each plugin's whose entries it names ([`loadRuntime`](schema.md#loadruntime)) |
| `width`, `height` | when given, the size of the canvas in pixels; otherwise the canvas keeps its own |
| `engine` | the [`EngineConfig`](engine-and-systems.md#engineconfig) for `createEngine` |

## `runGame`

```ts
function runGame(game: Game): Promise<BrowserGame>;
```

Starts the game. In this order, it:

1. Finds the canvas. An `id` that finds nothing, or finds an element that is not a `<canvas>`, rejects with `Error` `canvas with id "<id>" not found on the page`. It sets `width` and `height`, when given.
2. Loads the runtime with `moduleFactoryFromUrl(options.module)` and `loadRuntime(…, options.namespaces)`, then calls `createEngine(options.engine)`.
3. Calls `game.onStart(engine, canvas)`.
4. Calls `attachBrowserInput(engine, canvas)`, then starts the loop with `runInBrowser`.
5. Resolves with a `BrowserGame`.

When a step throws or rejects, `runGame` undoes what it did (stops the loop, detaches the input, disposes the engine, in that order), writes `Error starting the game: <message>` into the page (`document.body.textContent`) and rejects with the same value. It does not log; the browser reports the unhandled rejection in the console.

```ts
void runGame(new MyGame());
```

## `BrowserGame`

```ts
interface BrowserGame {
  readonly engine: Engine;
  stop(): void;
}
```

What `runGame` resolves with. `stop()` stops the loop, detaches the input and disposes the engine; a second call does nothing. Called during a frame (from a system, a handler, a hook or a task), it throws `ContractError` (`stop: game in frame; stop after the frame`) and the game keeps running. An exception in a frame does not block a later `stop()`.

## `moduleFactoryFromUrl`

```ts
function moduleFactoryFromUrl(url: string | URL): OlyModuleFactory;
```

Returns the factory that `loadRuntime` takes. `url` is the `.mjs` the build wrote for the game, relative to the page when the page has a `location`. The `.wasm` is fetched from the folder of the `.mjs`. Nothing loads until `loadRuntime` calls the factory. The factory rejects with `Error` when the `.mjs` has no Emscripten factory as its default export (`<href>: the module does not export an Emscripten factory as default`).

```ts
const runtime = await loadRuntime(moduleFactoryFromUrl("./<game>.mjs"), [essentials2d, game]);
```

## `runInBrowser`

```ts
function runInBrowser(target: FrameTarget): BrowserLoop;
```

Runs the loop of an engine in the tab: it calls `target.frame(seconds)` on every `requestAnimationFrame`, with the time of the frame in seconds, and `target.setHidden(document.hidden)` on every `visibilitychange`. When the document is already hidden, it calls `setHidden(true)` at once. It requests the next animation frame before it calls `frame`, so an exception in a frame reaches the browser console and the loop goes on.

### `FrameTarget`

```ts
interface FrameTarget {
  frame(nowSeconds: number): void;
  setHidden(hidden: boolean): void;
}
```

What `runInBrowser` drives. An `Engine` is a `FrameTarget`.

### `BrowserLoop`

```ts
interface BrowserLoop {
  stop(): void;
}
```

`stop()` cancels the pending animation frame and removes the visibility listener. A second call does nothing.

## `attachBrowserInput`

```ts
function attachBrowserInput(target: InputTarget, canvas: InputCanvas): BrowserInput;
```

Delivers the page's keyboard and mouse to the action map of `target` ([Input in TypeScript](input.md)).

| Event | What the host does |
|---|---|
| `keydown`, `keyup` on the window | calls `buttonDown` or `buttonUp` with the key's `code`; a `code` outside the [button table](input.md#buttonname) is ignored |
| `keydown` of a bound button | calls `preventDefault`; an unbound key keeps its browser behaviour |
| `pointerdown` on the canvas | moves the pointer, then presses the mouse buttons in `PointerEvent.buttons`; a press counts only on the canvas |
| `pointermove` on the window | moves the pointer; presses a button held while the pointer is inside the canvas, and releases the buttons no longer down |
| `pointerup` on the window | releases the mouse buttons no longer down, anywhere in the window |
| `pointercancel` on the window | releases every held mouse button |
| `contextmenu` on the canvas | calls `preventDefault` only when `MouseRight` is bound |
| `blur` on the window | calls `releaseAll` |

The pointer position is in canvas pixels: it follows the CSS scaling of the canvas. While the canvas has no size on the page, `pointerdown` and `pointermove` do not move the pointer, and `pointerdown` presses nothing.

### `InputTarget`

```ts
interface InputTarget {
  readonly actions: Pick<ActionMap, "buttonDown" | "buttonUp" | "pointerMove" | "releaseAll" | "isBound">;
}
```

What `attachBrowserInput` delivers to. An `Engine` is an `InputTarget`.

### `InputCanvas`

```ts
interface InputCanvas {
  readonly width: number;
  readonly height: number;
  getBoundingClientRect(): { left: number; top: number; width: number; height: number };
  addEventListener(type: "pointerdown" | "contextmenu", listener: (event: PointerInput) => void): void;
  removeEventListener(type: "pointerdown" | "contextmenu", listener: (event: PointerInput) => void): void;
}
```

The members of the canvas that `attachBrowserInput` uses. An `HTMLCanvasElement` is an `InputCanvas`.

### `BrowserInput`

```ts
interface BrowserInput {
  detach(): void;
}
```

`detach()` removes every listener. A second call does nothing.
