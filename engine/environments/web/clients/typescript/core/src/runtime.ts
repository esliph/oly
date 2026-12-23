import { Bridge } from "./bridge.js";
import { Engine, invokeScript, type EngineConfig } from "./engine.js";
import { ContractError, SchemaMismatchError } from "./errors.js";
import { scalarSize, type ComponentLayout } from "./layout.js";
import { findDescriptor, firstDifference, type ExpectedDescriptor } from "./load_check.js";
import type { OlyModule, OlyModuleFactory } from "./module.js";
import type { ActionKind, ActionType, EnumType, EventType, FieldSpec, Machine, Namespace, SchemaType, State, StructType } from "./schema.js";
import { World } from "./world.js";

interface RuntimeInternals {
  bridgeOf(runtime: Runtime): Bridge;
  moduleOf(runtime: Runtime): OlyModule;
  componentIdOf(runtime: Runtime, type: SchemaType): number;
  eventIndexOf(runtime: Runtime, type: EventType): number;
  actionIndexOf(runtime: Runtime, action: ActionType): number;
  machineIdOf(runtime: Runtime, machine: Machine): number;
  stateAt(runtime: Runtime, machineId: number, index: number): State | null;
}

let runtimeInternals!: RuntimeInternals;

const Unresolved = 0xffffffff;
const actionKindCodes: readonly ActionKind[] = ["button", "axis2d", "pointer"];

function checkDescribed(module: OlyModule, problems: string[], label: string, name: string, stableId: bigint, expected: ExpectedDescriptor, mustExist: boolean): void {
  const index = findDescriptor(module, stableId);

  if (index === null) {
    if (mustExist) {
      problems.push(`${label}=${name}: the module declares no such ${label}`);
    }

    return;
  }

  const difference = firstDifference(module, index, expected, true);

  if (difference !== null) {
    problems.push(`${label}=${name}: ${difference}`);
  }
}

function checkStruct(module: OlyModule, problems: string[], struct: StructType): void {
  const { layout } = struct;
  const expected: ExpectedDescriptor = { kind: "struct", size: layout.size, alignment: layout.alignment, layout, valueNames: null };

  checkDescribed(module, problems, "struct", struct.name, struct.stableId, expected, true);
}

function checkEnum(module: OlyModule, problems: string[], enumeration: EnumType): void {
  const size = scalarSize(enumeration.storage);
  const expected: ExpectedDescriptor = { kind: "enum", size, alignment: size, layout: null, valueNames: enumeration.valueNames };

  checkDescribed(module, problems, "enum", enumeration.name, enumeration.stableId, expected, true);
}

function namedTypeOf(spec: FieldSpec): StructType | EnumType | null {
  if (typeof spec === "string") {
    return null;
  }

  const target = spec.kind === "array" ? spec.element : spec;

  if (typeof target === "string" || target.kind === "handle") {
    return null;
  }

  return target;
}

function collectNamedTypes(layout: ComponentLayout, found: Map<bigint, StructType | EnumType>): void {
  for (const field of layout.fields) {
    const target = namedTypeOf(field.spec);

    if (target === null || found.has(target.stableId)) {
      continue;
    }

    found.set(target.stableId, target);

    if (target.kind === "struct") {
      collectNamedTypes(target.layout, found);
    }
  }
}

// A struct or enum of a namespace the client did not import is still read through the layouts that name it.
function namedTypesOfOtherNamespaces(namespaces: readonly Namespace[]): Map<bigint, StructType | EnumType> {
  const named = new Map<bigint, StructType | EnumType>();

  for (const namespace of namespaces) {
    for (const type of namespace.types) {
      if (type.kind === "component") {
        collectNamedTypes(type.layout, named);
      }
    }

    for (const event of namespace.events) {
      collectNamedTypes(event.layout, named);
    }

    for (const struct of namespace.structs) {
      collectNamedTypes(struct.layout, named);
    }

    for (const resource of namespace.resources) {
      collectNamedTypes(resource.layout, named);
    }
  }

  for (const namespace of namespaces) {
    for (const struct of namespace.structs) {
      named.delete(struct.stableId);
    }

    for (const enumeration of namespace.enums) {
      named.delete(enumeration.stableId);
    }
  }

  return named;
}

