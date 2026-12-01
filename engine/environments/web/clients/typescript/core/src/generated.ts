import type { ComponentLayout } from "./layout.js";
import type {
  ActionKind,
  ActionType,
  ArraySpec,
  ComponentType,
  EnumType,
  EventType,
  Fields,
  Machine,
  Namespace,
  ResourceType,
  SchemaType,
  State,
  StructType,
  TagType,
} from "./schema.js";

// Constructors for the code oly-schema generates (`*.generated.ts`); the boundary lint keeps hand-written code out.
// They trust their input: oly-schema has validated the names and computed the layout and the stable id. Properties
// keep a fixed order (kind, name, stableId, fields, layout), so the hot path sees the same object shapes.

export interface GeneratedLayout<F extends Fields> {
  readonly size: number;
  readonly alignment: number;
  readonly hasPadding: boolean;
  readonly offsets: { readonly [K in keyof F]: number };
}

function layoutOf<F extends Fields>(fields: F, layout: GeneratedLayout<F>): ComponentLayout {
  const offsets = layout.offsets as Readonly<Record<string, number>>;

  return Object.freeze({
    size: layout.size,
    alignment: layout.alignment,
    hasPadding: layout.hasPadding,
    fields: Object.freeze(Object.entries(fields).map(([name, spec]) => Object.freeze({ name, spec, offset: offsets[name]! }))),
  });
}

export function componentType<const Name extends string, const F extends Fields>(
  name: Name,
  stableId: bigint,
  fields: F,
  layout: GeneratedLayout<F>,
): ComponentType<Name, F> {
  return Object.freeze({ kind: "component", name, stableId, fields, layout: layoutOf(fields, layout) });
}

export function structType<const Name extends string, const F extends Fields>(
  name: Name,
  stableId: bigint,
  fields: F,
  layout: GeneratedLayout<F>,
): StructType<Name, F> {
  return Object.freeze({ kind: "struct", name, stableId, fields, layout: layoutOf(fields, layout) });
}

export function resourceType<const Name extends string, const F extends Fields>(
  name: Name,
  stableId: bigint,
  fields: F,
  layout: GeneratedLayout<F>,
): ResourceType<Name, F> {
  return Object.freeze({ kind: "resource", name, stableId, fields, layout: layoutOf(fields, layout) });
}

export function enumType<const Name extends string, const Values extends readonly string[]>(
  name: Name,
  stableId: bigint,
  storage: "u8" | "u16" | "u32",
  valueNames: Values,
): EnumType<Name, Values[number]> {
  const values = Object.freeze(Object.fromEntries(valueNames.map((valueName, index) => [valueName, index]))) as { readonly [K in Values[number]]: number };

  return Object.freeze({ kind: "enum", name, stableId, storage, valueNames: Object.freeze([...valueNames]), values });
}

export function arrayOf<const E extends ArraySpec["element"]>(element: E, length: number): ArraySpec<E> {
  return Object.freeze({ kind: "array", element, length });
}

export function tagType<const Name extends string>(name: Name, stableId: bigint): TagType<Name> {
  return Object.freeze({ kind: "tag", name, stableId });
}

export function eventType<const Name extends string, const F extends Fields>(
  name: Name,
  stableId: bigint,
  fields: F,
  layout: GeneratedLayout<F>,
): EventType<Name, F> {
  return Object.freeze({ kind: "event", name, stableId, fields, layout: layoutOf(fields, layout) });
}

export function actionType<const Name extends string, const Kind extends ActionKind>(
  name: Name,
  stableId: bigint,
  kind: Kind,
): ActionType<Name, Kind> {
  return Object.freeze({ kind: "action", actionKind: kind, name, stableId });
}

export function machineType<const Name extends string>(name: Name, stableId: bigint, stateNames: readonly string[]): Machine<Name> {
  return Object.freeze({ kind: "machine", name, stableId, stateNames: Object.freeze([...stateNames]) });
}

export function stateType<const Name extends string>(name: Name, stableId: bigint, machine: Machine, index: number): State<Name> {
  return Object.freeze({ kind: "state", name, stableId, machine, index });
}

export function namespaceOf(
  name: string,
  entries: readonly (SchemaType | EventType | ActionType | Machine | State | StructType | EnumType | ResourceType)[],
): Namespace {
  return Object.freeze({
    name,
    types: Object.freeze(entries.filter((entry): entry is SchemaType => entry.kind === "component" || entry.kind === "tag")),
    events: Object.freeze(entries.filter((entry): entry is EventType => entry.kind === "event")),
    structs: Object.freeze(entries.filter((entry): entry is StructType => entry.kind === "struct")),
    enums: Object.freeze(entries.filter((entry): entry is EnumType => entry.kind === "enum")),
    resources: Object.freeze(entries.filter((entry): entry is ResourceType => entry.kind === "resource")),
    actions: Object.freeze(entries.filter((entry): entry is ActionType => entry.kind === "action")),
    machines: Object.freeze(entries.filter((entry): entry is Machine => entry.kind === "machine")),
    states: Object.freeze(entries.filter((entry): entry is State => entry.kind === "state")),
  });
}
