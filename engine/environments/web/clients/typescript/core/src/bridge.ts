import { entityGeneration, entityIndex, packEntity, type Entity } from "./entity.js";
import type { BigScalarType, NumberScalarType } from "./layout.js";
import type { LoadReport } from "./load_report.js";
import type { OlyModule } from "./module.js";

// Views over the whole WASM buffer. The buffer changes when memory grows: `refresh` recreates the views.
export class Heap {

  buffer!: ArrayBuffer;
  u8!: Uint8Array;
  i8!: Int8Array;
  u16!: Uint16Array;
  i16!: Int16Array;
  u32!: Uint32Array;
  i32!: Int32Array;
  f32!: Float32Array;
  f64!: Float64Array;
  i64!: BigInt64Array;
  u64!: BigUint64Array;

  constructor(buffer: ArrayBuffer) {
    this.refresh(buffer);
  }

  refresh(buffer: ArrayBuffer): void {
    this.buffer = buffer;
    this.u8 = new Uint8Array(buffer);
    this.i8 = new Int8Array(buffer);
    this.u16 = new Uint16Array(buffer);
    this.i16 = new Int16Array(buffer);
    this.u32 = new Uint32Array(buffer);
    this.i32 = new Int32Array(buffer);
    this.f32 = new Float32Array(buffer);
    this.f64 = new Float64Array(buffer);
    this.i64 = new BigInt64Array(buffer);
    this.u64 = new BigUint64Array(buffer);
  }
}

export function readScalar(heap: Heap, type: NumberScalarType, address: number): number {
  switch (type) {
    case "f32":
      return heap.f32[address >> 2]!;
    case "f64":
      return heap.f64[address >> 3]!;
    case "i8":
      return heap.i8[address]!;
    case "u8":
      return heap.u8[address]!;
    case "i16":
      return heap.i16[address >> 1]!;
    case "u16":
      return heap.u16[address >> 1]!;
    case "i32":
      return heap.i32[address >> 2]!;
    case "u32":
      return heap.u32[address >> 2]!;
    case "entity":
      return packEntity(heap.u32[address >> 2]!, heap.u32[(address >> 2) + 1]!);
  }
}

export function writeScalar(heap: Heap, type: NumberScalarType, address: number, value: number): void {
  switch (type) {
    case "f32":
      heap.f32[address >> 2] = value;
      return;
    case "f64":
      heap.f64[address >> 3] = value;
      return;
    case "i8":
      heap.i8[address] = value;
      return;
    case "u8":
      heap.u8[address] = value;
      return;
    case "i16":
      heap.i16[address >> 1] = value;
      return;
    case "u16":
      heap.u16[address >> 1] = value;
      return;
    case "i32":
      heap.i32[address >> 2] = value;
      return;
    case "u32":
      heap.u32[address >> 2] = value;
      return;
    case "entity":
      heap.u32[address >> 2] = entityIndex(value);
      heap.u32[(address >> 2) + 1] = entityGeneration(value);

      return;
  }
}

// A 64-bit integer reads as a bigint, which allocates: use the views (`raw()`) for a hot loop.
export function readBigScalar(heap: Heap, type: BigScalarType, address: number): bigint {
  return type === "i64" ? heap.i64[address >> 3]! : heap.u64[address >> 3]!;
}

export function writeBigScalar(heap: Heap, type: BigScalarType, address: number, value: bigint): void {
  if (type === "i64") {
    heap.i64[address >> 3] = value;
  } else {
    heap.u64[address >> 3] = value;
  }
}

// Scratch area: output OlyEntity (8 B), descriptors pointer (4 B), block count (4 B), value of a
// component or event (`valueCapacity` B) and, last, the checkInvariants message.
const OutputOffset = 0;
const DescriptorsOffset = 8;
const BlockCountOffset = 12;
const ValueOffset = 16;
const MessageCapacity = 256;

const InitialIdCapacity = 32;
const InitialStringCapacity = 64;

// The only place that calls WASM exports. Every call that may allocate in the WASM ends in `sync()`.
export class Bridge {

