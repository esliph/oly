# Export your own C functions

[Docs](../../README.md#how-to-guides)

Export an extra `extern "C"` function from the WASM module of a web game, next to the engine's C API. This page assumes a web game made by `oly new <game> --environment web`. Prefer `OLY_SYSTEM`, `OLY_HANDLER` and `OLY_STATE_HOOK`, which register by name and need no export ([Engine and systems in C++](../../reference/cpp/engine-and-systems.md)); export a function only when none of them fits.

## 1. Write the function

In a `.cpp` file of `native/`, include `oly/capi/c_api.h` and mark the function with `OLY_API` inside `extern "C"`. `oly::capi::worldOf` (`oly/capi/world.hpp`) turns an `OlyWorld*` into the `oly::ecs::World&` behind it, and `oly::capi::engineOf` (`oly/capi/engine.hpp`) an `OlyEngine*` into the `oly::app::Engine&`:

```cpp
#include "oly/capi/c_api.h"
#include "oly/capi/world.hpp"
#include "schema.generated.hpp"

extern "C" {
OLY_API double sumPositionX(OlyWorld* world) {
  double sum = 0.0;

  oly::capi::worldOf(world).query<const oly::essentials2d::Position>().each([&sum](const oly::essentials2d::Position& position) {
    sum += position.x;
  });

  return sum;
}
}
```

On the web, `OLY_API` is `EMSCRIPTEN_KEEPALIVE`, so the function stays in the module as `_sumPositionX`.

## 2. Build

```sh
./oly build
```

## 3. Call it

Reaching the module from TypeScript needs `@oly/core/internal`, which is reserved for the engine's own packages: a game that stays inside the public API of `@oly/core` cannot call the function. A client in another language calls it as it calls the rest of the C API.

## See also

- [C API](../../reference/c-api.md): the functions the engine exports, and `OLY_API`.
- [The C API](../../explanation/architecture/capi.md): how the C API is built.
- [The web boundary](../../explanation/web-boundary.md): why work crosses C++ and TypeScript by block.
