import assert from "node:assert/strict";
import { test } from "node:test";

import { ContractError, entityGeneration, entityIndex } from "@oly/core";
import type { World } from "@oly/core";

import { Enemy, Inventory, Mixed, Player, Position, Recipe, Velocity, Wallet, bytesOfComponent, loadFixture } from "./fixture.js";

const { runtime, fixture } = await loadFixture();

function withWorld(body: (world: World) => void): void {
  const world = runtime.createWorld();

  try {
    body(world);

    assert.equal(world.checkInvariants(), null);
  } finally {
    world.dispose();
  }
}

test("spawn with values and get", () => {
  withWorld((world) => {
    const entity = world.spawn([Player, Position, Velocity], { "game::Position": { x: 1.5, y: -2 } });

    assert.deepEqual(world.get(entity, Position), { x: 1.5, y: -2 });
    assert.deepEqual(world.get(entity, Velocity), { x: 0, y: 0 });
    assert.ok(world.has(entity, Player));
    assert.equal(world.has(entity, Enemy), false);
  });
});

test("partial set", () => {
  withWorld((world) => {
    const entity = world.spawn([Position], { "game::Position": { x: 1.5, y: -2 } });

    world.set(entity, Position, { y: 7 });

    assert.deepEqual(world.get(entity, Position), { x: 1.5, y: 7 });
  });
});

test("add of a tag, add that assigns, remove", () => {
  withWorld((world) => {
    const entity = world.spawn([Position]);

    world.add(entity, Enemy);

    assert.ok(world.has(entity, Enemy));

    world.add(entity, Velocity, { x: 3, y: 4 });
    world.add(entity, Velocity, { x: 5, y: 6 });

    assert.deepEqual(world.get(entity, Velocity), { x: 5, y: 6 });

    world.remove(entity, Enemy);
    world.remove(entity, Velocity);

    assert.equal(world.has(entity, Enemy), false);
    assert.equal(world.has(entity, Velocity), false);
    assert.deepEqual(world.get(entity, Position), { x: 0, y: 0 });
  });
});

test("destroy and slot reuse", () => {
  withWorld((world) => {
    const entity = world.spawn([Position]);

    world.destroy(entity);

    assert.equal(world.isAlive(entity), false);

    const reused = world.spawn([Position]);

    assert.equal(entityIndex(reused), entityIndex(entity));
    assert.equal(entityGeneration(reused), entityGeneration(entity) + 1);
  });
});

test("Mixed matches C++", () => {
  withWorld((world) => {
    const other = world.spawn([Player]);
    const entity = world.spawn([Mixed], { "game::Mixed": { a: 200, b: 1.5, c: -3, owner: other } });

    assert.deepEqual(world.get(entity, Mixed), { a: 200, b: 1.5, c: -3, owner: other });
    assert.equal(
      fixture.fixtureMixedChecksum(world.handle, entityIndex(entity), entityGeneration(entity)),
      200 + 1.5 - 3 + entityIndex(other) + entityGeneration(other),
    );
  });
});

test("value written by TS is seen by C++", () => {
  withWorld((world) => {
    for (const x of [1, 2, 3]) {
      world.spawn([Position], { "game::Position": { x } });
    }

    assert.equal(fixture.fixtureSumPositionX(world.handle), 6);
  });
});

test("contract errors", () => {
  withWorld((world) => {
    const dead = world.spawn([Position]);

    world.destroy(dead);

    for (const [operation, action] of [
      ["get", () => world.get(dead, Position)],
      ["set", () => world.set(dead, Position, { x: 1 })],
      ["destroy", () => world.destroy(dead)],
      ["add", () => world.add(dead, Velocity)],
      ["remove", () => world.remove(dead, Position)],
    ] as const) {
      assert.throws(
        action,
        (error: unknown) => error instanceof ContractError && error.message.includes("e=") && error.message.includes(operation),
        operation,
      );
    }

    const alive = world.spawn([Position]);

    assert.throws(
      () => world.get(alive, Velocity),
      (error: unknown) => error instanceof ContractError && error.message.includes("type=game::Velocity"),
    );

    assert.throws(() => world.set(alive, Velocity, { x: 1 }), ContractError);
    assert.throws(() => world.spawn([Position], { "game::Velocity": { x: 1 } } as never), ContractError);
    assert.throws(() => world.spawn([Position], { "game::Position": { z: 1 } } as never), ContractError);

    assert.ok(world.spawn([Position]));
  });
});

test("dispose", () => {
  const world = runtime.createWorld();

  world.dispose();

  assert.throws(() => world.spawn([Position]), ContractError);
});

