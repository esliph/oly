import type { ComponentLayout, ScalarType } from "./layout.js";

export type Fields = Readonly<Record<string, ScalarType>>;

export type ValueOf<F extends Fields> = { [K in keyof F]: number };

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

export interface State<Name extends string = string> {
  readonly kind: "state";
  readonly name: Name;
  readonly stableId: bigint;
}

/** What one `.oly` file declares: the game's, or a plugin's. A client imports the namespaces it uses. */
export interface Namespace {
  readonly name: string;
  /** Components and tags. */
  readonly types: readonly SchemaType[];
  readonly events: readonly EventType[];
  /** Input actions. */
  readonly actions: readonly ActionType[];
  readonly states: readonly State[];
}
