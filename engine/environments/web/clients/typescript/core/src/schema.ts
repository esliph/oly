import type { ComponentLayout, ScalarType } from "./layout.js";

export interface StructType<Name extends string = string, F extends Fields = Fields> {
  readonly kind: "struct";
  readonly name: Name;
  readonly stableId: bigint;
  readonly fields: F;
  readonly layout: ComponentLayout;
}

export interface ResourceType<Name extends string = string, F extends Fields = Fields> {
  readonly kind: "resource";
  readonly name: Name;
  readonly stableId: bigint;
  readonly fields: F;
  readonly layout: ComponentLayout;
}

/** `values` maps each value name to its index, which is what a field of the enum holds. */
export interface EnumType<Name extends string = string, Values extends string = string> {
  readonly kind: "enum";
  readonly name: Name;
  readonly stableId: bigint;
  readonly storage: "u8" | "u16" | "u32";
  readonly valueNames: readonly string[];
  readonly values: { readonly [K in Values]: number };
}

/**
 * An asset handle field, named by its asset's qualified name. It is layout only: TypeScript checks its size and offset at
 * load, and neither reads nor writes it, since a handle's slot and generation mean something to the C++ server only.
 */
export interface HandleSpec {
  readonly kind: "handle";
  readonly asset: string;
}

export interface ArraySpec<E extends ScalarType | EnumType | StructType | HandleSpec = ScalarType | EnumType | StructType | HandleSpec> {
  readonly kind: "array";
  readonly element: E;
  readonly length: number;
}

export type FieldSpec = ScalarType | EnumType | StructType | HandleSpec | ArraySpec;

export type Fields = Readonly<Record<string, FieldSpec>>;

/** The keys of the fields TypeScript reads and writes: every field but a handle or an array of handles. */
export type ValueKeys<F extends Fields> = { [K in keyof F]: F[K] extends HandleSpec | ArraySpec<HandleSpec> ? never : K }[keyof F];

/** What a field of this spec reads as: `bigint` for 64-bit integers, an index for an enum, an object for a struct, an array for an array. */
export type SpecValue<S extends FieldSpec> = S extends "i64" | "u64"
  ? bigint
  : S extends ScalarType
    ? number
    : S extends EnumType
      ? number
      : S extends StructType<string, infer F>
        ? ValueOf<F>
        : S extends ArraySpec<infer E>
          ? readonly SpecValue<E>[]
          : never;

export type ValueOf<F extends Fields> = { [K in ValueKeys<F>]: SpecValue<F[K]> };

/** What a field of this spec accepts on a write: partial at every level, and an array may be shorter than its length. */
export type SpecInput<S extends FieldSpec> = S extends "i64" | "u64"
  ? bigint
  : S extends ScalarType
    ? number
    : S extends EnumType
      ? number
      : S extends StructType<string, infer F>
        ? ValueInput<F>
        : S extends ArraySpec<infer E>
          ? readonly SpecInput<E>[]
          : never;

export type ValueInput<F extends Fields> = { [K in ValueKeys<F>]?: SpecInput<F[K]> };

// `name` is the qualified name (`<namespace>::<Name>`) and `stableId` the 64-bit FNV-1a of its bytes: they are what the
// runtime resolves against the WASM module, so no declaration depends on its position.

export interface ComponentType<Name extends string = string, F extends Fields = Fields> {
  readonly kind: "component";
  readonly name: Name;
  readonly stableId: bigint;
  readonly fields: F;
  readonly layout: ComponentLayout;
}

export interface TagType<Name extends string = string> {
  readonly kind: "tag";
  readonly name: Name;
  readonly stableId: bigint;
}

export type SchemaType = ComponentType | TagType;

export interface EventType<Name extends string = string, F extends Fields = Fields> {
  readonly kind: "event";
  readonly name: Name;
  readonly stableId: bigint;
  readonly fields: F;
  readonly layout: ComponentLayout;
}

export type ActionKind = "button" | "axis2d" | "pointer";

export interface ActionType<Name extends string = string, Kind extends ActionKind = ActionKind> {
  readonly kind: "action";
  readonly actionKind: Kind;
  readonly name: Name;
  readonly stableId: bigint;
}

export type ButtonAction = ActionType<string, "button">;
export type Axis2dAction = ActionType<string, "axis2d">;
export type PointerAction = ActionType<string, "pointer">;

/** A state machine: its states are listed in order, by qualified name. */
export interface Machine<Name extends string = string> {
  readonly kind: "machine";
  readonly name: Name;
  readonly stableId: bigint;
  readonly stateNames: readonly string[];
}

/** A state of one machine: `index` is its position in `machine.stateNames`. */
export interface State<Name extends string = string> {
  readonly kind: "state";
  readonly name: Name;
  readonly stableId: bigint;
  readonly machine: Machine;
  readonly index: number;
}

/** What one `.oly` file declares: the game's, or a plugin's. A client imports the namespaces it uses. */
export interface Namespace {
  readonly name: string;
  /** Components and tags. */
  readonly types: readonly SchemaType[];
  readonly events: readonly EventType[];
  readonly structs: readonly StructType[];
  readonly enums: readonly EnumType[];
  readonly resources: readonly ResourceType[];
  /** Input actions. */
  readonly actions: readonly ActionType[];
  readonly machines: readonly Machine[];
  /** The states of the machines of this namespace. */
  readonly states: readonly State[];
}
