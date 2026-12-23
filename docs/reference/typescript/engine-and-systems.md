# Engine, loop and systems in TypeScript

[TypeScript client](README.md) · Contract: [The loop](../contract/loop.md) · C++: [Engine, loop and systems in C++](../cpp/engine-and-systems.md)

The order of a frame, the phases, time, pause and what happens when a system throws are in the [contract](../contract/loop.md). Which systems may run together is in [Declared access and parallel systems](../contract/parallel.md). To call `frame` yourself: [Drive the loop yourself](../../how-to/drive-the-loop-yourself.md).

## Create the engine

### `Runtime.createEngine`

```ts
createEngine(config?: EngineConfig): Engine;
```

Creates an `Engine` and its own `World`, and installs the plugins the game turns on ([Plugins](../plugins/README.md)). The engine takes the events, actions and machines that the WASM module declares. It runs its systems on one thread. A field of `config` that breaks its rule throws `ContractError`: `createEngine fixedHz=<value>: must be a positive number`, `createEngine maxStepsPerFrame=<value>: must be a positive integer`, `createEngine maxEventRounds=<value>: must be a positive integer`.

### `EngineConfig`

```ts
interface EngineConfig {
  fixedHz?: number;
  maxStepsPerFrame?: number;
  maxEventRounds?: number;
  archetypeIdleCollections?: number;
}
```

| Field | Default | Rule | Meaning |
|---|---|---|---|
| `fixedHz` | `60` | a finite number above 0 | fixed steps per second |
| `maxStepsPerFrame` | `5` | an integer, 1 or more | the most fixed steps one `frame` runs |
| `maxEventRounds` | `16` | an integer, 1 or more | the most event rounds in one step |
| `archetypeIdleCollections` | `60` | an integer, 0 or more | the fixed steps an archetype stays empty before the `World` removes it |

### `Engine.dispose`

```ts
dispose(): void;
```

Frees the engine and its `World`. A second call does nothing. It throws `ContractError` during a frame (`dispose: Engine in frame; dispose after the frame`). Any call on the engine, its `actions` or its `schedule` after `dispose` throws `ContractError` (`<operation>: Engine already disposed`).

## The loop

### `Engine.frame`

```ts
frame(nowSeconds: number): void;
```

