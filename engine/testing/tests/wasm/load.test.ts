import assert from "node:assert/strict";
import { test } from "node:test";

import { ContractError, SchemaMismatchError, loadRuntime } from "@oly/core";
import type { OlyModuleFactory } from "@oly/core";
import { componentIdOf, moduleOf } from "@oly/core/internal";

import extraActionNamespace from "../../fixture/schemas/extra_action/game.generated.js";
import extraEventNamespace from "../../fixture/schemas/extra_event/game.generated.js";
import fireAxis2dNamespace from "../../fixture/schemas/fire_axis2d/game.generated.js";
import ghostNamespace, { Ghost } from "../../fixture/schemas/ghost/game.generated.js";
import movedFieldNamespace from "../../fixture/schemas/moved_field/game.generated.js";
import positionF64Namespace from "../../fixture/schemas/position_f64/game.generated.js";
import staleTallyNamespace from "../../fixture/schemas/nested/stale_tally/game.generated.js";
import renamedFieldNamespace from "../../fixture/schemas/renamed_field/game.generated.js";
import reorderedEnumNamespace from "../../fixture/schemas/reordered_enum/game.generated.js";
import widerPingNamespace from "../../fixture/schemas/wider_ping/game.generated.js";
import game, { Bank, ItemStack, Pair } from "../../fixture/schema/game.generated.js";
import { Counter, Doubled, Inventory, Paid, Position, Wallet, fixtureFactory, loadFixture, namespaces } from "./fixture.js";

test("loads with the fixture namespaces", async () => {
  const { runtime } = await loadFixture();
  const world = runtime.createWorld();

  assert.ok(world);
  assert.equal(world.checkInvariants(), null);

  world.dispose();
});

test("a client that imports one namespace loads, while the module also declares the plugins' namespaces", async () => {
  const runtime = await loadRuntime(fixtureFactory(), [game]);
  const world = runtime.createWorld();

  assert.equal(runtime.namespaces.length, 1);
  assert.ok(componentIdOf(runtime, Position) >= 0);
  assert.throws(() => componentIdOf(runtime, Counter), (error: unknown) => error instanceof ContractError && /counting::Counter/.test(error.message));
  assert.equal(world.checkInvariants(), null);

  world.dispose();
});

test("a type names its namespace and carries the stable id of that name", () => {
  assert.equal(Counter.name, "counting::Counter");
  assert.equal(Doubled.name, "doubling::Doubled");
  assert.equal(Position.name, "game::Position");
  assert.equal(typeof Position.stableId, "bigint");
  assert.notEqual(Counter.stableId, Doubled.stableId);
});

test("the plugins' systems run inside the fixture module", async () => {
  const { runtime } = await loadFixture();
  const engine = runtime.createEngine({ fixedHz: 60 });

  engine.frame(0);

  const entity = engine.world.spawn([Counter, Doubled], { "counting::Counter": { value: 0 }, "doubling::Doubled": { value: 0 } });

  engine.frame(1 / 60);

  assert.equal(engine.world.get(entity, Counter).value, 1);
  assert.equal(engine.world.get(entity, Doubled).value, 2);

  engine.dispose();
});

test("a module without the web host's invoker is rejected at load", async () => {
  const factory = fixtureFactory();

  const withoutWebHost: OlyModuleFactory = async () => {
    const module = await factory();

    Reflect.deleteProperty(module, "_olyWebHostInstallScriptInvoker");

    return module;
  };

  await assert.rejects(
    loadRuntime(withoutWebHost, namespaces),
    (error: unknown) => error instanceof ContractError && /olyWebHostInstallScriptInvoker/.test(error.message) && /oly::web_host/.test(error.message),
  );
});

test("a type missing from the module is named", async () => {
  assert.equal(Ghost.name, "game::Ghost");

  await assert.rejects(
    loadRuntime(fixtureFactory(), [ghostNamespace]),
    (error: unknown) => error instanceof SchemaMismatchError && /game::Ghost/.test(error.message),
  );
});

