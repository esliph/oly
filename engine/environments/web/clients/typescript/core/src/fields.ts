import type { Heap } from "./bridge.js";
import { entityGeneration, entityIndex, packEntity } from "./entity.js";
import { ContractError } from "./errors.js";
import { isLayoutOnly, scalarSize, specSize as specSizeOf, type ComponentLayout, type ScalarType } from "./layout.js";
import type { ArraySpec, EnumType, FieldSpec, Fields, StructType, ValueKeys } from "./schema.js";

/** element = array[base + row * stride]; for `entity`, array is u32, `base` points to the index and `base + 1` to the generation. */
export interface RawField {
  readonly array: Float32Array | Float64Array | Int8Array | Uint8Array | Int16Array | Uint16Array | Int32Array | Uint32Array;
  readonly base: number;
  readonly stride: number;
}

export interface ReadField {
  get(row: number): number;
  /** Valid until the next call that allocates in the WASM (memory may grow and replace the buffer). */
  raw(): RawField;
}

export interface WriteField extends ReadField {
  set(row: number, value: number): void;
}

/** element = array[base + row * stride] of a 64-bit integer field. */
export interface RawBigField {
  readonly array: BigInt64Array | BigUint64Array;
  readonly base: number;
  readonly stride: number;
}

/** A `u64` or `i64` field: each read and write allocates a bigint, so a hot loop works on `raw()`. */
export interface BigReadField {
  get(row: number): bigint;
  /** Valid until the next call that allocates in the WASM (memory may grow and replace the buffer). */
  raw(): RawBigField;
}

export interface BigWriteField extends BigReadField {
  set(row: number, value: bigint): void;
}

/** The elements of an array field, built with the view. `at` out of range is a ContractError. */
export interface ArrayView<V> {
  readonly length: number;
  at(index: number): V;
}

export type ReadViewOf<S extends FieldSpec> = S extends "i64" | "u64"
  ? BigReadField
  : S extends ScalarType
    ? ReadField
    : S extends EnumType
      ? ReadField
      : S extends StructType<string, infer F>
        ? ReadView<F>
        : S extends ArraySpec<infer E>
          ? ArrayView<ReadViewOf<E>>
          : never;

export type WriteViewOf<S extends FieldSpec> = S extends "i64" | "u64"
  ? BigWriteField
  : S extends ScalarType
    ? WriteField
    : S extends EnumType
      ? WriteField
      : S extends StructType<string, infer F>
        ? WriteView<F>
        : S extends ArraySpec<infer E>
          ? ArrayView<WriteViewOf<E>>
          : never;

export type ReadView<F extends Fields> = { readonly [K in ValueKeys<F>]: ReadViewOf<F[K]> };
export type WriteView<F extends Fields> = { readonly [K in ValueKeys<F>]: WriteViewOf<F[K]> };

// One class per scalar type keeps each get/set monomorphic. The array is read from the Heap on every access:
// that way the view follows the growth of the WASM memory.
class F32Field implements WriteField {

  constructor(
    private readonly heap: Heap,
    private readonly base: number,
    private readonly stride: number,
  ) {}

  get(row: number): number {
    return this.heap.f32[this.base + row * this.stride]!;
  }

  set(row: number, value: number): void {
    this.heap.f32[this.base + row * this.stride] = value;
  }

  raw(): RawField {
    return { array: this.heap.f32, base: this.base, stride: this.stride };
  }
}

class F64Field implements WriteField {

  constructor(
    private readonly heap: Heap,
    private readonly base: number,
    private readonly stride: number,
  ) {}

  get(row: number): number {
    return this.heap.f64[this.base + row * this.stride]!;
  }

  set(row: number, value: number): void {
    this.heap.f64[this.base + row * this.stride] = value;
  }

  raw(): RawField {
    return { array: this.heap.f64, base: this.base, stride: this.stride };
  }
}

class I8Field implements WriteField {

  constructor(
    private readonly heap: Heap,
    private readonly base: number,
    private readonly stride: number,
  ) {}

