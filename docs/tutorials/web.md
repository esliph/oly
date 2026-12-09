# The same game in the browser

[Tutorial](README.md) · Previous: [7. Test the game](7-test-the-game.md)

## What we will build

The game of part 7, running in a browser tab. The C++ systems, the handler and the hook stay as they are and compile to WebAssembly; TypeScript binds the keys, adds the C++ systems by name, and draws on a canvas.

## Before you start

We start from the game as [part 7](7-test-the-game.md) left it, and we work in the folder that holds `<game>`. We need these tools, besides the ones of part 1:

- Emscripten, through emsdk, with its `emsdk_env.sh` loaded in the shell, so `EMSDK` is set.
- Node.js and npm.

The versions are in [The `oly` command](../reference/cli.md).

## 1. Check the tools

```sh
curl -fsSL https://github.com/esliph/oly/releases/latest/download/oly | sh -s -- doctor --environment web
```

We see one line per tool. We install what a line marks `old`, `missing` or `wrong`, until every line starts with `ok`.

## 2. Create the web game

A game runs in one environment, so the browser version is a second game, next to the first:

```sh
curl -fsSL https://github.com/esliph/oly/releases/latest/download/oly | sh -s -- new <game>-web --environment web
```

We see `created <game>-web (web, oly <version>)`. The new folder has the same `native/` as a desktop game, and a `web/` folder in place of `desktop/`: `web/src/` holds the TypeScript of the game, `web/tests/` its test.

## 3. Bring the schema and the C++ systems

```sh
cp <game>/<game>.oly <game>-web/<game>-web.oly
cp <game>/native/arena.hpp <game>/native/systems.hpp <game>/native/movement.cpp <game>/native/chase.cpp <game>/native/spawning.cpp <game>/native/combat.cpp <game>/native/flow.cpp <game>-web/native/
cd <game>-web
```

The schema replaces the one of the template. The C++ files replace its `movement.cpp` and `systems.hpp`, and add the rest. We leave `gameplay.hpp` and `gameplay.cpp` behind: on the web, TypeScript adds the systems.

The C++ files need no change. `OLY_SYSTEM`, `OLY_HANDLER` and `OLY_STATE_HOOK` register each function by its name, and TypeScript finds them by that name ([The web boundary](../explanation/web-boundary.md)).

We run `./oly build`. We see the build finish: the C++ files compile to WebAssembly, and the TypeScript of the template still compiles against the new schema.

## 4. Add the gameplay in TypeScript

We replace `web/src/gameplay.ts` with:

```ts
import { Phase } from "@oly/core";
import type { Engine, Query } from "@oly/core";

import { Position } from "../schema/essentials2d.generated.js";
import { Enemy, Health, Hit, Pickup, Player, Score, gameOver, menu, move, playing, start } from "../schema/game.generated.js";

const Width = 640;
const Height = 360;
const PlayerSize = 16;
const EnemySize = 12;
const PickupSize = 8;

export interface Drawer {
  clear(): void;
  square(x: number, y: number, size: number, color: string): void;
  text(x: number, y: number, message: string): void;
}

function drawSquares(drawer: Drawer, query: Query, size: number, color: string): void {
  query.eachBlock((block) => {
    const position = block.read(Position);

    for (let row = 0; row < block.count; ++row) {
      drawer.square(position.x.get(row), position.y.get(row), size, color);
    }
  });
}

export function startGameplay(engine: Engine, drawer: Drawer): void {
  engine.actions.bind(move, { up: "KeyW", down: "KeyS", left: "KeyA", right: "KeyD" });
  engine.actions.bind(start, "Enter");

  engine.addNativeSystem(Phase.Update, "startPlaying").inState(menu, gameOver);
  const movePlayer = engine.addNativeSystem(Phase.Update, "movePlayer").inState(playing);
  const chasePlayer = engine.addNativeSystem(Phase.Update, "chasePlayer").after(movePlayer).inState(playing);
  engine.addNativeSystem(Phase.Update, "moveEnemies").after(chasePlayer).inState(playing);
  engine.addNativeSystem(Phase.UpdateAfter, "touchEnemies").inState(playing);
  engine.addNativeSystem(Phase.UpdateAfter, "collectPickups").inState(playing);
  engine.addNativeHandler(Hit, "applyDamage");
  engine.addNativeOnEnter(playing, "startRound");

  engine.addSystem(Phase.Extract, "draw", (context) => {
    drawer.clear();
    drawSquares(drawer, context.query({ read: [Position], with: [Pickup] }), PickupSize, "#f0c83c");
    drawSquares(drawer, context.query({ read: [Position], with: [Enemy] }), EnemySize, "#e64646");
    drawSquares(drawer, context.query({ read: [Position], with: [Player] }), PlayerSize, "#ffffff");
  });

  engine.addSystem(Phase.Extract, "drawHud", (context) => {
    const player = context.query({ read: [Health, Score], with: [Player] }).trySingle();

    if (player !== null) {
      drawer.text(Width / 2, 20, `HEALTH ${player.get(Health).points}   SCORE ${player.get(Score).points}`);
    }
  });

  engine.addSystem(Phase.Extract, "drawMenu", () => drawer.text(Width / 2, Height / 2, "PRESS ENTER TO PLAY")).inState(menu);
  engine.addSystem(Phase.Extract, "drawGameOver", () => drawer.text(Width / 2, Height / 2, "GAME OVER - PRESS ENTER")).inState(gameOver);
}
```

