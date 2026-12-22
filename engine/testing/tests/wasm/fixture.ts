import { pathToFileURL } from "node:url";

import { entityGeneration, entityIndex, loadRuntime } from "@oly/core";
import type { ComponentType, Entity, OlyModuleFactory, Runtime, World } from "@oly/core";
import { bridgeOf, componentIdOf, moduleOf, type OlyModule } from "@oly/core/internal";

import counting, { Counter, poke } from "../../fixture/schema/counting.generated.js";
import doubling, { Doubled } from "../../fixture/schema/doubling.generated.js";
import gameNamespace, { Board, Echo, Enemy, Inventory, Mixed, Paid, Ping, Player, Position, Recipe, Trace, Velocity, Wallet, aim, boss, enraged, fire, game, gameOver, idle, menu, move, playing, togglePause } from "../../fixture/schema/game.generated.js";

// The module declares the plugins' namespaces, then the game's; a client lists the ones it uses.
export const namespaces = [counting, doubling, gameNamespace];

export { Board, Counter, Doubled, Echo, Enemy, Inventory, Mixed, Paid, Ping, Player, Position, Recipe, Trace, Velocity, Wallet, aim, boss, enraged, fire, game, gameOver, idle, menu, move, playing, poke, togglePause };

export interface FixtureExports {
  fixtureMove(world: number, deltaTime: number): void;
  fixtureSumPositionX(world: number): number;
  fixtureMarkChanges(world: number): void;
  fixtureCountChangedPositions(world: number): number;
  fixtureCounterTotal(world: number): number;
  fixtureMixedChecksum(world: number, index: number, generation: number): number;
  fixtureSetPingCount(count: number): void;
  fixtureTakePingSum(): number;
  fixtureTakeFirePressCount(): number;
  fixtureScheduleDigit(engine: number, delaySeconds: number, index: number, generation: number, digit: number): void;
}

interface FixtureModule extends OlyModule {
  _fixtureMove(world: number, deltaTime: number): void;
  _fixtureSumPositionX(world: number): number;
  _fixtureMarkChanges(world: number): void;
  _fixtureCountChangedPositions(world: number): number;
  _fixtureCounterTotal(world: number): number;
  _fixtureMixedChecksum(world: number, index: number, generation: number): number;
  _fixtureSetPingCount(count: number): void;
  _fixtureTakePingSum(): number;
  _fixtureTakeFirePressCount(): number;
  _fixtureScheduleDigit(engine: number, delaySeconds: number, index: number, generation: number, digit: number): void;
}

export function fixtureFactory(): OlyModuleFactory {
  const modulePath = process.env.OLY_FIXTURE_MODULE;

  if (!modulePath) {
    throw new Error("set OLY_FIXTURE_MODULE to the path of fixture_game.mjs (ctest already does this)");
  }

  return async () => {
    const loaded: { default: OlyModuleFactory } = await import(pathToFileURL(modulePath).href);

    return loaded.default();
  };
}

export async function loadFixture(): Promise<{ runtime: Runtime; fixture: FixtureExports }> {
  const runtime = await loadRuntime(fixtureFactory(), namespaces);
  const module = moduleOf(runtime) as FixtureModule;

  return {
    runtime,
    fixture: {
      fixtureMove: (world, deltaTime) => module._fixtureMove(world, deltaTime),
      fixtureSumPositionX: (world) => module._fixtureSumPositionX(world),
      fixtureMarkChanges: (world) => module._fixtureMarkChanges(world),
      fixtureCountChangedPositions: (world) => module._fixtureCountChangedPositions(world),
      fixtureCounterTotal: (world) => module._fixtureCounterTotal(world),
      fixtureMixedChecksum: (world, index, generation) => module._fixtureMixedChecksum(world, index, generation),
      fixtureSetPingCount: (count) => module._fixtureSetPingCount(count),
      fixtureTakePingSum: () => module._fixtureTakePingSum(),
      fixtureTakeFirePressCount: () => module._fixtureTakeFirePressCount(),
      fixtureScheduleDigit: (engine, delaySeconds, index, generation, digit) => module._fixtureScheduleDigit(engine, delaySeconds, index, generation, digit),
    },
  };
}

// The bytes of a component as they sit in the WASM memory, to check what a write leaves in the padding.
export function bytesOfComponent(runtime: Runtime, world: World, entity: Entity, type: ComponentType): Uint8Array {
  const address = moduleOf(runtime)._olyComponentGet(world.handle, entityIndex(entity), entityGeneration(entity), componentIdOf(runtime, type)) >>> 0;

  return bridgeOf(runtime).heap.u8.slice(address, address + type.layout.size);
}
