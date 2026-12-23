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

// A module whose descriptor 0 is a component of 8 bytes with one field `atlas` of OLY_FIELD_* `fieldType` at offset 0.
function moduleWithOneField(fieldType: number): OlyModule {
  const heap = new Uint8Array(256);
  const namePointer = 128;

  heap.set(new TextEncoder().encode("atlas\0"), namePointer);

  return {
    HEAPU8: heap,
    _olyReflectionKind: () => 0,
    _olyReflectionSize: () => 8,
    _olyReflectionAlignment: () => 4,
    _olyReflectionHasPadding: () => 0,
    _olyReflectionFieldCount: () => 1,
    _olyReflectionField: (_index: number, _field: number, scratch: number) => {
      new DataView(heap.buffer, scratch, 20).setUint32(0, fieldType, true);
    },
    _olyReflectionFieldName: () => namePointer,
    _olyReflectionFind: () => 0xffffffff,
    _malloc: () => 0,
    _free: () => undefined,
  } as unknown as OlyModule;
}

const expectedHandle: ExpectedDescriptor = {
  kind: "type",
  size: 8,
  alignment: 4,
  layout: { size: 8, alignment: 4, hasPadding: false, fields: [{ name: "atlas", spec: { kind: "handle", asset: "game::Atlas" }, offset: 0 }] },
  valueNames: null,
};

test("a handle field matches the module's handle field of the same offset", () => {
  assert.equal(firstDifference(moduleWithOneField(13), 0, expectedHandle, true), null);
});

test("a handle field that the module describes as another type is a difference named atlas handle at 0", () => {
  assert.equal(firstDifference(moduleWithOneField(9), 0, expectedHandle, true), "field 0: atlas u64 at 0 in WASM, atlas handle at 0 in TS");
});
