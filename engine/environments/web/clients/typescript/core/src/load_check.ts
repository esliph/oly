import type { OlyModule } from "./module.js";
import type { ComponentLayout, FieldLayout } from "./layout.js";
import type { FieldSpec } from "./schema.js";

// The load check reads the module's reflection table through the C API and compares one imported type with its descriptor.

export type DescriptorKindName = "type" | "tag" | "event" | "struct" | "enum" | "resource" | "asset";

// The order of the OLY_DESCRIPTOR_* values.
const descriptorKinds: readonly DescriptorKindName[] = ["type", "tag", "event", "struct", "enum", "resource", "asset"];

// The order of the OLY_FIELD_* values; struct and enum name a type, which the table gives by stable id. A handle is compared
// by its layout only, so its asset is not named.
const fieldTypeNames: readonly string[] = ["f32", "f64", "i8", "u8", "i16", "u16", "i32", "u32", "i64", "u64", "entity", "struct", "enum", "handle"];

const FieldStruct = 11;
const FieldEnum = 12;
const Unresolved = 0xffffffff;
const FieldDescriptorBytes = 20;

export interface ExpectedDescriptor {
  readonly kind: DescriptorKindName;
  readonly size: number;
  readonly alignment: number;
  readonly layout: ComponentLayout | null;
  readonly valueNames: readonly string[] | null;
}

function cString(module: OlyModule, pointer: number): string {
  let end = pointer;

  while (module.HEAPU8[end] !== 0) {
    ++end;
  }

  return new TextDecoder().decode(module.HEAPU8.subarray(pointer, end));
}

export function findDescriptor(module: OlyModule, stableId: bigint): number | null {
  const index = module._olyReflectionFind(Number(stableId & 0xffffffffn), Number(stableId >> 32n)) >>> 0;
  return index === Unresolved ? null : index;
}

// How a TS field spec reads in a message: the scalar, the qualified name of the struct or enum, or handle, with `[N]` for an
// array.
function specText(spec: FieldSpec): string {
  if (typeof spec === "string") {
    return spec;
  }

  switch (spec.kind) {
    case "array":
      return `${specText(spec.element)}[${spec.length}]`;
    case "handle":
      return "handle";
    default:
      return spec.name;
  }
}

function tsFieldText(field: FieldLayout): string {
  return `${field.name} ${specText(field.spec)} at ${field.offset}`;
}

function wasmFieldText(module: OlyModule, index: number, field: number, scratch: number): string {
  module._olyReflectionField(index, field, scratch);

  const words = new DataView(module.HEAPU8.buffer, scratch, FieldDescriptorBytes);
  const type = words.getUint32(0, true);
  const offset = words.getUint32(4, true);
  const arrayLength = words.getUint32(8, true);
  const typeIdLow = words.getUint32(12, true);
  const typeIdHigh = words.getUint32(16, true);

  let typeText = fieldTypeNames[type] ?? `type ${type}`;

  if (type === FieldStruct || type === FieldEnum) {
    const named = module._olyReflectionFind(typeIdLow, typeIdHigh) >>> 0;

    typeText = named === Unresolved ? `unknown type ${typeIdHigh}:${typeIdLow}` : cString(module, module._olyReflectionName(named));
  }

  const name = cString(module, module._olyReflectionFieldName(index, field));
  const arraySuffix = arrayLength === 0 ? "" : `[${arrayLength}]`;

  return `${name} ${typeText}${arraySuffix} at ${offset}`;
}

/** Null when the descriptor at `index` matches what the client imported. */
export function firstDifference(module: OlyModule, index: number, expected: ExpectedDescriptor, compareKinds: boolean): string | null {
  const kind = descriptorKinds[module._olyReflectionKind(index)] ?? "unknown";

  if (compareKinds && kind !== expected.kind) {
    return `kind ${kind} in WASM, kind ${expected.kind} in TS`;
  }

  const size = module._olyReflectionSize(index);
  const alignment = module._olyReflectionAlignment(index);

  if (size !== expected.size || alignment !== expected.alignment) {
    return `size ${size} and alignment ${alignment} in WASM, size ${expected.size} and alignment ${expected.alignment} in TS`;
  }

  const hasPadding = module._olyReflectionHasPadding(index) === 1;
  const expectedHasPadding = expected.layout?.hasPadding ?? false;

  if (hasPadding !== expectedHasPadding) {
    return `hasPadding ${hasPadding} in WASM, hasPadding ${expectedHasPadding} in TS`;
  }

  const fields = expected.layout?.fields ?? [];
  const fieldCount = module._olyReflectionFieldCount(index);

  if (fieldCount !== fields.length) {
    return `${fieldCount} fields in WASM, ${fields.length} in TS`;
  }

  const scratch = module._malloc(FieldDescriptorBytes);

  try {
    for (let position = 0; position < fieldCount; ++position) {
      const wasmText = wasmFieldText(module, index, position, scratch);
      const tsText = tsFieldText(fields[position]!);

      if (wasmText !== tsText) {
        return `field ${position}: ${wasmText} in WASM, ${tsText} in TS`;
      }
    }
  } finally {
    module._free(scratch);
  }

  if (expected.valueNames === null) {
    return null;
  }

  const wasmValues: string[] = [];

  for (let position = 0; position < module._olyReflectionEnumValueCount(index); ++position) {
    wasmValues.push(cString(module, module._olyReflectionEnumValueName(index, position)));
  }

  const wasmValuesText = wasmValues.join(", ");
  const tsValuesText = expected.valueNames.join(", ");

  if (wasmValuesText === tsValuesText) {
    return null;
  }

  return `values ${wasmValuesText} in WASM, ${tsValuesText} in TS`;
}