// The ids a loaded module gave to the declarations of the namespaces a client imported.
export interface Resolved {
  readonly componentIds: Map<SchemaType, number>;
  readonly eventIndexes: Map<EventType, number>;
  readonly actionIds: Map<ActionType, number>;
  readonly machineIds: Map<Machine, number>;
  readonly valueCapacity: number;
}

// The stable id crosses the C API as two uint32 halves.
function resolveWith(resolve: (low: number, high: number) => number, stableId: bigint): number | null {
  const id = resolve(Number(stableId & 0xffffffffn), Number(stableId >> 32n)) >>> 0;
  return id === Unresolved ? null : id;
}

// An empty `problems` means the client and the module agree.
function resolveNamespaces(module: OlyModule, namespaces: readonly Namespace[]): { resolved: Resolved; problems: string[] } {
  const componentIds = new Map<SchemaType, number>();
  const eventIndexes = new Map<EventType, number>();
  const actionIds = new Map<ActionType, number>();
  const machineIds = new Map<Machine, number>();
  const problems: string[] = [];

  // A state resolves with the id of its machine, which the module writes here.
  const machineScratch = module._malloc(4);

  let valueCapacity = 8;

  for (const namespace of namespaces) {
    for (const type of namespace.types) {
      const componentId = resolveWith((low, high) => module._olyResolveComponent(low, high), type.stableId);

      if (componentId === null) {
        problems.push(`type=${type.name}: the module declares no such type`);
        continue;
      }

      const expectedSize = type.kind === "component" ? type.layout.size : 0;
      const expectedAlignment = type.kind === "component" ? type.layout.alignment : 1;

      const size = module._olyComponentSize(componentId);
      const alignment = module._olyComponentAlignment(componentId);

      if (size !== expectedSize || alignment !== expectedAlignment) {
        problems.push(`type=${type.name}: size ${size} and alignment ${alignment} in WASM, size ${expectedSize} and alignment ${expectedAlignment} in TS`);
      } else {
        const kind = type.kind === "tag" ? "tag" : "type";
        const layout = type.kind === "component" ? type.layout : null;
        const expected: ExpectedDescriptor = { kind, size: expectedSize, alignment: expectedAlignment, layout, valueNames: null };

        checkDescribed(module, problems, "type", type.name, type.stableId, expected, false);
      }

      valueCapacity = Math.max(valueCapacity, expectedSize);
      componentIds.set(type, componentId);
    }

    for (const event of namespace.events) {
      const eventIndex = resolveWith((low, high) => module._olyResolveEvent(low, high), event.stableId);

      if (eventIndex === null) {
        problems.push(`event=${event.name}: the module declares no such event`);
        continue;
      }

      const size = module._olySchemaEventSize(eventIndex);
      const alignment = module._olySchemaEventAlignment(eventIndex);

      if (size !== event.layout.size || alignment !== event.layout.alignment) {
        problems.push(`event=${event.name}: size ${size} and alignment ${alignment} in WASM, size ${event.layout.size} and alignment ${event.layout.alignment} in TS`);
      } else {
        const { layout } = event;
        const expected: ExpectedDescriptor = { kind: "event", size: layout.size, alignment: layout.alignment, layout, valueNames: null };

        checkDescribed(module, problems, "event", event.name, event.stableId, expected, false);
      }

      valueCapacity = Math.max(valueCapacity, event.layout.size);
      eventIndexes.set(event, eventIndex);
    }

    for (const action of namespace.actions) {
      const actionId = resolveWith((low, high) => module._olyResolveAction(low, high), action.stableId);

      if (actionId === null) {
        problems.push(`action=${action.name}: the module declares no such action`);
        continue;
      }

      const kind = actionKindCodes[module._olyActionKind(actionId)];

      if (kind !== action.actionKind) {
        problems.push(`action=${action.name}: kind ${kind ?? "unknown"} in WASM, kind ${action.actionKind} in TS`);
      }

      actionIds.set(action, actionId);
    }

    for (const machine of namespace.machines) {
      const machineId = resolveWith((low, high) => module._olyResolveMachine(low, high), machine.stableId);

      if (machineId === null) {
        problems.push(`machine=${machine.name}: the module declares no such machine`);
        continue;
      }

      const stateCount = module._olyMachineStateCount(machineId);

      if (stateCount !== machine.stateNames.length) {
        problems.push(`machine=${machine.name}: ${stateCount} states in WASM, ${machine.stateNames.length} in TS`);
      }

      machineIds.set(machine, machineId);
    }

    for (const state of namespace.states) {
      const index = resolveWith((low, high) => module._olyResolveState(low, high, machineScratch), state.stableId);

      if (index === null) {
        problems.push(`state=${state.name}: the module declares no such state`);
        continue;
      }

      const machineId = new DataView(module.HEAPU8.buffer).getUint32(machineScratch, true);

      if (machineId !== machineIds.get(state.machine) || index !== state.index) {
        problems.push(`state=${state.name}: index ${index} of machine id ${machineId} in WASM, index ${state.index} of machine ${state.machine.name} in TS`);
      }
    }
  }

  for (const namespace of namespaces) {
    for (const struct of namespace.structs) {
      checkStruct(module, problems, struct);
    }

    for (const enumeration of namespace.enums) {
      checkEnum(module, problems, enumeration);
    }

    for (const resource of namespace.resources) {
      const { layout } = resource;
      const expected: ExpectedDescriptor = { kind: "resource", size: layout.size, alignment: layout.alignment, layout, valueNames: null };

      checkDescribed(module, problems, "resource", resource.name, resource.stableId, expected, true);
    }
  }

  for (const type of namedTypesOfOtherNamespaces(namespaces).values()) {
    if (type.kind === "struct") {
      checkStruct(module, problems, type);
    } else {
      checkEnum(module, problems, type);
    }
  }

  module._free(machineScratch);

  return { resolved: { componentIds, eventIndexes, actionIds, machineIds, valueCapacity }, problems };
}

