import { readBigScalar, readScalar, writeBigScalar, writeScalar, type Bridge, type Heap } from "./bridge.js";
import { formatEntity, type Entity } from "./entity.js";
import { ContractError } from "./errors.js";
import { componentIdOf, type Runtime } from "./runtime.js";
import { isBigScalar, isLayoutOnly, specSize, type ComponentLayout } from "./layout.js";
import type { ComponentType, FieldSpec, Fields, SchemaType, ValueOf } from "./schema.js";

// Value validation and writing shared by World and the contexts (same rules and messages).

export function contractError(operation: string, entity: Entity | null, type: { readonly name: string } | null, reason: string): ContractError {
  const entityPart = entity === null ? "" : ` e=${formatEntity(entity)}`;
  const typePart = type === null ? "" : ` type=${type.name}`;

  return new ContractError(`${operation}${entityPart}${typePart}: ${reason}`);
}

type FieldValues = Readonly<Record<string, unknown>>;

// Where a write happens, for the ContractError of a value that does not fit.
export interface WriteSite {
  readonly operation: string;
  readonly entity: Entity | null;
  readonly type: { readonly name: string };
}

export function assertKnownFields(operation: string, entity: Entity | null, type: { readonly name: string; readonly layout: ComponentLayout }, value: FieldValues): void {
  const known = new Set(type.layout.fields.map((field) => field.name));

  for (const name of Object.keys(value)) {
    if (!known.has(name)) {
      throw contractError(operation, entity, type, `unknown field "${name}"`);
    }
  }
}

export function assertSpawnArguments(
  runtime: Runtime,
  types: readonly SchemaType[],
  valuesByName: Readonly<Record<string, FieldValues>>,
): void {
  const seen = new Set<SchemaType>();

  for (const type of types) {
    componentIdOf(runtime, type);

    if (seen.has(type)) {
      throw new ContractError(`spawn type=${type.name}: type repeated in types`);
    }

    seen.add(type);
  }

  for (const [name, value] of Object.entries(valuesByName)) {
    const type = types.find((candidate) => candidate.name === name);

    if (type === undefined || type.kind !== "component") {
      throw new ContractError(`spawn type=${name}: value for a component that is not in types`);
    }

    assertKnownFields("spawn", null, type, value);
  }
}

// Reads the fields of `layout` at `address`: a 64-bit integer is a bigint, an enum its index, a struct an object, an array an array.
export function readValue<F extends Fields>(heap: Heap, layout: ComponentLayout, address: number): ValueOf<F> {
  const result: Record<string, unknown> = {};

  for (const field of layout.fields) {
    if (!isLayoutOnly(field.spec)) {
      result[field.name] = readSpec(heap, field.spec, address + field.offset);
    }
  }

  return result as ValueOf<F>;
}

function readSpec(heap: Heap, spec: FieldSpec, address: number): unknown {
  if (typeof spec === "string") {
    return isBigScalar(spec) ? readBigScalar(heap, spec, address) : readScalar(heap, spec, address);
  }

  switch (spec.kind) {
    case "enum":
      return readScalar(heap, spec.storage, address);
    case "struct":
      return readValue(heap, spec.layout, address);
    case "array": {
      const elementSize = specSize(spec.element);
      const elements: unknown[] = [];

      for (let index = 0; index < spec.length; ++index) {
        elements.push(readSpec(heap, spec.element, address + index * elementSize));
      }

      return elements;
    }
    case "handle":
      return undefined;
  }
}

// Refuses a value that does not fit before any byte is written, so a refused write leaves the memory untouched.
function assertSpecFits(name: string, spec: FieldSpec, value: unknown, site: WriteSite): void {
  if (typeof spec === "string") {
    return;
  }

  if (spec.kind === "array" && typeof spec.element !== "string" && spec.element.kind === "handle") {
    throw contractError(site.operation, site.entity, site.type, `field "${name}" is a handle of ${spec.element.asset}, which TypeScript does not write`);
  }

  switch (spec.kind) {
    case "enum": {
      const isOutsideEnum = !Number.isInteger(value) || (value as number) < 0 || (value as number) >= spec.valueNames.length;

      if (isOutsideEnum) {
        throw contractError(site.operation, site.entity, site.type, `field "${name}" holds an index of ${spec.name} in [0, ${spec.valueNames.length}) and the value is ${String(value)}`);
      }

      return;
    }
    case "struct":
      assertFieldsFit(spec, spec.layout, value as FieldValues, site);
      return;
    case "handle":
      throw contractError(site.operation, site.entity, site.type, `field "${name}" is a handle of ${spec.asset}, which TypeScript does not write`);
    case "array": {
      const elements = value as readonly unknown[];

      if (elements.length > spec.length) {
        throw contractError(site.operation, site.entity, site.type, `field "${name}" holds ${spec.length} elements and the value has ${elements.length}`);
      }

      for (const element of elements) {
        if (element !== undefined) {
          assertSpecFits(name, spec.element, element, site);
        }
      }
    }
  }
}