  readonly module: OlyModule;
  readonly heap: Heap;

  private scratch: number;
  private valueCapacity: number;
  private idsPointer: number;
  private idsCapacity = InitialIdCapacity;
  private stringPointer: number;
  private stringCapacity = InitialStringCapacity;

  // `valueCapacity` is the size of the largest component or event the client declares.
  constructor(module: OlyModule, valueCapacity: number) {
    this.module = module;
    this.heap = new Heap(module.HEAPU8.buffer as ArrayBuffer);

    this.valueCapacity = Math.max(8, valueCapacity);
    this.scratch = this.allocate(ValueOffset + this.valueCapacity + MessageCapacity);
    this.idsPointer = this.allocate(this.idsCapacity * 4);
    this.stringPointer = this.allocate(this.stringCapacity);
  }

  // Scratch area to build the value of a component or event (zeroed by the caller).
  get valuePointer(): number {
    return this.scratch + ValueOffset;
  }

  get valueCapacityBytes(): number {
    return this.valueCapacity;
  }

  sync(): void {
    const buffer = this.module.HEAPU8.buffer as ArrayBuffer;

    if (buffer !== this.heap.buffer) {
      this.heap.refresh(buffer);
    }
  }

  allocate(bytes: number): number {
    const pointer = this.module._malloc(bytes) >>> 0;

    this.sync();

    return pointer;
  }

  free(pointer: number): void {
    this.module._free(pointer);
  }

  worldCreate(): number {
    const world = this.module._olyWorldCreate() >>> 0;

    this.sync();

    return world;
  }

  worldDestroy(world: number): void {
    this.module._olyWorldDestroy(world);
  }

  spawn(world: number): Entity {
    this.module._olyEntitySpawn(world, this.scratch + OutputOffset);
    this.sync();

    const base = (this.scratch + OutputOffset) >> 2;

    return packEntity(this.heap.u32[base]!, this.heap.u32[base + 1]!);
  }

  destroy(world: number, entity: Entity): void {
    this.module._olyEntityDestroy(world, entityIndex(entity), entityGeneration(entity));
    this.sync();
  }

  isAlive(world: number, entity: Entity): boolean {
    return this.module._olyEntityIsAlive(world, entityIndex(entity), entityGeneration(entity)) === 1;
  }

  add(world: number, entity: Entity, componentId: number, valuePointer: number): void {
    this.module._olyComponentAdd(world, entityIndex(entity), entityGeneration(entity), componentId, valuePointer);
    this.sync();
  }

  remove(world: number, entity: Entity, componentId: number): void {
    this.module._olyComponentRemove(world, entityIndex(entity), entityGeneration(entity), componentId);
    this.sync();
  }

  has(world: number, entity: Entity, componentId: number): boolean {
    return this.module._olyComponentHas(world, entityIndex(entity), entityGeneration(entity), componentId) === 1;
  }

  // Address of the component, or 0 if the entity is dead, the component is absent or is a tag.
  get(world: number, entity: Entity, componentId: number): number {
    return this.module._olyComponentGet(world, entityIndex(entity), entityGeneration(entity), componentId) >>> 0;
  }

  // Same as get, without marking the component as changed: for a read that copies the value out.
  getConst(world: number, entity: Entity, componentId: number): number {
    return this.module._olyComponentGetConst(world, entityIndex(entity), entityGeneration(entity), componentId) >>> 0;
  }

  queryCreate(world: number, ids: readonly number[], readCount: number, writeCount: number, withCount: number, withoutCount: number): number {
    if (ids.length > this.idsCapacity) {
      this.free(this.idsPointer);
      this.idsCapacity = Math.max(ids.length, this.idsCapacity * 2);
      this.idsPointer = this.allocate(this.idsCapacity * 4);
    }

    const base = this.idsPointer >> 2;

    ids.forEach((id, position) => {
      this.heap.u32[base + position] = id;
    });

    const query = this.module._olyQueryCreate(world, this.idsPointer, readCount, writeCount, withCount, withoutCount) >>> 0;

    this.sync();

    return query;
  }