test("a u64 above 2^53, an i64 below zero and a struct round-trip through add and get", () => {
  withWorld((world) => {
    const entity = world.spawn([Wallet], { "game::Wallet": { coins: 2n ** 64n - 1n, debt: -(2n ** 62n), pair: { small: 7, large: 70000 } } });

    const wallet = world.get(entity, Wallet);

    assert.equal(wallet.coins, 2n ** 64n - 1n);
    assert.equal(wallet.debt, -(2n ** 62n));
    assert.deepEqual(wallet.pair, { small: 7, large: 70000 });
  });
});

test("an array value shorter than its field writes zero for the rest, and a longer one is refused", () => {
  withWorld((world) => {
    const entity = world.spawn([Inventory], { "game::Inventory": { slots: [{ item: 1, count: 2 }], recipe: Recipe.values.motor } });

    const inventory = world.get(entity, Inventory);

    assert.equal(inventory.slots.length, 16);
    assert.deepEqual(inventory.slots[0], { item: 1, count: 2 });
    assert.deepEqual(inventory.slots[15], { item: 0, count: 0 });
    assert.equal(inventory.recipe, 2);

    assert.throws(
      () => world.set(entity, Inventory, { slots: Array.from({ length: 17 }, () => ({ item: 0, count: 0 })) }),
      (error: unknown) => error instanceof ContractError && /type=game::Inventory/.test(error.message) && /slots/.test(error.message),
    );
  });
});

test("a write leaves the padding of a struct zero", () => {
  withWorld((world) => {
    const entity = world.spawn([Wallet], { "game::Wallet": { pair: { small: 255, large: 1 } } });

    const bytes = bytesOfComponent(runtime, world, entity, Wallet);

    const pair = Wallet.layout.fields[2]!;

    assert.deepEqual([...bytes.subarray(pair.offset + 1, pair.offset + 4)], [0, 0, 0]);
  });
});

test("a set with an unknown nested field is refused naming the component and leaves the stored bytes untouched", () => {
  withWorld((world) => {
    const stored = { coins: 5n, debt: -3n, pair: { small: 7, large: 70000 }, crew: [0, 0] };
    const entity = world.spawn([Wallet], { "game::Wallet": { coins: 5n, debt: -3n, pair: { small: 7, large: 70000 } } });
    const before = world.get(entity, Wallet);

    assert.throws(
      () => world.set(entity, Wallet, { pair: { smal: 1 } } as never),
      (error: unknown) => error instanceof ContractError && /^set e=\S+ type=game::Wallet: /.test(error.message) && /smal/.test(error.message),
    );

    assert.deepEqual(world.get(entity, Wallet), before);
    assert.deepEqual(world.get(entity, Wallet).pair, stored.pair);
  });
});

test("a set with a bad element of an array of structs leaves the elements before it untouched", () => {
  withWorld((world) => {
    const entity = world.spawn([Inventory], { "game::Inventory": { slots: [{ item: 1, count: 2 }, { item: 3, count: 4 }] } });
    const before = world.get(entity, Inventory);

    assert.throws(
      () => world.set(entity, Inventory, { slots: [{ item: 9, count: 9 }, { itm: 1 }] } as never),
      (error: unknown) => error instanceof ContractError && /type=game::Inventory/.test(error.message) && /itm/.test(error.message),
    );

    assert.deepEqual(world.get(entity, Inventory), before);
  });
});

test("an enum value that is not an index of the enum is refused by add, and a valid one is stored", () => {
  withWorld((world) => {
    const entity = world.spawn([Position]);

    for (const invalid of [3, 300, -1, 1.5]) {
      assert.throws(
        () => world.add(entity, Inventory, { recipe: invalid }),
        (error: unknown) => error instanceof ContractError && /^add e=\S+ type=game::Inventory: /.test(error.message) && /recipe/.test(error.message),
      );
    }

    assert.equal(world.has(entity, Inventory), false);

    world.add(entity, Inventory, { recipe: 2 });

    assert.equal(world.get(entity, Inventory).recipe, 2);
  });
});

test("an invalid enum value in a set leaves the component untouched", () => {
  withWorld((world) => {
    const entity = world.spawn([Inventory], { "game::Inventory": { recipe: Recipe.values.circuit, seed: 9n } });

    assert.throws(
      () => world.set(entity, Inventory, { seed: 1n, recipe: 7 }),
      (error: unknown) => error instanceof ContractError && /^set e=\S+ type=game::Inventory: /.test(error.message) && /recipe/.test(error.message),
    );

    assert.equal(world.get(entity, Inventory).recipe, 1);
    assert.equal(world.get(entity, Inventory).seed, 9n);
  });
});
