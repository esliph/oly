import assert from "node:assert/strict";
import { test } from "node:test";

import { ContractError, Phase } from "@oly/core";
import type { Engine, SystemContext } from "@oly/core";
import { moduleOf } from "@oly/core/internal";

import { Counter, Position, Trace, loadFixture } from "./fixture.js";

const { runtime, fixture } = await loadFixture();

const StepSeconds = 1 / 60;

function createEngine(): Engine {
  return runtime.createEngine({ fixedHz: 60 });
}

test("createEngine refuses an archetypeIdleCollections outside 0 to 4294967295", () => {
  for (const bad of [-1, 1.5, 4294967296]) {
    assert.throws(() => runtime.createEngine({ fixedHz: 60, archetypeIdleCollections: bad }), ContractError);
  }
});

// The first frame closes the registration of systems, so it comes after the test registers them.
function stepper(engine: Engine): () => void {
  let step = 0;

  return () => {
    if (step === 0) {
      engine.frame(0);
    }

    ++step;
    engine.frame(step * StepSeconds);
  };
}

function withEngine(body: (engine: Engine) => void): void {
  const engine = createEngine();

  try {
    body(engine);

    assert.equal(engine.world.checkInvariants(), null);
  } finally {
    engine.dispose();
  }
}

function appendDigit(entity: number, digit: number): (context: SystemContext) => void {
  return (context) => {
    const trace = context.get(entity, Trace);

    context.set(entity, Trace, { value: trace.value * 10 + digit });
  };
}

test("script systems of a phase run in declaration order", () => {
  withEngine((engine) => {
    const entity = engine.world.spawn([Trace], { "game::Trace": { value: 0 } });

    engine.addSystem(Phase.Update, "z", appendDigit(entity, 1));
    engine.addSystem(Phase.Update, "a", appendDigit(entity, 2));
    engine.addSystem(Phase.UpdateBefore, "b", appendDigit(entity, 3));

    stepper(engine)();

    assert.equal(engine.world.get(entity, Trace).value, 312);
  });
});

test("a RebuildDerived system runs once, on the first frame", () => {
  withEngine((engine) => {
    let rebuilds = 0;

    engine.addSystem(Phase.RebuildDerived, "rebuild", () => {
      ++rebuilds;
    });

    const step = stepper(engine);

    step();
    step();
    step();

    assert.equal(rebuilds, 1);
  });
});

test("registration.after orders a script system after a native one", () => {
  withEngine((engine) => {
    const entity = engine.world.spawn([Trace], { "game::Trace": { value: 0 } });
    const u2 = engine.addSystem(Phase.Update, "u2", appendDigit(entity, 2));

    engine.addSystem(Phase.UpdateBefore, "b1", appendDigit(entity, 1));

    const nine = engine.addNativeSystem(Phase.Update, "appendNine").after(u2);

    engine.addSystem(Phase.Update, "u3", appendDigit(entity, 3)).after(nine);

    stepper(engine)();

    assert.equal(engine.world.get(entity, Trace).value, 1293);
  });
});

test("before with a registration of another engine is ContractError", () => {
  const first = createEngine();
  const second = createEngine();

  try {
    const own = first.addSystem(Phase.Update, "own", () => {});
    const foreign = second.addSystem(Phase.Update, "foreign", () => {});

    assert.throws(() => own.before(foreign), ContractError);
    assert.throws(() => own.after(foreign), ContractError);
  } finally {
    first.dispose();
    second.dispose();
  }
});

test("a system ordered after a plugin's extraction system by name sees what it extracted this frame", () => {
  withEngine((engine) => {
    const entity = engine.world.spawn([Counter], { "counting::Counter": { value: 5 } });
    const seen: [number, number][] = [];

    engine
      .addSystem(Phase.Extract, "draw", (context) => {
        seen.push([context.get(entity, Counter).value, fixture.fixtureCounterTotal(engine.world.handle)]);
      })
      .after("counting.extractTotal");

    stepper(engine)();

    assert.deepEqual(seen, [[5, 5], [6, 6]]);
  });
});

