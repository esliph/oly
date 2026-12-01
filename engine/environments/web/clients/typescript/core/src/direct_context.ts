import type { ActionMap } from "./action_map.js";
import type { Bridge } from "./bridge.js";
import { assertContextActive, EngineContext, type ContextKind } from "./context.js";
import { formatEntity, type Entity } from "./entity.js";
import { ContractError } from "./errors.js";
import { activeMachineIdOf, type Runtime } from "./runtime.js";
import type { Scheduler } from "./scheduler.js";
import type { ComponentType, Fields, Machine, SchemaType, ValueInput } from "./schema.js";
import { spawnWith, type SpawnValues, type World } from "./world.js";

/**
 * Base of HandlerContext, TaskContext and StateContext: direct structural changes. `spawn` goes through the engine
 * (the entity is born unscoped) and the rest delegates to the World. They run outside any iteration, so the
 * entity named in an event or a task may already be dead (check with isAlive).
 */
export class DirectContext extends EngineContext {
  readonly #runtime: Runtime;
  readonly #world: World;
  readonly #bridge: Bridge;
  readonly #engineHandle: number;

  constructor(kind: ContextKind, name: string, runtime: Runtime, bridge: Bridge, engineHandle: number, world: World, actions: ActionMap, scheduler: Scheduler) {
    super(kind, name, runtime, bridge, engineHandle, world, actions, scheduler);
    this.#runtime = runtime;
    this.#world = world;
    this.#bridge = bridge;
    this.#engineHandle = engineHandle;
  }

  /** The entity is born unscoped: it stays until `scopeTo` ties it to a machine. */
  spawn<const Ts extends readonly SchemaType[]>(types: Ts, values?: SpawnValues<Ts>): Entity {
    assertContextActive(this, "spawn");

    return spawnWith(this.#world, types, values as Readonly<Record<string, Readonly<Record<string, unknown>>>> | undefined, () => this.#bridge.directSpawn(this.#engineHandle));
  }

  /**
   * The entity is destroyed when the machine changes state or stops. Throws ContractError for a dead entity, a machine that
   * is not declared or one that is not active.
   */
  scopeTo(entity: Entity, machine: Machine): void {
    assertContextActive(this, "scopeTo");

    if (!this.#world.isAlive(entity)) {
      throw new ContractError(`scopeTo entity=${formatEntity(entity)}: dead entity`);
    }

    this.#bridge.contextScopeTo(this.#engineHandle, entity, activeMachineIdOf(this.#runtime, this.#bridge, this.#engineHandle, machine, "scopeTo"));
  }

  destroy(entity: Entity): void {
    assertContextActive(this, "destroy");

    this.#world.destroy(entity);
  }

  add<F extends Fields>(entity: Entity, type: ComponentType<string, F>, value?: ValueInput<F>): void;
  add(entity: Entity, type: SchemaType): void;
  add(entity: Entity, type: SchemaType, value?: Readonly<Record<string, unknown>>): void {
    assertContextActive(this, "add");

    if (type.kind === "component") {
      this.#world.add(entity, type, value as ValueInput<Fields>);
    } else {
      this.#world.add(entity, type);
    }
  }

  remove(entity: Entity, type: SchemaType): void {
    assertContextActive(this, "remove");

    this.#world.remove(entity, type);
  }
}
