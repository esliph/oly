import assert from "node:assert/strict";
import { test } from "node:test";

import type { ValueOf } from "@oly/core";
import { actionType, arrayOf, componentType, enumType, eventType, machineType, namespaceOf, resourceType, stateType, structType, tagType } from "@oly/core/generated";

const P = componentType("game::P", 0xc7d7733e816d2975n, { a: "u8", b: "f64" }, { size: 16, alignment: 8, hasPadding: true, offsets: { a: 0, b: 8 } });
const T = tagType("game::T", 0xc7d76f3e816d22a9n);
const E = eventType("game::E", 0xc7d75e3e816d05c6n, { target: "entity", amount: "f32" }, { size: 12, alignment: 4, hasPadding: false, offsets: { target: 0, amount: 8 } });
const go = actionType("game::go", 0xff87cd35ebdf609dn, "button");
const game = machineType("game::game", 0x1111111111111111n, ["game::menu", "game::playing"]);
const menu = stateType("game::menu", 0x3824c4d7f1889b98n, game, 0);
const playing = stateType("game::playing", 0x2222222222222222n, game, 1);

test("componentType builds the layout in field order from the generator's offsets", () => {
  assert.deepEqual(P.layout, {
    size: 16,
    alignment: 8,
    hasPadding: true,
    fields: [
      { name: "a", spec: "u8", offset: 0 },
      { name: "b", spec: "f64", offset: 8 },
    ],
  });

  assert.ok(Object.isFrozen(P));
});

test("a type carries its qualified name and its stable id", () => {
  assert.equal(P.name, "game::P");
  assert.equal(P.stableId, 0xc7d7733e816d2975n);
  assert.equal(go.stableId, 0xff87cd35ebdf609dn);
});

test("namespaceOf groups the entries by kind, in order, and keeps the name", () => {
  const namespace = namespaceOf("game", [P, T, E, go, game, menu, playing]);

  assert.equal(namespace.name, "game");
  assert.deepEqual(namespace.types, [P, T]);
  assert.deepEqual(namespace.events, [E]);
  assert.deepEqual(namespace.actions, [go]);
  assert.deepEqual(namespace.machines, [game]);
  assert.deepEqual(namespace.states, [menu, playing]);
  assert.ok(Object.isFrozen(namespace.types));
});

test("a machine lists its states by qualified name and a state knows its machine and its index", () => {
  assert.deepEqual(game.stateNames, ["game::menu", "game::playing"]);

  assert.equal(playing.machine, game);
  assert.equal(playing.index, 1);
  assert.ok(Object.isFrozen(game));
  assert.ok(Object.isFrozen(playing));
});

test("the generated constants keep literal names, fields and kinds", () => {
  const name: "game::P" = P.name;
  const kind: "button" = go.actionKind;
  const value: ValueOf<typeof P.fields> = { a: 1, b: 2 };
  // @ts-expect-error: a field the schema does not declare must be a compile error, so the field names stay literal.
  const unknownField: ValueOf<typeof P.fields> = { a: 1, b: 2, c: 3 };

  assert.deepEqual([name, kind, value.a, unknownField.a], ["game::P", "button", 1, 1]);
});

test("enumType numbers its values in order, and arrayOf keeps its element and length", () => {
  const Mode = enumType("t::Mode", 1n, "u8", ["a", "b"]);
  const four = arrayOf("u8", 4);

  assert.equal(Mode.values.b, 1);
  assert.deepEqual(Mode.valueNames, ["a", "b"]);
  assert.equal(Mode.storage, "u8");

  assert.equal(four.kind, "array");
  assert.equal(four.length, 4);
  assert.equal(four.element, "u8");
});

test("structType and resourceType freeze their layout like componentType, and namespaceOf groups them", () => {
  const Pair = structType("t::Pair", 2n, { small: "u8", large: "u32" }, { size: 8, alignment: 4, hasPadding: true, offsets: { small: 0, large: 4 } });
  const Bank = resourceType("t::Bank", 3n, { total: "u64" }, { size: 8, alignment: 8, hasPadding: false, offsets: { total: 0 } });
  const Mode = enumType("t::Mode", 1n, "u8", ["a", "b"]);

  const namespace = namespaceOf("t", [Mode, Pair, Bank]);

  assert.deepEqual(Pair.layout.fields, [
    { name: "small", spec: "u8", offset: 0 },
    { name: "large", spec: "u32", offset: 4 },
  ]);

  assert.ok(Object.isFrozen(Pair));
  assert.ok(Object.isFrozen(Pair.layout));

  assert.deepEqual(namespace.enums, [Mode]);
  assert.deepEqual(namespace.structs, [Pair]);
  assert.deepEqual(namespace.resources, [Bank]);
  assert.deepEqual(namespace.types, []);
});