  queryBegin(world: number, query: number): { iteration: number; blockCount: number; descriptors: number } {
    const iteration = this.module._olyQueryBegin(world, query, this.scratch + BlockCountOffset, this.scratch + DescriptorsOffset) >>> 0;

    this.sync();

    return {
      iteration,
      blockCount: this.heap.u32[(this.scratch + BlockCountOffset) >> 2]!,
      descriptors: this.heap.u32[(this.scratch + DescriptorsOffset) >> 2]!,
    };
  }

  queryEnd(world: number, iteration: number): void {
    this.module._olyQueryEnd(world, iteration);
  }

  engineCreate(fixedHz: number, maxStepsPerFrame: number, maxEventRounds: number, archetypeIdleCollections: number): number {
    const engine = this.module._olyEngineCreate(fixedHz, maxStepsPerFrame, maxEventRounds, 1, archetypeIdleCollections, 0) >>> 0;

    this.module._olyWebHostInstallScriptInvoker(engine);
    this.sync();

    return engine;
  }

  engineDestroy(engine: number): void {
    this.module._olyEngineDestroy(engine);
  }

  engineWorld(engine: number): number {
    return this.module._olyEngineWorld(engine) >>> 0;
  }

  // A TS system may throw: the JS exception crosses the WASM and memory may have grown in between.
  engineFrame(engine: number, nowSeconds: number): void {
    try {
      this.module._olyEngineFrame(engine, nowSeconds);
    } finally {
      this.sync();
    }
  }

  engineSetHidden(engine: number, hidden: boolean): void {
    this.module._olyEngineSetHidden(engine, hidden ? 1 : 0);
    this.sync();
  }

  enginePause(engine: number): void {
    this.module._olyEnginePause(engine);
  }

  engineResume(engine: number): void {
    this.module._olyEngineResume(engine);
  }

  engineIsPaused(engine: number): boolean {
    return this.module._olyEngineIsPaused(engine) === 1;
  }

  engineTime(engine: number): number {
    return this.module._olyEngineTime(engine);
  }

  engineFixedDeltaTime(engine: number): number {
    return this.module._olyEngineFixedDeltaTime(engine);
  }

  engineInterpolation(engine: number): number {
    return this.module._olyEngineInterpolation(engine);
  }

  // A copy of the save: the engine owns the original until the next save.
  engineSave(engine: number): Uint8Array {
    const size = this.module._olyEngineSave(engine) >>> 0;

    this.sync();

    const pointer = this.module._olyEngineSaveData(engine) >>> 0;

    return this.heap.u8.slice(pointer, pointer + size);
  }

  engineRestore(engine: number, bytes: Uint8Array): LoadReport {
    const pointer = this.allocate(Math.max(bytes.length, 1));

    this.heap.u8.set(bytes, pointer);

    try {
      this.module._olyEngineRestore(engine, pointer, bytes.length);
    } finally {
      this.free(pointer);
      this.sync();
    }

    const list = (index: number): string[] => {
      const count = this.module._olyEngineLoadReportCount(engine, index) >>> 0;
      const items: string[] = [];

      for (let item = 0; item < count; ++item) {
        const itemPointer = this.module._olyEngineLoadReportItem(engine, index, item) >>> 0;

        items.push(this.readString(itemPointer));
      }

      return items;
    };

    return {
      refusal: this.readString(this.module._olyEngineLoadRefusal(engine) >>> 0),
      droppedTypes: list(0),
      droppedFields: list(1),
      zeroedFields: list(2),
      droppedMachines: list(3),
      startedMachines: list(4),
    };
  }

  private readString(pointer: number): string {
    let end = pointer;

    while (this.heap.u8[end] !== 0) {
      ++end;
    }

    return new TextDecoder().decode(this.heap.u8.subarray(pointer, end));
  }

  // 0xFFFFFFFF (OLY_INVALID_SYSTEM) if the native name does not exist.
  addNativeSystem(engine: number, phase: number, name: string): number {
    const id = this.module._olyEngineAddNativeSystem(engine, phase, this.writeString(name)) >>> 0;

    this.sync();

    return id;
  }