export class Runtime {

  readonly namespaces: readonly Namespace[];

  readonly #module: OlyModule;
  readonly #bridge: Bridge;
  readonly #resolved: Resolved;
  readonly #statesByMachine = new Map<number, State[]>();
  readonly #engines = new Map<number, Engine>();

  static {
    runtimeInternals = {
      bridgeOf: (runtime) => runtime.#bridge,
      moduleOf: (runtime) => runtime.#module,
      componentIdOf: (runtime, type) => {
        const componentId = runtime.#resolved.componentIds.get(type);

        if (componentId === undefined) {
          throw new ContractError(`type=${type.name}: type does not belong to this runtime`);
        }

        return componentId;
      },
      eventIndexOf: (runtime, type) => {
        const eventIndex = runtime.#resolved.eventIndexes.get(type);

        if (eventIndex === undefined) {
          throw new ContractError(`event=${type.name}: event does not belong to this runtime`);
        }

        // The WASM declares the schema events in schema order: the index the module resolved is the EventTypeId.
        return eventIndex;
      },
      actionIndexOf: (runtime, action) => {
        const actionId = runtime.#resolved.actionIds.get(action);

        if (actionId === undefined) {
          throw new ContractError(`action=${action.name}: action does not belong to this runtime`);
        }

        return actionId;
      },
      machineIdOf: (runtime, machine) => {
        const machineId = runtime.#resolved.machineIds.get(machine);

        if (machineId === undefined) {
          throw new ContractError(`machine=${machine.name}: machine does not belong to this runtime`);
        }

        return machineId;
      },
      stateAt: (runtime, machineId, index) => runtime.#statesByMachine.get(machineId)?.[index] ?? null,
    };
  }

  constructor(module: OlyModule, namespaces: readonly Namespace[], resolved: Resolved) {
    this.#module = module;
    this.namespaces = namespaces;
    this.#resolved = resolved;
    this.#bridge = new Bridge(module, resolved.valueCapacity);

    for (const namespace of namespaces) {
      for (const state of namespace.states) {
        const machineId = resolved.machineIds.get(state.machine);

        if (machineId === undefined) {
          continue;
        }

        const states = this.#statesByMachine.get(machineId) ?? [];

        states[state.index] = state;
        this.#statesByMachine.set(machineId, states);
      }
    }

    module.olyInvokeScript = (engineHandle, kind, id, events, eventCount) => {
      const engine = this.#engines.get(engineHandle);

      if (engine === undefined) {
        throw new ContractError(`olyInvokeScript engine=${engineHandle}: unknown or already disposed Engine`);
      }

      invokeScript(engine, kind, id, events, eventCount);
    };
  }

