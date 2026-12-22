# Load assets

[Docs](../README.md#how-to-guides)

Read data that is not code, such as an atlas or the chunks of a map, from files while the game runs, and see an edited file without a restart. It assumes a desktop game made by `oly new <game> --environment native` ([The game template](../reference/game-template.md)). The example is the Enxame's chunk streaming (`games/enxame/native/assets.cpp` and `streaming.cpp`). The API is in [Assets in C++](../reference/cpp/assets.md); why handles and leases work this way is in [Assets](../explanation/assets.md).

## 1. Declare the asset types

Each asset type is a line of the `.oly`. The schema gives it a name and an identity; the game defines the struct.

```text
asset Atlas
asset Tileset
asset Chunk
```

```cpp
#include <cstdint>
#include <vector>

#include "schema.generated.hpp"

namespace game {
  struct Tileset {
    std::vector<uint16_t> sprites;
  };

  struct Chunk {
    std::vector<uint16_t> layers;
  };
}
```

A struct is default constructible: the server creates one and the loader fills it.

## 2. Write a loader

A loader reads bytes through its `LoadContext` and fills the asset. It runs on a loader thread, so it touches nothing but the context and the asset, and it never throws. A failure is an error the loader returns, `std::unexpected(message)`; a failed `read` returns the source's message, which the loader passes on. `dependOn<D>(path)` names another asset this one needs.

```cpp
std::expected<void, std::string> loadTileset(oly::assets::LoadContext& context, game::Tileset& tileset) {
  const auto bytes = context.readAll();

  if (!bytes) {
    return std::unexpected(bytes.error());
  }

  std::optional<TilesetData> data = decodeTileset(*bytes);

  if (!data) {
    return std::unexpected("the tileset is truncated or malformed");
  }

  tileset.sprites = std::move(data->spriteOfTerrain);
  context.dependOn<game::Atlas>(data->atlasPath);

  return {};
}
```

Many assets can share one file: a path `file#label` reads `file`, and the loader reads `context.label()`. The Enxame keeps 256 chunks in each region file, as `r.0.0.region#37`, and reads only the chunk's bytes with `context.read(offset, size)`.

## 3. Register the loaders and point the source at the files

Register each loader by extension, before the first frame. A native Engine reads files under `EngineConfig::assetRoot` (`assets` by default, from the working folder; in a [distribution](../reference/native-host.md#a-distribution), from the folder of the executable). `assetRoot` is UTF-8. To read from another folder, provide a `FileSource` there and choose it:

```cpp
void readAssetsFrom(oly::app::Engine& engine, const std::string& directory) {
  engine.provideService<oly::assets::AssetSource>("game", std::make_unique<oly::assets::FileSource>(directory));
  engine.chooseService<oly::assets::AssetSource>("game");
  engine.assets().registerLoader<game::Tileset>(".tileset", &loadTileset);
  engine.assets().registerLoader<game::Chunk>(".region", &loadChunk);
}
```

## 4. Load and release from a system

`load` returns a handle at once and takes one lease; the data arrives at a later step. Keep the handles you loaded, and release each one with `Commands::release` when you no longer need it. The Enxame loads the chunks near the camera that it holds no lease of, and releases those that left:

```cpp
void streamChunks(oly::app::Res<const oly::camera2d::Camera> camera, oly::app::Res<oly::assets::AssetServer> server, oly::app::Res<ChunkLeases> leases, oly::app::Commands commands) {
  const std::vector<ChunkCoordinate> wanted = chunksNear(camera->x, camera->y, TileSize, Radius);

  for (const ChunkCoordinate coordinate : wanted) {
    if (!leases->contains(coordinate)) {
      leases->add(coordinate, server->load<game::Chunk>(chunkPath(coordinate)));
    }
  }

  leases->releaseOutside(wanted, commands);
}
```

A chunk that left the radius is freed at the next step's apply point, and so are its tileset and atlas once no chunk names them. Loading a path again while it lives returns the same handle and one more lease, so release once per `load` or `acquire`.

## 5. Read the data

`Assets<T>` is a resource. `get` is `nullptr` until the asset is `Loaded`, so a reader skips what has not arrived. A render system cannot read a resource, so the drawing data is copied into a snapshot in `Extract` ([Snapshots](../reference/cpp/engine-and-systems.md#snapshots)). `SpriteSnapshot` is the game's snapshot type, registered with `addSnapshot` and read by its `Render` system:

```cpp
void extractAtlas(oly::app::Res<const oly::assets::Assets<game::Atlas>> atlases, oly::app::Res<const SpriteCache> cache, oly::app::ExtractInto<SpriteSnapshot> snapshot) {
  const game::Atlas* atlas = atlases->get(cache->atlas);

  if (atlas == nullptr) {
    return;
  }

  // ...
}
```

`server.stateWithDependencies(handle)` is `Loaded` only when the asset and everything it names are: a chunk is ready to draw once its tileset and atlas are.

## 6. React to an edited file

While the game runs, the server polls the files of the live assets every `EngineConfig::assetPollMilliseconds` (250 by default). A changed file reloads behind the same handle, and that step's `server.events()` lists a `Modified` event for it, and a `DependencyModified` event for each asset that names it:

```cpp
void rebuildSprites(oly::app::Res<const oly::assets::AssetServer> server, oly::app::Res<SpriteCache> cache) {
  for (const oly::assets::AssetEvent& event : server->events()) {
    if (event.kind == oly::assets::AssetEventKind::Modified && event.handle == cache->atlas.untyped) {
      cache->rebuild();
    }
  }
}
```

A reload that fails keeps the old data. A web build has no hot reload ([Limits](../reference/limits.md)).

## 7. Test it

A test can run an `AssetServer` on its own `World`, with `AssetServerConfig::deterministic` so a load made before an update is ready after it, and `waitForLoads` to wait for a load and its dependencies. The Enxame's tests (`games/enxame/tests/unit.cpp`) write the files into a temporary folder, load the atlas, rewrite it and step until `Modified` arrives.