  get(row: number): number {
    return this.heap.i8[this.base + row * this.stride]!;
  }

  set(row: number, value: number): void {
    this.heap.i8[this.base + row * this.stride] = value;
  }

  raw(): RawField {
    return { array: this.heap.i8, base: this.base, stride: this.stride };
  }
}

class U8Field implements WriteField {

  constructor(
    private readonly heap: Heap,
    private readonly base: number,
    private readonly stride: number,
  ) {}

  get(row: number): number {
    return this.heap.u8[this.base + row * this.stride]!;
  }

  set(row: number, value: number): void {
    this.heap.u8[this.base + row * this.stride] = value;
  }

  raw(): RawField {
    return { array: this.heap.u8, base: this.base, stride: this.stride };
  }
}

class I16Field implements WriteField {

  constructor(
    private readonly heap: Heap,
    private readonly base: number,
    private readonly stride: number,
  ) {}

  get(row: number): number {
    return this.heap.i16[this.base + row * this.stride]!;
  }

  set(row: number, value: number): void {
    this.heap.i16[this.base + row * this.stride] = value;
  }

  raw(): RawField {
    return { array: this.heap.i16, base: this.base, stride: this.stride };
  }
}

class U16Field implements WriteField {

  constructor(
    private readonly heap: Heap,
    private readonly base: number,
    private readonly stride: number,
  ) {}

  get(row: number): number {
    return this.heap.u16[this.base + row * this.stride]!;
  }

  set(row: number, value: number): void {
    this.heap.u16[this.base + row * this.stride] = value;
  }

  raw(): RawField {
    return { array: this.heap.u16, base: this.base, stride: this.stride };
  }
}

class I32Field implements WriteField {

  constructor(
    private readonly heap: Heap,
    private readonly base: number,
    private readonly stride: number,
  ) {}

  get(row: number): number {
    return this.heap.i32[this.base + row * this.stride]!;
  }

  set(row: number, value: number): void {
    this.heap.i32[this.base + row * this.stride] = value;
  }

  raw(): RawField {
    return { array: this.heap.i32, base: this.base, stride: this.stride };
  }
}

class U32Field implements WriteField {

  constructor(
    private readonly heap: Heap,
    private readonly base: number,
    private readonly stride: number,
  ) {}

  get(row: number): number {
    return this.heap.u32[this.base + row * this.stride]!;
  }

  set(row: number, value: number): void {
    this.heap.u32[this.base + row * this.stride] = value;
  }

  raw(): RawField {
    return { array: this.heap.u32, base: this.base, stride: this.stride };
  }
}

class EntityField implements WriteField {

  constructor(
    private readonly heap: Heap,
    private readonly base: number,
    private readonly stride: number,
  ) {}

  get(row: number): number {
    const position = this.base + row * this.stride;
    return packEntity(this.heap.u32[position]!, this.heap.u32[position + 1]!);
  }

  set(row: number, value: number): void {
    const position = this.base + row * this.stride;

    this.heap.u32[position] = entityIndex(value);
    this.heap.u32[position + 1] = entityGeneration(value);
  }

  raw(): RawField {
    return { array: this.heap.u32, base: this.base, stride: this.stride };
  }
}

class I64Field implements BigWriteField {

  constructor(
    private readonly heap: Heap,
    private readonly base: number,
    private readonly stride: number,
  ) {}

  get(row: number): bigint {
    return this.heap.i64[this.base + row * this.stride]!;
  }

  set(row: number, value: bigint): void {
    this.heap.i64[this.base + row * this.stride] = value;
  }

  raw(): RawBigField {
    return { array: this.heap.i64, base: this.base, stride: this.stride };
  }
}

class U64Field implements BigWriteField {

  constructor(
    private readonly heap: Heap,
    private readonly base: number,
    private readonly stride: number,
  ) {}

  get(row: number): bigint {
    return this.heap.u64[this.base + row * this.stride]!;
  }

  set(row: number, value: bigint): void {
    this.heap.u64[this.base + row * this.stride] = value;
  }