`startGameplay` does what `addGameplay` and the draw systems of the shell do in C++:

- `engine.actions.bind` binds the keys by the names of the browser, such as `KeyW` and `Enter`.
- `addNativeSystem` adds a C++ system by its name. `.after` takes the registration of the other system, and `.inState` the states, as `.after` and `.inStates` do in C++.
- `addNativeHandler` and `addNativeOnEnter` add the handler and the hook by name.
- The `Extract` systems are TypeScript functions. A query in TypeScript visits the rows in blocks: `block.read(Position)` gives the columns of the block, and `position.x.get(row)` one value. `trySingle()` returns the one row, or `null` when there is none.
- The game draws through a `Drawer`, an interface we pass in, so the test can record what the game draws without a canvas.

`web/src/game.ts` gives `startGameplay` a `Drawer` that draws on the canvas of the page. Its `onStart` becomes:

```ts
  onStart(engine: Engine, canvas: HTMLCanvasElement): void {
    const context = canvas.getContext("2d");

    if (context === null) {
      throw new Error("the browser did not provide a 2D context for the canvas");
    }

    startGameplay(engine, {
      clear: () => context.clearRect(0, 0, canvas.width, canvas.height),
      square: (x, y, size, color) => {
        context.fillStyle = color;
        context.fillRect(x - size / 2, y - size / 2, size, size);
      },
      text: (x, y, message) => {
        context.fillStyle = "#ffffff";
        context.font = "16px monospace";
        context.textAlign = "center";
        context.fillText(message, x, y);
      },
    });
  }
```

`square` now takes the color, and `text` is new. The rest of the file stays as the template wrote it.

The test of the template records what the old `Drawer` drew, so it changes too. We replace `web/tests/smoke.test.ts` with:

```ts
import assert from "node:assert/strict";
import { test } from "node:test";
import { pathToFileURL } from "node:url";

import { loadRuntime } from "@oly/core";
import type { OlyModuleFactory } from "@oly/core";

import essentials2d, { Position } from "../schema/essentials2d.generated.js";
import game, { Player } from "../schema/game.generated.js";
import { startGameplay } from "../src/gameplay.js";
import type { Drawer } from "../src/gameplay.js";

const StepsPerSecond = 60;
const PlayerSpeed = 200;
const Tolerance = 1e-3;

interface Square {
  readonly x: number;
  readonly y: number;
  readonly size: number;
  readonly color: string;
}

/** Keeps the calls made since the last `clear`, which is what one frame drew. */
class RecordingDrawer implements Drawer {
  readonly squares: Square[] = [];
  readonly texts: string[] = [];

  clear(): void {
    this.squares.length = 0;
    this.texts.length = 0;
  }

  square(x: number, y: number, size: number, color: string): void {
    this.squares.push({ x, y, size, color });
  }

  text(_x: number, _y: number, message: string): void {
    this.texts.push(message);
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

const runtime = await loadRuntime(gameFactory(), [essentials2d, game]);

test("Enter starts a round, and holding KeyD for one second moves the player right by the player speed", () => {
  const engine = runtime.createEngine({ fixedHz: StepsPerSecond });
  const drawer = new RecordingDrawer();

  try {
    startGameplay(engine, drawer);
    engine.frame(0);
    engine.actions.buttonDown("Enter");
    engine.frame(1 / StepsPerSecond);
    engine.actions.buttonUp("Enter");
    engine.actions.buttonDown("KeyD");

    for (let step = 2; step <= StepsPerSecond + 1; ++step) {
      engine.frame(step / StepsPerSecond);
    }

    const player = engine.world.query({ with: [Player] }).single().entity;
    const position = engine.world.get(player, Position);
    assert.ok(Math.abs(position.x - (320 + PlayerSpeed)) <= Tolerance, `x is ${position.x}`);
    assert.ok(Math.abs(position.y - 180) <= Tolerance, `y is ${position.y}`);
    assert.equal(drawer.squares.length, 1);
    assert.deepEqual(drawer.texts, ["HEALTH 3   SCORE 0"]);
  } finally {
    engine.dispose();
  }
});
```

The test loads the WebAssembly module of the game in Node.js, creates an engine, and calls the same `startGameplay` as the page, with a `RecordingDrawer`. It presses `Enter` for one step, holds `KeyD` for sixty, and checks the player, the one square drawn in the last frame (the first wave comes after three seconds), and the HUD.

```sh
./oly test
```

We see the test `<target>.smoke` pass, where `<target>` is `<game>-web` with each `-` written as `_`.

## 5. Play in the browser

```sh
./oly run
```

`oly run` builds the game and serves it on port 8000. We open `http://localhost:8000` and see `PRESS ENTER TO PLAY` on the canvas. We press `Enter` and play a round as on the desktop: the same waves, the same damage, the same game over and restart. We stop the server with `Ctrl+C`.

## What we built

The same game in the browser. The schema and the C++ gameplay are shared with the desktop game unchanged; only the shell differs, written in TypeScript: it binds the keys, adds the C++ systems, the handler and the hook by name, and draws on a canvas.

- [Environments and hosts](../explanation/environments-and-hosts.md): why the same core runs on the desktop and in the browser.
- [The web boundary](../explanation/web-boundary.md): why TypeScript reads the World in blocks.
- [Schema](../explanation/schema.md): why one schema serves C++ and TypeScript.