test("a type with another layout is named with both sizes", async () => {
  await assert.rejects(
    loadRuntime(fixtureFactory(), [positionF64Namespace]),
    (error: unknown) => error instanceof SchemaMismatchError && /type=game::Position: size 8 and alignment 4 in WASM, size 16 and alignment 8 in TS/.test(error.message),
  );
});

test("an event missing from the module is named", async () => {
  await assert.rejects(
    loadRuntime(fixtureFactory(), [extraEventNamespace]),
    (error: unknown) => error instanceof SchemaMismatchError && /event=game::Extra/.test(error.message),
  );
});

test("an event with another size is named", async () => {
  await assert.rejects(
    loadRuntime(fixtureFactory(), [widerPingNamespace]),
    (error: unknown) => error instanceof SchemaMismatchError && /event=game::Ping/.test(error.message) && /in WASM/.test(error.message),
  );
});

test("an action missing from the module is named", async () => {
  await assert.rejects(
    loadRuntime(fixtureFactory(), [extraActionNamespace]),
    (error: unknown) => error instanceof SchemaMismatchError && /action=game::extra/.test(error.message),
  );
});

test("an action of another kind is named", async () => {
  await assert.rejects(
    loadRuntime(fixtureFactory(), [fireAxis2dNamespace]),
    (error: unknown) => error instanceof SchemaMismatchError && /action=game::fire/.test(error.message) && /kind button in WASM, kind axis2d in TS/.test(error.message),
  );
});

test("a field renamed at the same size is named with both fields", async () => {
  await assert.rejects(
    loadRuntime(fixtureFactory(), [renamedFieldNamespace]),
    (error: unknown) => error instanceof SchemaMismatchError && /type=game::Position: field 1: y f32 at 4 in WASM, z f32 at 4 in TS/.test(error.message),
  );
});

test("an enum whose values are reordered is named with both lists", async () => {
  await assert.rejects(
    loadRuntime(fixtureFactory(), [reorderedEnumNamespace]),
    (error: unknown) => error instanceof SchemaMismatchError && /enum=game::Recipe: values gear, circuit, motor in WASM, circuit, gear, motor in TS/.test(error.message),
  );
});

test("two fields swapped at the same size are named", async () => {
  await assert.rejects(
    loadRuntime(fixtureFactory(), [movedFieldNamespace]),
    (error: unknown) => error instanceof SchemaMismatchError && /type=game::Wallet: field 0: coins u64 at 0 in WASM, debt i64 at 0 in TS/.test(error.message),
  );
});

test("the fixture's structs, enums and resources load with the module", async () => {
  const runtime = await loadRuntime(fixtureFactory(), [game]);

  assert.ok(game.structs.some((struct) => struct.name === "game::ItemStack"));
  assert.ok(game.enums.some((enumeration) => enumeration.name === "game::Recipe"));
  assert.ok(game.resources.some((resource) => resource.name === "game::Bank"));
  assert.ok(runtime);
});

test("a struct of a namespace the client did not import is checked field by field", async () => {
  await assert.rejects(
    loadRuntime(fixtureFactory(), [staleTallyNamespace]),
    (error: unknown) => error instanceof SchemaMismatchError && /struct=counting::Tally: field 0: hits u32 at 0 in WASM, last entity at 0 in TS/.test(error.message),
  );
});

test("a generated layout reports the padding the module's reflection table records", async () => {
  const { runtime } = await loadFixture();
  const module = moduleOf(runtime);
  const types = [
    { type: Pair, hasPadding: true },
    { type: ItemStack, hasPadding: false },
    { type: Position, hasPadding: false },
    { type: Wallet, hasPadding: true },
    { type: Paid, hasPadding: true },
    { type: Bank, hasPadding: false },
    { type: Inventory, hasPadding: true },
  ];

  for (const { type, hasPadding } of types) {
    const index = module._olyReflectionFind(Number(type.stableId & 0xffffffffn), Number(type.stableId >> 32n)) >>> 0;
    const expectedPadding = hasPadding ? 1 : 0;

    assert.equal(type.layout.hasPadding, hasPadding, type.name);
    assert.equal(module._olyReflectionHasPadding(index), expectedPadding, type.name);
  }
});