test("script systems keep their declaration order when the last one is ordered by name", () => {
  withEngine((engine) => {
    engine.world.spawn([Counter], { "counting::Counter": { value: 5 } });

    const calls: [string, number][] = [];

    const recordAs = (name: string) => (): void => {
      calls.push([name, fixture.fixtureCounterTotal(engine.world.handle)]);
    };

    engine.addSystem(Phase.Extract, "z", recordAs("z"));
    engine.addSystem(Phase.Extract, "a", recordAs("a")).before("counting.extractTotal");

    stepper(engine)();

    assert.deepEqual(calls, [["z", 0], ["a", 0], ["z", 5], ["a", 5]]);
  });
});

test("ordering by an empty name is ContractError", () => {
  withEngine((engine) => {
    const registration = engine.addSystem(Phase.Update, "u", () => {});

    assert.throws(() => registration.before(""), ContractError);
    assert.throws(() => registration.after(""), ContractError);
  });
});

test("addSystem in Phase.Render is ContractError and names Phase.Extract; a native system is accepted", () => {
  withEngine((engine) => {
    assert.throws(() => engine.addSystem(Phase.Render, "draw", () => {}), (error: unknown) => {
      return error instanceof ContractError && error.message.includes("system=draw") && error.message.includes("Phase.Extract");
    });

    engine.addNativeSystem(Phase.Render, "noop");

    stepper(engine)();
  });
});

test("registering or ordering a system after the first frame is ContractError", () => {
  withEngine((engine) => {
    const early = engine.addSystem(Phase.Update, "early", () => {});
    const other = engine.addSystem(Phase.Update, "other", () => {});

    stepper(engine)();

    assert.throws(() => engine.addSystem(Phase.Update, "late", () => {}), ContractError);
    assert.throws(() => engine.addNativeSystem(Phase.Update, "noop"), ContractError);
    assert.throws(() => early.before(other), ContractError);
    assert.throws(() => early.before("other"), ContractError);
  });
});

test("frame(k/60) for k = 0..60 runs 60 steps", () => {
  const engine = runtime.createEngine({ fixedHz: 60 });

  try {
    let steps = 0;

    engine.addSystem(Phase.Update, "countSteps", () => {
      ++steps;
    });

    for (let k = 0; k <= 60; ++k) {
      engine.frame(k / 60);
    }

    assert.equal(steps, 60);

    assert.equal(engine.world.checkInvariants(), null);
  } finally {
    engine.dispose();
  }
});

test("context.spawn is deferred and C++ sees the value", () => {
  withEngine((engine) => {
    let spawned = 0;
    let aliveInSameSystem = true;
    let xInNextPhase = -1;

    engine.addSystem(Phase.Update, "spawn", (context) => {
      spawned = context.spawn([Position], { "game::Position": { x: 5 } });
      aliveInSameSystem = context.isAlive(spawned);
    });

    engine.addSystem(Phase.UpdateAfter, "observe", (context) => {
      xInNextPhase = context.get(spawned, Position).x;
    });

    stepper(engine)();

    assert.equal(aliveInSameSystem, false);
    assert.equal(xInNextPhase, 5);
    assert.equal(fixture.fixtureSumPositionX(engine.world.handle), 5);
  });
});

test("memory grows in a C++ system before a TS system", () => {
  withEngine((engine) => {
    const module = moduleOf(runtime);
    const bufferBefore = module.HEAPU8.buffer;
    let sum = 0;

    engine.addNativeSystem(Phase.Update, "spawnBatch");

    engine.addSystem(Phase.UpdateAfter, "sum", (context) => {
      context.query({ read: [Position] }).eachBlock((block) => {
        const positions = block.read(Position);

        for (let row = 0; row < block.count; ++row) {
          sum += positions.x.get(row);
        }
      });
    });

    stepper(engine)();

    assert.notEqual(module.HEAPU8.buffer, bufferBefore);
    assert.equal(sum, 400000);
  });
});

