# Save and restore

[Docs](../README.md#how-to-guides)

Write the game to bytes when the player leaves, and load them into a new game the next time it starts. It assumes a desktop game made by `oly new <game> --environment native` ([The game template](../reference/game-template.md)), whose state is in schema types: components, tags and `.oly` resources. What a save holds and when each call may run is in [Save and restore](../reference/contract/save-and-restore.md).

## 1. Keep what must survive in the schema

A save holds what the schema declares, and the C++ resources a plugin registers for it ([What a save holds](../reference/contract/save-and-restore.md#what-a-save-holds)).

- Keep timers in components or `.oly` resources, not in scheduled tasks: `save` stops on `OLY_ASSERT` while a task is pending (`engine.schedule().pendingCount()` counts them).
- Emit no event from an `Extract` system: it stays pending until the next step, and `save` stops on a pending event or state request too.
- Give a C++ resource that no `.oly` can describe and no system can rebuild, such as a list of variable length, its own write and read functions with `saveResource` ([Write a plugin](write-a-plugin.md#7-save-what-the-schema-cannot-describe)).

## 2. Save between frames

`engine.save()` runs between two `frame` calls. In a desktop game the host owns the loop, and a `Window` event filter runs between frames. In `desktop/main.cpp`, save when the window closes:

```cpp
#include <cstddef>
#include <fstream>
#include <vector>

#include "oly/native_host/window.hpp"

namespace {
  constexpr const char* SavePath = "save.bin";

  bool saveOnClose(void* userData, const SDL_Event& event) {
    if (event.type != SDL_EVENT_QUIT && event.type != SDL_EVENT_WINDOW_CLOSE_REQUESTED) {
      return false;
    }

    const oly::app::Engine& engine = *static_cast<const oly::app::Engine*>(userData);
    const std::vector<std::byte> bytes = engine.save();

    std::ofstream file(SavePath, std::ios::binary | std::ios::trunc);
    file.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
    return false;
  }

  std::vector<std::byte> readSave() {
    std::ifstream file(SavePath, std::ios::binary | std::ios::ate);

    if (!file) {
      return {};
    }

    std::vector<std::byte> bytes(static_cast<size_t>(file.tellg()));
    file.seekg(0);
    file.read(reinterpret_cast<char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
    return bytes;
  }
}
```

Where you own the loop ([Drive the loop yourself](drive-the-loop-yourself.md)), call `engine.save()` between two `frame` calls instead.

## 3. Restore before the first frame, or start a new game

`restore` runs once, before the first `frame`, on a `World` that never held an entity. In `onStart`, register everything first, then restore, and spawn the new game's entities only when there is nothing to restore:

```cpp
void onStart(oly::app::Engine& engine, oly::native_host::Window& window) override {
  engine.actions().bind(game::move, {oly::input::Key::W, oly::input::Key::S, oly::input::Key::A, oly::input::Key::D});
  engine.addSnapshot<PlayerSnapshot>();
  engine.addSystem<&movePlayer>(oly::app::Update{}, "movePlayer");
  engine.addSystem<&extractPlayers>(oly::app::Extract{}, "extractPlayers");
  engine.addSystem<&draw>(oly::app::Render{}, "draw");
  engine.frameResource<oly::native_host::Window>().addEventFilter(saveOnClose, &engine);

  const std::vector<std::byte> bytes = readSave();

  if (!bytes.empty() && engine.restore(bytes).loaded()) {
    return;
  }

  engine.world().spawn(game::Player{}, oly::essentials2d::Position{LogicalWidth / 2.0f, LogicalHeight / 2.0f});
}
```

A refused save changes nothing, so the game starts new on the same `Engine`. To tell the player why, keep the `oly::app::LoadReport` that `restore` returns and show its `refusal`.

The restored machines are in their saved states, with no `onEnter` hook. A resource you insert in `onStart` that the save does not hold keeps your value.

## 4. Rebuild what you derive

State you derive from the saved state, such as an index in a C++ resource, is not in the save. Build it in a system of the `RebuildDerived` phase, which runs once on the first frame, after a restore and in a new game alike:

```cpp
engine.addSystem<&rebuildEnemyIndex>(oly::app::RebuildDerived{}, "rebuildEnemyIndex");
```

With `physics2d` on, a system there may need a `before` or an `after` against `physics2d.rebuildColliderIndex` ([Systems of physics2d](../reference/plugins/physics2d.md#systems)).

## 5. Read a save from another build

A save from an older or newer build loads when its types can be matched by name. Check the lists of the report after `restore` to see what changed: `droppedTypes`, `droppedFields`, `zeroedFields`, `droppedMachines`, `startedMachines` and `failedAssets`. A field that changed its type refuses the whole save.

## 6. Keep asset handles in saved data

A handle in a component or a `.oly` resource survives a save: the save lists the live assets with their paths and owner leases, and `restore` loads them again and rewrites every handle field before it returns. Check `failedAssets` in the report, one `<path>: <error>` per saved asset that did not come back: a file missing on this machine still restores and its handle reads `Failed`; an asset this build has no loader for (its asset type or its extension) leaves its handles null.

A lease is a count, not a holder. A lease held by state that is not saved, such as a handle in a C++ resource, comes back as a count that nothing will release. Keep the handles you release in saved data, or load them again after `restore` in a `RebuildDerived` system and release the restored count there.

## In TypeScript

A web game saves from a DOM event handler, which runs between frames, and keeps the bytes in `localStorage` as text. In `web/src/game.ts`, move the `spawn` of `startGameplay` into a function of its own, here `spawnPlayer`, keep the template's drawer in a `drawer` constant, and in `onStart`:

```ts
const SaveKey = "save";

function encode(bytes: Uint8Array): string {
  let text = "";

  for (const byte of bytes) {
    text += String.fromCharCode(byte);
  }

  return btoa(text);
}

function decode(text: string): Uint8Array {
  return Uint8Array.from(atob(text), (character) => character.charCodeAt(0));
}
```

```ts
startGameplay(engine, drawer);

const saved = localStorage.getItem(SaveKey);

if (saved === null || engine.restore(decode(saved)).refusal !== "") {
  spawnPlayer(engine);
}

window.addEventListener("pagehide", () => localStorage.setItem(SaveKey, encode(engine.save())));
```

`restore` returns a `LoadReport` with the same fields but `failedAssets`; an empty `refusal` means it loaded.

## See also

- [Save and restore](../reference/contract/save-and-restore.md): what a save holds, when each call may run, and what a save from another build becomes.
- [Engine and systems in C++](../reference/cpp/engine-and-systems.md): `save`, `restore` and `LoadReport`.
- [Engine and systems in TypeScript](../reference/typescript/engine-and-systems.md) and [C API](../reference/c-api.md): the same calls.
- [Native host](../reference/native-host.md): `Window` and event filters.
- [Errors](../reference/errors.md): the refusal texts.
- [Save and reflection](../explanation/save-and-reflection.md): why a save holds what the schema reflects, and what a C++ resource pays to join it.
