// Internal surface: for the engine's sibling packages (web-host, testing). Games do not import from here.
export { Bridge, Heap, readBigScalar, readScalar, writeBigScalar, writeScalar } from "./bridge.js";
export { MaxEntityGeneration, packEntity } from "./entity.js";
export { makeView } from "./fields.js";
export { scalarSize } from "./layout.js";
export { readValue, writeFields } from "./values.js";
export type { OlyModule } from "./module.js";
export { firstDifference, type ExpectedDescriptor } from "./load_check.js";
export { engineHandleOf } from "./engine.js";
export { scriptTaskCount } from "./scheduler.js";
export { buttonUsages, isButtonName } from "./buttons.js";
export { actionIndexOf, bridgeOf, componentIdOf, eventIndexOf, machineIdOf, moduleOf, stateAt } from "./runtime.js";
export { stateMaskOf } from "./state_mask.js";
