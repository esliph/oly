# Test a web game

[Docs](../../README.md#how-to-guides)

Run the real game, with its real WASM, in Node: you choose the time, press the keys and read the world, with no browser. This page assumes a web game made by `oly new <game> --environment web`, whose first test is `web/tests/smoke.test.ts`, and gameplay that keeps the DOM out of `startGameplay(engine, drawer)`, as the template does.

## 1. Inject what the browser provides

`startGameplay` registers systems, handlers and hooks, and takes everything from outside as a parameter. The template passes the drawer; the class in `web/src/game.ts` is the only code that touches the canvas. Give anything else that reads the clock, the storage or a random source the same treatment: a parameter such as `random: () => number`, which `game.ts` fills with `Math.random` and a test with a function that cycles over fixed values:

```ts
function sequence(values: readonly number[]): () => number {
  let index = 0;

  return () => values[index++ % values.length]!;
}
```

## 2. Write a harness

Put the shared setup in `web/tests/harness.ts`; it calls `startGameplay` with the template's parameters, so add yours to that call. It loads the runtime once, creates one `Engine` per test, steps it one fixed step at a time, checks the world after each step and frees the WASM memory even when an assertion fails:

```ts
import { pathToFileURL } from "node:url";

import { loadRuntime } from "@oly/core";
import type { ButtonName, Engine, OlyModuleFactory, Runtime, SchemaType } from "@oly/core";

import essentials2d from "../schema/essentials2d.generated.js";
import game from "../schema/game.generated.js";
import { startGameplay } from "../src/gameplay.js";
import type { Drawer } from "../src/gameplay.js";

const StepsPerSecond = 60;

interface Square {
  readonly x: number;
  readonly y: number;
  readonly size: number;
}

/** Keeps the calls made since the last `clear`, which is what one frame drew. */
export class RecordingDrawer implements Drawer {
  readonly squares: Square[] = [];

  clear(): void {
    this.squares.length = 0;
  }

  square(x: number, y: number, size: number): void {
    this.squares.push({ x, y, size });
  }
}

function gameFactory(): OlyModuleFactory {
  const modulePath = process.env.OLY_GAME_MODULE;

  if (!modulePath) {
    throw new Error("set OLY_GAME_MODULE to the path of the game's .mjs (ctest already does this)");
  }

  return async () => {
    const loaded: { default: OlyModuleFactory } = await import(pathToFileURL(modulePath).href);

    return loaded.default();
  };
}

export function loadGame(): Promise<Runtime> {
  return loadRuntime(gameFactory(), [essentials2d, game]);
}

export interface GameTest {
  readonly engine: Engine;
  readonly drawer: RecordingDrawer;
  step(count?: number): void;
  tap(button: ButtonName): void;
  count(...types: SchemaType[]): number;
}

export function withGame(runtime: Runtime, body: (game: GameTest) => void): void {
  const engine = runtime.createEngine({ fixedHz: StepsPerSecond });
  const drawer = new RecordingDrawer();
  let stepNumber = 0;

  startGameplay(engine, drawer);
  engine.frame(0);

  const game: GameTest = {
    engine,
    drawer,
    step(count = 1) {
      for (let index = 0; index < count; ++index) {
        ++stepNumber;
        engine.frame(stepNumber / StepsPerSecond);

        const broken = engine.world.checkInvariants();

        if (broken !== null) {
          throw new Error(`invariant broken at step ${stepNumber}: ${broken}`);
        }
      }
    },
    tap(button) {
      engine.actions.buttonDown(button);
      engine.actions.buttonUp(button);
      game.step();
    },
    count(...types) {
      let total = 0;

      engine.world.query({ with: types }).eachBlock((block) => {
        total += block.count;
      });

      return total;
    },
  };

  try {
    body(game);
  } finally {
    engine.dispose();
  }
}
```

The first `frame` only records the time; with `fixedHz: 60`, each later call at `stepNumber / 60` runs exactly one fixed step ([The loop](../../reference/contract/loop.md)).

## 3. Write the tests

Put each test file in `web/tests/`, named `*.test.ts`:

```ts
import assert from "node:assert/strict";
import { test } from "node:test";

import { Position } from "../schema/essentials2d.generated.js";
import { Player } from "../schema/game.generated.js";
import { loadGame, withGame } from "./harness.js";

const PlayerSpeed = 200;
const Tolerance = 1e-3;

const runtime = await loadGame();

test("the game starts with one player and draws one square", () => {
  withGame(runtime, (game) => {
    game.step();

    assert.equal(game.count(Player), 1);
    assert.equal(game.drawer.squares.length, 1);
  });
});

test("holding KeyD for one second moves the player right by the player speed", () => {
  withGame(runtime, (game) => {
    game.engine.actions.buttonDown("KeyD");
    game.step(60);

    const player = game.engine.world.query({ with: [Player] }).single().entity;
    const position = game.engine.world.get(player, Position);

    assert.ok(Math.abs(position.x - (320 + PlayerSpeed)) <= Tolerance, `x is ${position.x}`);
  });
});
```

Between frames, `engine.world` accepts direct changes, so a test places entities where it needs them:

```ts
game.engine.world.spawn([Player, Position], { "essentials2d::Position": { x: 100, y: 100 } });
```

An entity spawned this way is unscoped and survives a state change: destroy it yourself when a later part of the test changes state.

Input in a test:

| You want | Do |
|---|---|
| a short press | `buttonDown` and `buttonUp`, then one step: the step sees `pressed` and `released` |
| a hold | `buttonDown`, step N times, `buttonUp` |
| aim | `engine.actions.pointerMove(x, y)` before the step |
| the tab hidden | `engine.setHidden(true)`, or `engine.actions.releaseAll()` |

## 4. Run the tests

`cmake/game.cmake` already registers the ctest test `<target>.smoke`, which runs `node --test web/dist/tests/` with `OLY_GAME_MODULE` set, and `web/tests/tsconfig.json` compiles the tests there. Run:

```sh
./oly test
```

`oly test` builds the game, compiles the TypeScript and runs ctest. To run only the tests whose name matches, use ctest on the build `oly test` left:

```sh
ctest --test-dir build/cmake -R '^<target>\.'
```

`<target>` is the game name with `-` replaced by `_`. After `./oly test --docker`, the build is `build/cmake-docker`.

## See also

- [Test a desktop game](../test-a-desktop-game.md): C++ systems with no WASM and no TypeScript.
- [Debug the world](../debug-the-world.md): what `checkInvariants` reports.
- [Input](../../reference/contract/input.md): when a step sees a button.
- [The web host in TypeScript](../../reference/typescript/web-host.md) and [The game template](../../reference/game-template.md): the files of the smoke test.
- [The web boundary](../../explanation/web-boundary.md): why the WASM is driven by block.
