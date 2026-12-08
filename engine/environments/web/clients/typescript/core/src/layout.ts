import type { FieldSpec } from "./schema.js";

export type ScalarType = "f32" | "f64" | "i8" | "u8" | "i16" | "u16" | "i32" | "u32" | "i64" | "u64" | "entity";

/** The scalars a JS number holds; `i64` and `u64` are `bigint`. */
export type NumberScalarType = Exclude<ScalarType, BigScalarType>;

export type BigScalarType = "i64" | "u64";

export interface FieldLayout {
  name: string;
  spec: FieldSpec;
  offset: number;
}

export interface ComponentLayout {
  size: number;
  alignment: number;
  hasPadding: boolean;
  fields: readonly FieldLayout[];
}

const scalarSizes: Readonly<Record<ScalarType, number>> = {
  f32: 4,
  f64: 8,
  i8: 1,
  u8: 1,
  i16: 2,
  u16: 2,
  i32: 4,
  u32: 4,
  i64: 8,
  u64: 8,
  entity: 8,
};

// A handle is a slot and a generation, two u32.
const HandleSize = 8;

export function scalarSize(type: ScalarType): number {
  return scalarSizes[type];
}

export function isBigScalar(spec: FieldSpec): spec is BigScalarType {
  return spec === "i64" || spec === "u64";
}

/** The bytes a field of this spec takes: an array is its element's size times its length. */
export function specSize(spec: FieldSpec): number {
  if (typeof spec === "string") {
    return scalarSizes[spec];
  }

  switch (spec.kind) {
    case "enum":
      return scalarSizes[spec.storage];
    case "struct":
      return spec.layout.size;
    case "handle":
      return HandleSize;
    case "array":
      return specSize(spec.element) * spec.length;
  }
}

/** Whether TypeScript leaves the field alone: a handle or an array of handles, which only the load check reads. */
export function isLayoutOnly(spec: FieldSpec): boolean {
  if (typeof spec === "string") {
    return false;
  }

  return spec.kind === "handle" || (spec.kind === "array" && typeof spec.element !== "string" && spec.element.kind === "handle");
}
