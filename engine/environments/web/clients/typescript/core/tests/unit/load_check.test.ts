import assert from "node:assert/strict";
import { test } from "node:test";

import { firstDifference, type ExpectedDescriptor, type OlyModule } from "@oly/core/internal";

function moduleWithPadding(hasPadding: boolean): OlyModule {
  return {
    _olyReflectionKind: () => 3,
    _olyReflectionSize: () => 8,
    _olyReflectionAlignment: () => 4,
    _olyReflectionHasPadding: () => (hasPadding ? 1 : 0),
    _olyReflectionFieldCount: () => 0,
    _malloc: () => 0,
    _free: () => undefined,
  } as unknown as OlyModule;
}

function expectedStruct(hasPadding: boolean): ExpectedDescriptor {
  return { kind: "struct", size: 8, alignment: 4, layout: { size: 8, alignment: 4, hasPadding, fields: [] }, valueNames: null };
}

test("a descriptor whose padding differs from the module's is a difference, like a size or an alignment", () => {
  assert.equal(firstDifference(moduleWithPadding(true), 0, expectedStruct(false), true), "hasPadding true in WASM, hasPadding false in TS");
  assert.equal(firstDifference(moduleWithPadding(false), 0, expectedStruct(true), true), "hasPadding false in WASM, hasPadding true in TS");
});

test("a descriptor with the module's padding is not a difference", () => {
  assert.equal(firstDifference(moduleWithPadding(true), 0, expectedStruct(true), true), null);
  assert.equal(firstDifference(moduleWithPadding(false), 0, expectedStruct(false), true), null);
});
