import type { ComponentLayout } from "./layout.js";
import type { ActionKind, ActionType, ComponentType, EventType, Fields, Namespace, SchemaType, State, TagType } from "./schema.js";

// Constructors for the code oly-schema generates (`*.generated.ts`); the boundary lint keeps hand-written code out.
// They trust their input: oly-schema has validated the names and computed the layout and the stable id. Properties
// keep a fixed order (kind, name, stableId, fields, layout), so the hot path sees the same object shapes.

export interface GeneratedLayout<F extends Fields> {
  readonly size: number;
  readonly alignment: number;
  readonly offsets: { readonly [K in keyof F]: number };
}

function layoutOf<F extends Fields>(fields: F, layout: GeneratedLayout<F>): ComponentLayout {
  const offsets = layout.offsets as Readonly<Record<string, number>>;

  return Object.freeze({
    size: layout.size,
    alignment: layout.alignment,
    fields: Object.freeze(Object.entries(fields).map(([name, type]) => Object.freeze({ name, type, offset: offsets[name]! }))),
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

export function stateType<const Name extends string>(name: Name, stableId: bigint): State<Name> {
  return Object.freeze({ kind: "state", name, stableId });
}

export function namespaceOf(name: string, entries: readonly (SchemaType | EventType | ActionType | State)[]): Namespace {
  return Object.freeze({
    name,
    types: Object.freeze(entries.filter((entry): entry is SchemaType => entry.kind === "component" || entry.kind === "tag")),
    events: Object.freeze(entries.filter((entry): entry is EventType => entry.kind === "event")),
    actions: Object.freeze(entries.filter((entry): entry is ActionType => entry.kind === "action")),
    states: Object.freeze(entries.filter((entry): entry is State => entry.kind === "state")),
  });
}