Advances the fixed-step clock to `nowSeconds` and runs the phases ([The loop](../contract/loop.md)). During the call, structural changes on `engine.world` throw `ContractError`; the contexts make them. An exception from a TypeScript system, handler, task or hook propagates out of `frame` ([When a system throws](#when-a-system-throws)).

| `ContractError` | When |
|---|---|
| `frame: called from inside a system or handler (frame is not reentrant)` | called during a frame |
| `frame: time=<value> is not a finite number` | `nowSeconds` is `NaN` or infinite |
| `frame: time=<value> less than the previous frame's (<previous>)` | the time goes back |

The first `frame` builds the schedule. A cycle of constraints, or two conflicting systems with no order and no [states that keep them apart](../contract/parallel.md#conflicts), stop the WASM module, with one line per problem: `frame: systems "<first>" and "<second>" of phase "<phase>" have no order and "<system>" is exclusive`; in a module built with asserts off, `frame` throws a number instead ([`olyEngineFrame`](../c-api.md#olyengineframe), on `web`).

### `Engine.setHidden`

```ts
setHidden(hidden: boolean): void;
```

Tells the engine whether the page is hidden ([The loop](../contract/loop.md)). [`runInBrowser`](web-host.md#runinbrowser) calls it on every change of the page's visibility.

## Register systems

### `Engine.addSystem`

```ts
addSystem(phase: Phase, name: string, system: SystemFunction): SystemRegistration;
```

Registers a TypeScript system in `phase` and returns its registration. `name` names the system in error messages and in the schedule; it is unique among the engine's systems. The TypeScript systems of one phase run in the order of their registration.

A system of a render phase takes no parameter that reaches the `World` ([A render phase](../cpp/engine-and-systems.md#a-render-phase)), and a TypeScript system takes it, so `addSystem` refuses `Phase.Render`: draw in `Phase.Extract`. A C++ system that `addNativeSystem` registers may run in `Phase.Render`.

| Error | When |
|---|---|
| `ContractError` `addSystem system=<name>: registration during frame` | called during a frame |
| `ContractError` `addSystem system=<name>: registration after the first frame` | called after the first `frame` |
| `ContractError` `addSystem system=<name>: the last frame was interrupted by an exception; call frame before registering` | the last frame threw |
| `ContractError` `addSystem system=<name>: invalid phase=<phase>` | `phase` is not a value of `Phase` |
| `ContractError` `addSystem system=<name>: a TypeScript system takes the World, which Phase.Render does not reach; draw in Phase.Extract` | `phase` is `Phase.Render` |
| the WASM module stops: `addSystem: system "<name>" already registered` | another system has the same name |

```ts
engine.addSystem(Phase.Update, "spin", (context) => {
  context.query({ write: [Rotation] }).eachBlock((block) => {
    const rotation = block.write(Rotation);

    for (let row = 0; row < block.count; ++row) {
      rotation.angle.set(row, rotation.angle.get(row) + Math.PI * context.fixedDeltaTime);
    }
  });
});
```

### `SystemFunction`

```ts
type SystemFunction = (context: SystemContext) => void;
```

### `SystemRegistration`

```ts
interface SystemRegistration {
  readonly id: number;
  whilePaused(): SystemRegistration;
  inState(...states: State[]): SystemRegistration;
  before(other: SystemRegistration | string): SystemRegistration;
  after(other: SystemRegistration | string): SystemRegistration;
}
```

What `addSystem` and `addNativeSystem` return. `id` is the id of the system in the engine. Each option returns the same registration, so they chain:

```ts
engine.addSystem(Phase.UpdateBefore, "resumeOnPress", resumeOnPress).whilePaused().inState(playing);
```

### `SystemRegistration.whilePaused`

```ts
whilePaused(): SystemRegistration;
```

Makes the system run only while the game is paused ([The loop](../contract/loop.md)). It throws `ContractError` for a system of `Phase.Render` (`whilePaused system=<name>: not valid for a system in the render phase`), of `Phase.Extract` (`whilePaused system=<name>: not valid for a system in the extraction phase`) and of `Phase.RebuildDerived` (`whilePaused system=<name>: not valid for a system in the rebuild phase`).

### `SystemRegistration.inState`

```ts
inState(...states: State[]): SystemRegistration;
```

Makes the system run only in the given states, in every phase ([States](../contract/states.md)). A call replaces the restriction of the previous one; an empty list removes it. It throws `ContractError` during a frame (`inState system=<name>: state restriction during frame`), after an interrupted frame, and for a state of another runtime. After the first `frame`, a change that lets two unordered systems [kept apart by their states](../contract/parallel.md#conflicts) run in one state stops the next `frame` for good: destroy the `Engine`.

## Phases and constraints

### `Phase`

```ts
const Phase = { UpdateBefore: 0, Update: 1, UpdateAfter: 2, Render: 3, RebuildDerived: 4, Extract: 5 } as const;
type Phase = (typeof Phase)[keyof typeof Phase];
```

The built-in phases ([The loop](../contract/loop.md)). A phase that a plugin declares has no value here: TypeScript registers systems only in the built-in phases.

### `SystemRegistration.before` and `SystemRegistration.after`

```ts
before(other: SystemRegistration | string): SystemRegistration;
after(other: SystemRegistration | string): SystemRegistration;
```

Makes this system run before, or after, `other`: in the same phase, or in phases in that order. `other` is a registration of the same engine, or the name of a system registered now or later. A name reaches a system that a plugin registers, which has no `SystemRegistration` in TypeScript: the page of each [plugin](../plugins/README.md) lists the names of its systems.

| `ContractError` | When |
|---|---|
| `<before\|after> system=<name>: the other registration belongs to another Engine` | `other` comes from another engine |
| `<before\|after> system=<name>: a system cannot be ordered against itself` | `other` is the same registration |
| `<before\|after> system=<name>: the name of the other system is empty` | `other` is `""` |
| `<before\|after> system=<name>: registration after the first frame` | called during or after the first `frame` |

A name that no system has, and a system ordered against its own name, stop the first `frame` ([`Engine.frame`](#engineframe)): `frame: constraint names system "<name>", which is not registered`, `frame: cycle of system constraints in phase "<phase>": <name> -> <name>`.

A TypeScript system is exclusive: it conflicts with every other system of its phase. A C++ system in the same phase as a TypeScript system needs `before` or `after` against it, or states that never overlap with its states, or the first `frame` stops ([Declared access and parallel systems](../contract/parallel.md)). The TypeScript systems of a phase keep the order of their registration, so one constraint covers several of them: `after` on the first one puts all of them after the C++ system, and `before` on the last one puts all of them before it. Register script systems in the order they run: a constraint that contradicts the order of registration stops the first `frame` with a cycle, which may include that implicit order, an edge the game never wrote.

```ts
const integrate = engine.addNativeSystem(Phase.Update, "integrate");

engine.addSystem(Phase.Update, "steer", steer).before(integrate);
engine.addSystem(Phase.Extract, "draw", draw).after("extractCamera");
```

## C++ systems, handlers and hooks

A web game registers the C++ functions it declares with `OLY_SYSTEM`, `OLY_HANDLER` and `OLY_STATE_HOOK` ([the macros](../cpp/engine-and-systems.md)) by name. The name is looked up once, at registration.

| C++ | Register from TypeScript with |
|---|---|
| `OLY_SYSTEM(name)` | `engine.addNativeSystem(phase, "name")` |
| `OLY_HANDLER(name, Event)` | [`engine.addNativeHandler(Event, "name")`](events.md#engineaddnativehandler) |
| `OLY_STATE_HOOK(name)` | [`engine.addNativeOnEnter(state, "name")`, `engine.addNativeOnExit(state, "name")`](states.md#engineaddnativeonenter-and-engineaddnativeonexit) |

### `Engine.addNativeSystem`

```ts
addNativeSystem(phase: Phase, name: string): SystemRegistration;
```

Registers the C++ system declared with `OLY_SYSTEM(name)` in `phase`. It throws `ContractError` when no C++ system has that name (`addNativeSystem name=<name>: no native system with that name (declare it with OLY_SYSTEM)`), and with the messages of `addSystem` for the other errors.

```ts
engine.addNativeSystem(Phase.Update, "movePlayer").inState(playing);
```

## The contexts

A system receives a `SystemContext`; a handler, a task and a state hook receive a context whose structural changes are direct. A context is valid only during the call it was passed to: any use after the call throws `ContractError` (`<operation> <system|handler|task|hook>=<name>: <class> used outside the <system|handler|task|hook> call`).

| | `SystemContext` | `HandlerContext` | `TaskContext` | `StateContext` |
|---|---|---|---|---|
| `spawn`, `destroy`, `add`, `remove`, `scopeTo` | deferred to the end of the phase | direct | direct | direct |
| members of its own | `phase`, `name`, `interpolation` | `eventType`, `name` | `handle`, `lastRun` | `fromState`, `toState` |

Every context has:

| Member | Page |
|---|---|
| `time`, `fixedDeltaTime`, `paused`, `pause()`, `resume()` | [Time and interpolation](#time-and-interpolation), [Pause](#pause) |
| `query`, `get`, `set`, `has`, `isAlive`, `spawn`, `destroy`, `add`, `remove` | [World and entities](world-and-entities.md), [Queries](queries.md) |
| `emit` | [Events](events.md) |
| `actions` | [Input](input.md) |
| `schedule` | [Schedule](schedule.md) |
| `state`, `requestState`, `scopeTo` | [States](states.md) |

### `SystemContext`

```ts
class SystemContext {
  readonly phase: Phase;
  readonly name: string;
  get interpolation(): number;
  // and the members every context has
}
```

`phase` and `name` are those of the registration.

## Time and interpolation

### `time` and `fixedDeltaTime`

```ts
get time(): number;
get fixedDeltaTime(): number;
```

On `Engine` and on every context. `time` is the game time in seconds ([The loop](../contract/loop.md)). `fixedDeltaTime` is the length of one fixed step in seconds, `1 / fixedHz`.

### `SystemContext.interpolation`

```ts
get interpolation(): number;
```

In `Phase.Extract`, how far, from 0 to 1, the real time is between the last fixed step and the next ([The loop](../contract/loop.md)).

## Pause

### `pause`, `resume` and `paused`

```ts
pause(): void;
resume(): void;
get paused(): boolean;
```

On `Engine` and on every context. `pause` and `resume` pause and resume the game; `paused` reads the state ([The loop](../contract/loop.md)). A system that resumes the game is registered with [`whilePaused`](#systemregistrationwhilepaused).

```ts
engine.addSystem(Phase.UpdateBefore, "pauseOnPress", (context) => {
  if (context.actions.button(pause).pressed) {
    context.pause();
  }
});

engine.addSystem(Phase.UpdateBefore, "resumeOnPress", (context) => {
  if (context.actions.button(pause).pressed) {
    context.resume();
  }
}).whilePaused();
```

## When a system throws

An exception from a TypeScript system, handler, task or hook propagates out of `frame`. [`runInBrowser`](web-host.md#runinbrowser) lets it reach the browser console and keeps the loop running. The next `frame` recovers ([The loop](../contract/loop.md)). Until it does, `addSystem`, `addNativeSystem`, `on`, `addNativeHandler`, `onEnter`, `onExit`, `addNativeOnEnter`, `addNativeOnExit`, `inState` and `save` throw `ContractError` (`<operation> <subject>: the last frame was interrupted by an exception; call frame before registering`).

## Save and restore

What a save holds and when it may be taken are in [Save and restore](../contract/save-and-restore.md).

### `Engine.save`

```ts
save(): Uint8Array;
```

Returns a copy of the snapshot of the game. It throws `ContractError` during a frame (`save: called inside a frame; save between frames`) and after an interrupted frame. A pending event, state request or scheduled task stops the WASM module ([Save and restore](../contract/save-and-restore.md)).

### `Engine.restore`

```ts
restore(bytes: Uint8Array): LoadReport;
```

Loads a snapshot into an engine that has not run a frame and whose `World` has no entity, and returns what it did. A snapshot this build cannot read is refused in the report and changes nothing. It throws `ContractError` after the first `frame` (`restore: called after the first frame; restore before the first frame`). A `World` that holds an entity, or a second restore, stops the WASM module.

```ts
const bytes = engine.save();

const restored = runtime.createEngine();
const report = restored.restore(bytes);

if (report.refusal !== "") {
  console.error(report.refusal);
}
```

### `LoadReport`

```ts
interface LoadReport {
  readonly refusal: string;
  readonly droppedTypes: readonly string[];
  readonly droppedFields: readonly string[];
  readonly zeroedFields: readonly string[];
  readonly droppedMachines: readonly string[];
  readonly startedMachines: readonly string[];
}
```

| Field | Holds |
|---|---|
| `refusal` | empty when the snapshot was loaded; otherwise why it was refused |
| `droppedTypes` | the qualified names in the snapshot that this build does not declare |
| `droppedFields` | `<type>.<field>`: saved, absent now |
| `zeroedFields` | `<type>.<field>`: absent from the snapshot, zero (or `NullEntity`) now |
| `droppedMachines` | the saved machines that this build does not declare |
| `startedMachines` | the machines the snapshot lacks: they start in their first state |