function assertFieldsFit(owner: { readonly name: string }, layout: ComponentLayout, value: FieldValues, site: WriteSite): void {
  const known = new Set(layout.fields.map((field) => field.name));

  for (const name of Object.keys(value)) {
    if (!known.has(name)) {
      throw contractError(site.operation, site.entity, site.type, `unknown field "${name}" in ${owner.name}`);
    }
  }

  for (const field of layout.fields) {
    const fieldValue = value[field.name];

    if (fieldValue !== undefined) {
      assertSpecFits(field.name, field.spec, fieldValue, site);
    }
  }
}

// Writes the fields `value` names; a field it leaves out keeps what the memory holds. A struct or an array it names is
// written whole: what it leaves out becomes zero bits. The whole value is checked first, so a refusal writes nothing.
export function writeFields(heap: Heap, layout: ComponentLayout, address: number, value: FieldValues, site: WriteSite): void {
  assertFieldsFit(site.type, layout, value, site);

  writeFieldsChecked(heap, layout, address, value);
}

function writeFieldsChecked(heap: Heap, layout: ComponentLayout, address: number, value: FieldValues): void {
  for (const field of layout.fields) {
    const fieldValue = value[field.name];

    if (fieldValue !== undefined) {
      writeSpec(heap, field.spec, address + field.offset, fieldValue);
    }
  }
}

function writeSpec(heap: Heap, spec: FieldSpec, address: number, value: unknown): void {
  if (typeof spec === "string") {
    if (isBigScalar(spec)) {
      writeBigScalar(heap, spec, address, value as bigint);
    } else {
      writeScalar(heap, spec, address, value as number);
    }

    return;
  }

  switch (spec.kind) {
    case "enum":
      writeScalar(heap, spec.storage, address, value as number);
      return;
    case "struct":
      zeroSpec(heap, spec, address);
      writeFieldsChecked(heap, spec.layout, address, value as FieldValues);

      return;
    case "array": {
      const elementSize = specSize(spec.element);

      zeroSpec(heap, spec, address);

      (value as readonly unknown[]).forEach((element, index) => {
        if (element !== undefined) {
          writeSpec(heap, spec.element, address + index * elementSize, element);
        }
      });

      return;
    }
    case "handle":
      return;
  }
}

function holdsHandle(spec: FieldSpec): boolean {
  if (typeof spec === "string") {
    return false;
  }

  switch (spec.kind) {
    case "handle":
      return true;
    case "struct":
      return spec.layout.fields.some((field) => holdsHandle(field.spec));
    case "array":
      return holdsHandle(spec.element);
    case "enum":
      return false;
  }
}

// Zero bits for a value the write names whole, except its handles: TypeScript never writes a handle, so a handle C++ set
// keeps its slot and generation.
function zeroSpec(heap: Heap, spec: FieldSpec, address: number): void {
  if (!holdsHandle(spec)) {
    heap.u8.fill(0, address, address + specSize(spec));
    return;
  }

  if (typeof spec === "string" || spec.kind === "handle" || spec.kind === "enum") {
    return;
  }

  if (spec.kind === "struct") {
    for (const field of spec.layout.fields) {
      zeroSpec(heap, field.spec, address + field.offset);
    }

    return;
  }

  const elementSize = specSize(spec.element);

  for (let index = 0; index < spec.length; ++index) {
    zeroSpec(heap, spec.element, address + index * elementSize);
  }
}

// Builds the value in the bridge scratch area and returns the address (0 for a tag, which has no layout).
export function writeValue(bridge: Bridge, layout: ComponentLayout | null, value: FieldValues | undefined, site: WriteSite): number {
  if (layout === null) {
    return 0;
  }

  const address = bridge.valuePointer;

  bridge.heap.u8.fill(0, address, address + layout.size);

  if (value !== undefined) {
    writeFields(bridge.heap, layout, address, value, site);
  }

  return address;
}
