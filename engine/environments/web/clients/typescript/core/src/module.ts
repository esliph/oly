// Oly's Emscripten module: C API exports (prefix `_`) and the heap. Pointers and handles are `number`.
export interface OlyModule {
  HEAPU8: Uint8Array;
  _malloc(bytes: number): number;
  _free(pointer: number): void;

  _olyWorldCreate(): number;
  _olyWorldDestroy(world: number): void;
  // The stable id crosses as two uint32 halves; 0xFFFFFFFF (read with `>>> 0`) is OLY_UNRESOLVED.
  _olyResolveComponent(stableIdLow: number, stableIdHigh: number): number;
  _olyResolveEvent(stableIdLow: number, stableIdHigh: number): number;
  _olyResolveAction(stableIdLow: number, stableIdHigh: number): number;
  _olyResolveMachine(stableIdLow: number, stableIdHigh: number): number;
  // The index of the state in its machine; the MachineId is written to the uint32 at machineOut.
  _olyResolveState(stableIdLow: number, stableIdHigh: number, machineOut: number): number;
  _olyMachineStateCount(machine: number): number;
  _olyComponentSize(componentId: number): number;
  _olyComponentAlignment(componentId: number): number;
  _olySchemaEventSize(eventIndex: number): number;
  _olySchemaEventAlignment(eventIndex: number): number;
  _olyActionKind(action: number): number;
  // The reflection table: an index is what _olyReflectionFind returned, or below _olyReflectionCount(). A name is a pointer to a NUL-terminated string.
  _olyReflectionCount(): number;
  _olyReflectionFind(stableIdLow: number, stableIdHigh: number): number;
  _olyReflectionName(index: number): number;
  _olyReflectionKind(index: number): number;
  _olyReflectionSize(index: number): number;
  _olyReflectionAlignment(index: number): number;
  _olyReflectionHasPadding(index: number): number;
  _olyReflectionFieldCount(index: number): number;
  _olyReflectionFieldName(index: number, field: number): number;
  _olyReflectionField(index: number, field: number, out: number): void;
  _olyReflectionEnumValueCount(index: number): number;
  _olyReflectionEnumValueName(index: number, value: number): number;
  _olyEntitySpawn(world: number, out: number): void;
  _olyEntityDestroy(world: number, index: number, generation: number): void;
  _olyEntityIsAlive(world: number, index: number, generation: number): number;
  _olyComponentAdd(world: number, index: number, generation: number, componentId: number, value: number): void;
  _olyComponentRemove(world: number, index: number, generation: number, componentId: number): void;
  _olyComponentHas(world: number, index: number, generation: number, componentId: number): number;
  _olyComponentGet(world: number, index: number, generation: number, componentId: number): number;
  _olyComponentGetConst(world: number, index: number, generation: number, componentId: number): number;
  _olyQueryCreate(
    world: number,
    componentIds: number,
    readCount: number,
    writeCount: number,
    withCount: number,
    withoutCount: number,
  ): number;
  _olyQueryBegin(world: number, query: number, outBlockCount: number, outDescriptors: number): number;
  _olyQueryEnd(world: number, iteration: number): void;
  _olyWorldCheckInvariants(world: number, message: number, capacity: number): number;

  _olyEngineCreate(fixedHz: number, maxStepsPerFrame: number, maxEventRounds: number, threadCount: number, archetypeIdleCollections: number, pipelined: number): number;
  _olyEngineDestroy(engine: number): void;
  _olyEngineWorld(engine: number): number;
  _olyWebHostInstallScriptInvoker(engine: number): void;
  _olyEngineEmit(engine: number, eventType: number, value: number): void;
  _olyEngineAddNativeHandler(engine: number, eventType: number, name: number): number;
  _olyEngineAddScriptHandler(engine: number, eventType: number, name: number): number;
  _olyEngineScheduleScriptTask(engine: number, delaySeconds: number, intervalSeconds: number, scriptId: number, out: number): void;
  _olyEngineCancelTask(engine: number, slot: number, generation: number): number;
  _olyEngineIsTaskPending(engine: number, slot: number, generation: number): number;
  _olyEngineFrame(engine: number, nowSeconds: number): void;
  _olyEngineSetHidden(engine: number, hidden: number): void;
  _olyEnginePause(engine: number): void;
  _olyEngineResume(engine: number): void;
  _olyEngineIsPaused(engine: number): number;
  _olyEngineTime(engine: number): number;
  _olyEngineFixedDeltaTime(engine: number): number;
  _olyEngineInterpolation(engine: number): number;
  _olyEngineSave(engine: number): number;
  _olyEngineSaveData(engine: number): number;
  _olyEngineRestore(engine: number, bytes: number, size: number): number;
  _olyEngineLoadRefusal(engine: number): number;
  _olyEngineLoadReportCount(engine: number, list: number): number;
  _olyEngineLoadReportItem(engine: number, list: number, index: number): number;
  _olyEngineAddNativeSystem(engine: number, phase: number, name: number): number;
  _olyEngineAddScriptSystem(engine: number, phase: number, name: number): number;
  _olyEngineOrderSystems(engine: number, firstSystemId: number, secondSystemId: number): void;
  _olyEngineOrderSystemByName(engine: number, systemId: number, before: number, otherSystem: number): void;
  _olyEngineSetWhilePaused(engine: number, systemId: number, whilePaused: number): void;
  _olyEngineRequestState(engine: number, machine: number, state: number): void;
  _olyEngineState(engine: number, machine: number): number;
  _olyEngineBindSubMachine(engine: number, child: number, parentMachine: number, parentState: number): void;
  _olyEngineSetSystemStates(engine: number, systemId: number, machine: number, stateMask: number): void;
  _olyEngineSetHandlerStates(engine: number, handlerId: number, machine: number, stateMask: number): void;
  _olyEngineAddNativeStateHook(engine: number, when: number, machine: number, state: number, name: number): number;
  _olyEngineAddScriptStateHook(engine: number, when: number, machine: number, state: number, name: number): number;
  _olyDirectSpawn(engine: number, out: number): void;
  _olyContextScopeTo(engine: number, index: number, generation: number, machine: number): void;
  _olyEngineScopeTaskTo(engine: number, slot: number, generation: number, machine: number): number;
  _olyEngineBindButton(engine: number, action: number, button: number): void;
  _olyEngineBindAxis2d(engine: number, action: number, up: number, down: number, left: number, right: number): void;
  _olyEngineClearBindings(engine: number, action: number): void;
  _olyEngineIsBound(engine: number, button: number): number;
  _olyEngineButtonDown(engine: number, button: number): void;
  _olyEngineButtonUp(engine: number, button: number): void;
  _olyEnginePointerMove(engine: number, x: number, y: number): void;
  _olyEngineReleaseAll(engine: number): void;
  _olyEngineActionSnapshot(engine: number): number;
  _olySystemSpawn(engine: number, out: number): void;
  _olySystemDestroy(engine: number, index: number, generation: number): void;
  _olySystemAdd(engine: number, index: number, generation: number, componentId: number, value: number): void;
  _olySystemRemove(engine: number, index: number, generation: number, componentId: number): void;

  // Called by the web host's script invoker (olyWebHostInstallScriptInvoker): the Runtime installs it once and dispatches by engine.
  olyInvokeScript?: (engine: number, kind: number, id: number, events: number, eventCount: number) => void;
}

export type OlyModuleFactory = () => Promise<OlyModule>;
