# Draw a debug overlay

[Docs](../../README.md#how-to-guides)

Show the number of enemies, the game time and the pause on the canvas while you play in the browser. It assumes a web game made by `oly new <game> --environment web` whose drawer has a `text` method ([Show the score and a HUD](score-and-hud.md)). On the desktop, the inspector shows the whole world instead: [Debug the world](../debug-the-world.md).

## 1. Count and draw in an `Extract` system

In `web/src/gameplay.ts`, inside `startGameplay`, after the other drawing systems:

```ts
engine.addSystem(Phase.Extract, "debugOverlay", (context) => {
  let enemies = 0;

  context.query({ with: [Enemy] }).eachBlock((block) => {
    enemies += block.count;
  });

  const pause = context.paused ? "  paused" : "";
  drawer.text(16, 340, `enemies ${enemies}  time ${context.time.toFixed(1)}s${pause}`);
});
```

`block.count` counts a whole table at once, so the overlay costs one call per table, not one per enemy.

## 2. Turn it off for players

Register the system only when a flag is set, for example from the page's URL in `web/src/game.ts`:

```ts
const debug = new URLSearchParams(location.search).has("debug");
```

Pass `debug` to `startGameplay` and add `debugOverlay` only when it is `true`. Open `http://localhost:8000/?debug` after `./oly run` to see it.

## See also

- [Count entities](../gameplay/count-entities.md): the same count in C++.
- [Queries in TypeScript](../../reference/typescript/queries.md): `eachBlock` and `Block`.
- [Engine and systems in TypeScript](../../reference/typescript/engine-and-systems.md): `time` and `paused` on the context.