  createEngine(config: EngineConfig = {}): Engine {
    const fixedHz = config.fixedHz ?? 60;
    const maxStepsPerFrame = config.maxStepsPerFrame ?? 5;
    const maxEventRounds = config.maxEventRounds ?? 16;
    const archetypeIdleCollections = config.archetypeIdleCollections ?? 60;

    if (!Number.isFinite(fixedHz) || fixedHz <= 0) {
      throw new ContractError(`createEngine fixedHz=${fixedHz}: must be a positive number`);
    }

    if (!Number.isInteger(maxStepsPerFrame) || maxStepsPerFrame < 1) {
      throw new ContractError(`createEngine maxStepsPerFrame=${maxStepsPerFrame}: must be a positive integer`);
    }

    if (!Number.isInteger(maxEventRounds) || maxEventRounds < 1) {
      throw new ContractError(`createEngine maxEventRounds=${maxEventRounds}: must be a positive integer`);
    }

    const isIdleCollectionsUint32 = Number.isInteger(archetypeIdleCollections) && archetypeIdleCollections >= 0 && archetypeIdleCollections <= 0xffffffff;

    if (!isIdleCollectionsUint32) {
      throw new ContractError(`createEngine archetypeIdleCollections=${archetypeIdleCollections}: must be an integer from 0 to 4294967295`);
    }

    const handle = this.#bridge.engineCreate(fixedHz, maxStepsPerFrame, maxEventRounds, archetypeIdleCollections);
    const world = new World(this, this.#bridge.engineWorld(handle), false);

    const engine = new Engine(this, handle, world, () => {
      this.#engines.delete(handle);
    });

    this.#engines.set(handle, engine);

    return engine;
  }

  createWorld(): World {
    return new World(this, this.#bridge.worldCreate());
  }
}

export function bridgeOf(runtime: Runtime): Bridge {
  return runtimeInternals.bridgeOf(runtime);
}

export function moduleOf(runtime: Runtime): OlyModule {
  return runtimeInternals.moduleOf(runtime);
}

export function componentIdOf(runtime: Runtime, type: SchemaType): number {
  return runtimeInternals.componentIdOf(runtime, type);
}

export function eventIndexOf(runtime: Runtime, type: EventType): number {
  return runtimeInternals.eventIndexOf(runtime, type);
}

export function actionIndexOf(runtime: Runtime, action: ActionType): number {
  return runtimeInternals.actionIndexOf(runtime, action);
}

export function machineIdOf(runtime: Runtime, machine: Machine): number {
  return runtimeInternals.machineIdOf(runtime, machine);
}

export function activeMachineIdOf(runtime: Runtime, bridge: Bridge, engineHandle: number, machine: Machine, operation: string): number {
  const machineId = machineIdOf(runtime, machine);

  if (stateAt(runtime, machineId, bridge.engineState(engineHandle, machineId)) === null) {
    throw new ContractError(`${operation} machine=${machine.name}: machine is not active`);
  }

  return machineId;
}

/** `null` for the empty state (0xFFFFFFFF), which no schema declares, and for a state of a namespace not imported. */
export function stateAt(runtime: Runtime, machineId: number, index: number): State | null {
  return runtimeInternals.stateAt(runtime, machineId, index);
}

/**
 * Loads the WASM module and resolves each declaration of `namespaces` by its stable id. Rejects with
 * SchemaMismatchError, naming each declaration, when the module has none with that id or its layout or kind differs.
 * The module may declare more than the namespaces name: a client imports only what it uses.
 */
export async function loadRuntime(factory: OlyModuleFactory, namespaces: readonly Namespace[]): Promise<Runtime> {
  const module = await factory();

  if (typeof module._olyWebHostInstallScriptInvoker !== "function") {
    throw new ContractError("the WASM module does not export olyWebHostInstallScriptInvoker: link the game with oly::web_host");
  }

  const { resolved, problems } = resolveNamespaces(module, namespaces);

  if (problems.length > 0) {
    throw new SchemaMismatchError(`the WASM module differs from the TS namespaces: ${problems.join("; ")}; recompile the WASM or regenerate the TS`);
  }

  return new Runtime(module, namespaces, resolved);
}