  raw(): RawBigField {
    return { array: this.heap.u64, base: this.base, stride: this.stride };
  }
}

// The storage is wider than the values, so a write outside the enum would otherwise be stored (or wrap) silently.
class EnumField implements WriteField {

  constructor(
    private readonly inner: WriteField,
    private readonly name: string,
    private readonly type: EnumType,
  ) {}

  get(row: number): number {
    return this.inner.get(row);
  }

  set(row: number, value: number): void {
    const isOutsideEnum = !Number.isInteger(value) || value < 0 || value >= this.type.valueNames.length;

    if (isOutsideEnum) {
      throw new ContractError(`set field=${this.name} type=${this.type.name}: ${String(value)} is not an index in [0, ${this.type.valueNames.length})`);
    }

    this.inner.set(row, value);
  }

  raw(): RawField {
    return this.inner.raw();
  }
}

class ElementArray<V> implements ArrayView<V> {

  readonly length: number;

  constructor(
    private readonly name: string,
    private readonly elements: readonly V[],
  ) {
    this.length = elements.length;
  }

  at(index: number): V {
    const isOutOfRange = !Number.isInteger(index) || index < 0 || index >= this.length;

    if (isOutOfRange) {
      throw new ContractError(`at field=${this.name} index=${index}: out of range, the array holds ${this.length} elements`);
    }

    return this.elements[index]!;
  }
}

// `entity` is read as two u32 (index and generation), so the element is 4 B, not the scalar's 8 B.
function elementSize(type: ScalarType): number {
  return type === "entity" ? 4 : scalarSize(type);
}

// `address` is where the field of row 0 starts and `rowSize` the size of the whole component, which is the stride of a row.
function makeScalarField(heap: Heap, type: ScalarType, rowSize: number, address: number): WriteField | BigWriteField {
  const size = elementSize(type);
  const base = address / size;
  const stride = rowSize / size;

  switch (type) {
    case "f32":
      return new F32Field(heap, base, stride);
    case "f64":
      return new F64Field(heap, base, stride);
    case "i8":
      return new I8Field(heap, base, stride);
    case "u8":
      return new U8Field(heap, base, stride);
    case "i16":
      return new I16Field(heap, base, stride);
    case "u16":
      return new U16Field(heap, base, stride);
    case "i32":
      return new I32Field(heap, base, stride);
    case "u32":
      return new U32Field(heap, base, stride);
    case "i64":
      return new I64Field(heap, base, stride);
    case "u64":
      return new U64Field(heap, base, stride);
    case "entity":
      return new EntityField(heap, base, stride);
  }
}

function makeSpecView(heap: Heap, name: string, spec: FieldSpec, rowSize: number, address: number): unknown {
  if (typeof spec === "string") {
    return makeScalarField(heap, spec, rowSize, address);
  }

  switch (spec.kind) {
    case "enum":
      return new EnumField(makeScalarField(heap, spec.storage, rowSize, address) as WriteField, name, spec);
    case "struct":
      return makeFieldsView(heap, spec.layout, rowSize, address);
    case "array": {
      const size = specSizeOf(spec.element);
      const elements: unknown[] = [];

      for (let index = 0; index < spec.length; ++index) {
        elements.push(makeSpecView(heap, name, spec.element, rowSize, address + index * size));
      }

      return new ElementArray(name, elements);
    }
    case "handle":
      return undefined;
  }
}

function makeFieldsView(heap: Heap, layout: ComponentLayout, rowSize: number, address: number): Record<string, unknown> {
  const view: Record<string, unknown> = {};

  for (const field of layout.fields) {
    if (isLayoutOnly(field.spec)) {
      continue;
    }

    view[field.name] = makeSpecView(heap, field.name, field.spec, rowSize, address + field.offset);
  }

  return view;
}

export function makeView(heap: Heap, layout: ComponentLayout, columnAddress: number): WriteView<Fields> {
  return makeFieldsView(heap, layout, layout.size, columnAddress) as WriteView<Fields>;
}