test("direct structural change on the World during frame is ContractError", () => {
  withEngine((engine) => {
    let message = "";

    engine.addSystem(Phase.Update, "direct", () => {
      try {
        engine.world.spawn([Position]);
      } catch (error) {
        assert.ok(error instanceof ContractError);

        message = error.message;
      }
    });

    stepper(engine)();

    assert.match(message, /context\.spawn/);
    assert.ok(engine.world.isAlive(engine.world.spawn([Position])));
  });
});

test("context used outside the call is ContractError", () => {
  withEngine((engine) => {
    let captured: SystemContext | null = null;

    engine.addSystem(Phase.Update, "capture", (context) => {
      captured = context;
    });

    stepper(engine)();

    assert.ok(captured !== null);

    const stale: SystemContext = captured;

    assert.throws(() => stale.spawn([Position]), ContractError);
    assert.throws(() => stale.isAlive(0), ContractError);
  });
});

test("addNativeSystem with an unknown name is ContractError with the name", () => {
  withEngine((engine) => {
    assert.throws(() => engine.addNativeSystem(Phase.Update, "doesNotExist"), (error: unknown) => {
      return error instanceof ContractError && error.message.includes("doesNotExist");
    });
  });
});

test("addSystem during frame is ContractError", () => {
  withEngine((engine) => {
    let thrown: unknown = null;

    engine.addSystem(Phase.Update, "adder", () => {
      try {
        engine.addSystem(Phase.Update, "other", () => {});
      } catch (error) {
        thrown = error;
      }
    });

    stepper(engine)();

    assert.ok(thrown instanceof ContractError);
  });
});

test("two engines in the same module receive only their own systems", () => {
  const first = createEngine();
  const second = createEngine();

  try {
    let firstCalls = 0;
    let secondCalls = 0;

    first.addSystem(Phase.Update, "first", () => {
      ++firstCalls;
    });

    second.addSystem(Phase.Update, "second", () => {
      ++secondCalls;
    });

    stepper(second)();

    assert.equal(firstCalls, 0);
    assert.equal(secondCalls, 1);
  } finally {
    first.dispose();
    second.dispose();
  }
});

test("engine.world.dispose() is ContractError; frame after engine.dispose() is ContractError", () => {
  const engine = createEngine();

  assert.throws(() => engine.world.dispose(), ContractError);

  engine.dispose();

  assert.throws(() => engine.frame(1), ContractError);
});

test("engine.save and engine.restore round-trip a world", () => {
  const source = runtime.createEngine({ fixedHz: 60 });

  const entity = source.world.spawn([Position], { "game::Position": { x: 3, y: 4 } });

  source.frame(0);
  source.frame(1 / 60);

  const bytes = source.save();

  const target = runtime.createEngine({ fixedHz: 60 });

  const report = target.restore(bytes);

  assert.equal(report.refusal, "");
  assert.deepEqual(report.droppedTypes, []);

  assert.ok(target.world.isAlive(entity));
  assert.deepEqual(target.world.get(entity, Position), { x: 3, y: 4 });

  assert.equal(target.time, source.time);

  assert.equal(target.world.checkInvariants(), null);
  assert.equal(source.world.checkInvariants(), null);

  source.dispose();
  target.dispose();
});

test("restore returns the refusal of a broken save", () => {
  const engine = runtime.createEngine({ fixedHz: 60 });

  const report = engine.restore(new Uint8Array([78, 79, 80, 69, 1, 0, 0, 0]));

  assert.match(report.refusal, /magic/);
  assert.equal(engine.world.checkInvariants(), null);

  engine.dispose();
});

test("restore after the first frame throws ContractError", () => {
  const engine = runtime.createEngine({ fixedHz: 60 });

  engine.frame(0);

  assert.throws(() => engine.restore(new Uint8Array()), ContractError);

  engine.dispose();
});
