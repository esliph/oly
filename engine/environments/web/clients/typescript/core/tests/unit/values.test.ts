import assert from "node:assert/strict";
import { test } from "node:test";

import { ContractError } from "@oly/core";
import { arrayOf, componentType, structType } from "@oly/core/generated";
import { Heap, writeFields } from "@oly/core/internal";

// struct Frame { atlas: handle<Atlas>, index: u16 } and component Holder { frame: Frame, frames: [Frame; 2], atlases: [handle<Atlas>; 2] }.
const atlasHandle = { kind: "handle", asset: "game::Atlas" } as const;
const Frame = structType("game::Frame", 1n, { atlas: atlasHandle, index: "u16" }, { size: 12, alignment: 4, hasPadding: true, offsets: { atlas: 0, index: 8 } });
const Holder = componentType(
  "game::Holder",
  2n,
  { frame: Frame, frames: arrayOf(Frame, 2), atlases: arrayOf(atlasHandle, 2) },
  { size: 52, alignment: 4, hasPadding: true, offsets: { frame: 0, frames: 12, atlases: 36 } },
);
const site = { operation: "set", entity: null, type: Holder };

// A Holder whose handle slots and generations C++ wrote: frame at 0, frames at 12 and 24, atlases at 36 and 44.
function heapWithHandles(): Heap {
  const heap = new Heap(new ArrayBuffer(64));

  for (const offset of [0, 12, 24, 36, 44]) {
    heap.u32[offset / 4] = offset + 1;
    heap.u32[offset / 4 + 1] = offset + 2;
  }

  return heap;
}

function handleAt(heap: Heap, offset: number): [number, number] {
  return [heap.u32[offset / 4]!, heap.u32[offset / 4 + 1]!];
}

test("writing a struct that holds a handle keeps the handle's bytes and zeroes the other fields it leaves out", () => {
  const heap = heapWithHandles();

  heap.u16[8 / 2] = 7;

  writeFields(heap, Holder.layout, 0, { frame: {} }, site);

  assert.deepEqual(handleAt(heap, 0), [1, 2]);
  assert.equal(heap.u16[8 / 2], 0);

  writeFields(heap, Holder.layout, 0, { frame: { index: 3 } }, site);

  assert.deepEqual(handleAt(heap, 0), [1, 2]);
  assert.equal(heap.u16[8 / 2], 3);
});

test("writing an array of structs that hold a handle keeps every element's handle", () => {
  const heap = heapWithHandles();

  writeFields(heap, Holder.layout, 0, { frames: [{ index: 5 }] }, site);

  assert.deepEqual(handleAt(heap, 12), [13, 14]);
  assert.deepEqual(handleAt(heap, 24), [25, 26]);
  assert.equal(heap.u16[(12 + 8) / 2], 5);
});

test("a value that names an array of handles is a ContractError, even empty, and writes nothing", () => {
  const heap = heapWithHandles();
  const before = Uint8Array.from(heap.u8);

  for (const atlases of [[], [undefined]]) {
    assert.throws(() => writeFields(heap, Holder.layout, 0, { atlases } as never, site), (error: unknown) => error instanceof ContractError && error.message === 'set type=game::Holder: field "atlases" is a handle of game::Atlas, which TypeScript does not write');
  }

  assert.deepEqual(heap.u8, before);
});
