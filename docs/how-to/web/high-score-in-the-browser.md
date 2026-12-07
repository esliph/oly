# Save a high score in the browser

[Docs](../../README.md#how-to-guides)

Keep the best score across visits in `localStorage`, while the gameplay stays testable in Node, where there is no `localStorage`. It assumes a web game made by `oly new <game> --environment web` with a score kept in TypeScript ([Show the score and a HUD](score-and-hud.md)), and a machine with a `playing` state ([Move between menu, playing and game over](../gameplay/menu-playing-game-over.md)).

## 1. Take the storage as a parameter

In `web/src/gameplay.ts`, the gameplay depends on an interface, not on `localStorage`:

```ts
export interface BestScoreStorage {
  load(): number;
  save(value: number): void;
}
```

`startGameplay` takes it as a third parameter, `storage: BestScoreStorage`, and saves when a round ends:

```ts
engine.onExit(playing, "saveBest", () => {
  if (score.kills > storage.load()) {
    storage.save(score.kills);
  }
});
```

## 2. Pass `localStorage` in the browser

In `web/src/game.ts`, `onStart` passes an object backed by `localStorage`:

```ts
startGameplay(engine, drawer, {
  load: () => Number(localStorage.getItem("best") ?? 0),
  save: (value) => localStorage.setItem("best", String(value)),
});
```

## 3. Pass memory in tests

In `web/tests/`, a test passes an object that keeps the value in memory:

```ts
let best = 0;
const storage = { load: () => best, save: (value: number) => { best = value; } };

startGameplay(engine, drawer, storage);
```

## See also

- [Test a web game](test-a-web-game.md): inject what the browser provides.
- [States in TypeScript](../../reference/typescript/states.md): `onExit`.
- [Save and restore](../save-and-restore.md): save the whole game, not one number.