  addScriptSystem(engine: number, phase: number, name: string): number {
    const id = this.module._olyEngineAddScriptSystem(engine, phase, this.writeString(name)) >>> 0;

    this.sync();

    return id;
  }

  // The first system runs before the second; checked when registration closes, at the first frame.
  orderSystems(engine: number, firstSystemId: number, secondSystemId: number): void {
    this.module._olyEngineOrderSystems(engine, firstSystemId, secondSystemId);
    this.sync();
  }

  // The first frame refuses a name no system has.
  orderSystemByName(engine: number, systemId: number, before: boolean, otherSystem: string): void {
    this.module._olyEngineOrderSystemByName(engine, systemId, before ? 1 : 0, this.writeString(otherSystem));
    this.sync();
  }

  // 0xFFFFFFFF (OLY_INVALID_HANDLER) if the native name does not exist; 0xFFFFFFFE (OLY_HANDLER_TYPE_MISMATCH) if it is of another type.
  addNativeHandler(engine: number, eventType: number, name: string): number {
    const id = this.module._olyEngineAddNativeHandler(engine, eventType, this.writeString(name)) >>> 0;

    this.sync();

    return id;
  }

  addScriptHandler(engine: number, eventType: number, name: string): number {
    const id = this.module._olyEngineAddScriptHandler(engine, eventType, this.writeString(name)) >>> 0;

    this.sync();

    return id;
  }

  // Copies the value into the WASM event queue, which may grow memory.
  engineEmit(engine: number, eventType: number, valuePointer: number): void {
    this.module._olyEngineEmit(engine, eventType, valuePointer);
    this.sync();
  }

  // Discarding tasks calls into JS and may grow the WASM memory.
  engineScheduleScriptTask(engine: number, delaySeconds: number, intervalSeconds: number, scriptId: number): { slot: number; generation: number } {
    this.module._olyEngineScheduleScriptTask(engine, delaySeconds, intervalSeconds, scriptId, this.scratch + OutputOffset);
    this.sync();

    const base = (this.scratch + OutputOffset) >> 2;

    return { slot: this.heap.u32[base]!, generation: this.heap.u32[base + 1]! };
  }

  engineCancelTask(engine: number, slot: number, generation: number): boolean {
    const cancelled = this.module._olyEngineCancelTask(engine, slot, generation) !== 0;

    this.sync();

    return cancelled;
  }

  engineIsTaskPending(engine: number, slot: number, generation: number): boolean {
    return this.module._olyEngineIsTaskPending(engine, slot, generation) !== 0;
  }

  setWhilePaused(engine: number, systemId: number, whilePaused: boolean): void {
    this.module._olyEngineSetWhilePaused(engine, systemId, whilePaused ? 1 : 0);
  }

  engineRequestState(engine: number, machine: number, state: number): void {
    this.module._olyEngineRequestState(engine, machine, state);
  }

  engineState(engine: number, machine: number): number {
    return this.module._olyEngineState(engine, machine) >>> 0;
  }

  engineBindSubMachine(engine: number, child: number, parentMachine: number, parentState: number): void {
    this.module._olyEngineBindSubMachine(engine, child, parentMachine, parentState);
  }

  engineSetSystemStates(engine: number, systemId: number, machine: number, mask: number): void {
    this.module._olyEngineSetSystemStates(engine, systemId, machine, mask);
  }

  engineSetHandlerStates(engine: number, handlerId: number, machine: number, mask: number): void {
    this.module._olyEngineSetHandlerStates(engine, handlerId, machine, mask);
  }

  // An unknown native name comes back as 0xFFFFFFFF.
  engineAddNativeStateHook(engine: number, when: number, machine: number, state: number, name: string): number {
    const id = this.module._olyEngineAddNativeStateHook(engine, when, machine, state, this.writeString(name)) >>> 0;

    this.sync();

    return id;
  }

  engineAddScriptStateHook(engine: number, when: number, machine: number, state: number, name: string): number {
    const id = this.module._olyEngineAddScriptStateHook(engine, when, machine, state, this.writeString(name)) >>> 0;

    this.sync();

    return id;
  }

  directSpawn(engine: number): Entity {
    this.module._olyDirectSpawn(engine, this.scratch + OutputOffset);
    this.sync();

    const base = (this.scratch + OutputOffset) >> 2;

    return packEntity(this.heap.u32[base]!, this.heap.u32[base + 1]!);
  }

  contextScopeTo(engine: number, entity: Entity, machine: number): void {
    this.module._olyContextScopeTo(engine, entityIndex(entity), entityGeneration(entity), machine);
    this.sync();
  }

  engineScopeTaskTo(engine: number, slot: number, generation: number, machine: number): boolean {
    return this.module._olyEngineScopeTaskTo(engine, slot, generation, machine) !== 0;
  }

  engineBindButton(engine: number, action: number, usage: number): void {
    this.module._olyEngineBindButton(engine, action, usage);
    this.sync();
  }

  engineBindAxis2d(engine: number, action: number, up: number, down: number, left: number, right: number): void {
    this.module._olyEngineBindAxis2d(engine, action, up, down, left, right);
    this.sync();
  }

  engineClearBindings(engine: number, action: number): void {
    this.module._olyEngineClearBindings(engine, action);
  }

  engineIsBound(engine: number, usage: number): boolean {
    return this.module._olyEngineIsBound(engine, usage) === 1;
  }

  engineButtonDown(engine: number, usage: number): void {
    this.module._olyEngineButtonDown(engine, usage);
    this.sync();
  }

  engineButtonUp(engine: number, usage: number): void {
    this.module._olyEngineButtonUp(engine, usage);
    this.sync();
  }

  enginePointerMove(engine: number, x: number, y: number): void {
    this.module._olyEnginePointerMove(engine, x, y);
    this.sync();
  }

  engineReleaseAll(engine: number): void {
    this.module._olyEngineReleaseAll(engine);
    this.sync();
  }

  // Stable until engineDestroy: the core declares all schema actions at creation.
  engineActionSnapshot(engine: number): number {
    return this.module._olyEngineActionSnapshot(engine) >>> 0;
  }

  systemSpawn(engine: number): Entity {
    this.module._olySystemSpawn(engine, this.scratch + OutputOffset);
    this.sync();

    const base = (this.scratch + OutputOffset) >> 2;

    return packEntity(this.heap.u32[base]!, this.heap.u32[base + 1]!);
  }

  systemDestroy(engine: number, entity: Entity): void {
    this.module._olySystemDestroy(engine, entityIndex(entity), entityGeneration(entity));
    this.sync();
  }

  systemAdd(engine: number, entity: Entity, componentId: number, valuePointer: number): void {
    this.module._olySystemAdd(engine, entityIndex(entity), entityGeneration(entity), componentId, valuePointer);
    this.sync();
  }

  systemRemove(engine: number, entity: Entity, componentId: number): void {
    this.module._olySystemRemove(engine, entityIndex(entity), entityGeneration(entity), componentId);
    this.sync();
  }

  // UTF-8 + NUL in a growing scratch area; the pointer is valid until the next call.
  writeString(text: string): number {
    const bytes = new TextEncoder().encode(text);

    if (bytes.length + 1 > this.stringCapacity) {
      this.free(this.stringPointer);
      this.stringCapacity = Math.max(bytes.length + 1, this.stringCapacity * 2);
      this.stringPointer = this.allocate(this.stringCapacity);
    }

    this.heap.u8.set(bytes, this.stringPointer);
    this.heap.u8[this.stringPointer + bytes.length] = 0;

    return this.stringPointer;
  }

  checkInvariants(world: number): string | null {
    const message = this.scratch + ValueOffset + this.valueCapacity;
    const consistent = this.module._olyWorldCheckInvariants(world, message, MessageCapacity) === 1;

    this.sync();

    if (consistent) {
      return null;
    }

    let end = message;

    while (this.heap.u8[end] !== 0) {
      ++end;
    }

    return new TextDecoder().decode(this.heap.u8.subarray(message, end));
  }
}
