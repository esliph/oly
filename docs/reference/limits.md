# Limits

[Reference](../README.md#reference)

What the engine does not do yet, what it does not plan to do, and the limits of what it does. The phases are those of the [roadmap](../superpowers/specs/2026-11-24-aaa-roadmap-design.md).

## Not yet

| Feature | Phase |
|---|---|
| sparse storage, relations between entities | a later phase |
| world streaming (cells loaded around a source) | a later phase |
| MSVC | 7d |

- **Solid bodies are kinematic.** `physics2d` separates colliders and removes the velocity between them; it has no mass, friction, bounce, rotation or continuous collision ([physics2d](plugins/physics2d.md#limits)).
- **The engine draws sprites, tile chunks and free triangles, on `native` only.** [`render2d`](plugins/render2d.md) draws them on the desktop, over Vulkan; anything else the game draws in a `Render` system, from the snapshots its `Extract` systems fill ([Native host](native-host.md)). There is no `render2d` on `web`: a TypeScript system draws on the canvas in `Extract`, because it takes the `World`.
- **`render2d` does not interpolate.** It draws each sprite and tile chunk at the `WorldTransform` of the last step, so on a display faster than the fixed step an entity moves in jumps of one step.

## Not planned

- Audio, UI and gamepad input: no phase plans them.
- Networking, a 3D renderer, console SDKs, and an editor beyond the in-game [inspector](plugins/inspector.md): out of scope.
- macOS: the Docker toolchain has no Apple SDK.

## Platforms and builds

- **`oly` runs on Linux and on Windows in Git Bash only.** No MSVC (a Windows game builds with MinGW), no macOS, no PowerShell and no `cmd` ([The `oly` command](cli.md)).
- **`oly build --release` builds desktop games only.** On a web game it exits with 64.
- **`oly package` is for desktop games.** A web game exits with 64; it has no crash log, no symbols and no `dist/`.
- **The prebuilt engine is for desktop games.** A web game compiles the engine from source.
- **The prebuilt engine has no asserts in `Release`.** A build with `OLY_ENABLE_ASSERTS` compiles the engine from source.
- **Only GCC's standard library links the prebuilt engine.** With libc++, a GCC older than the one of the release or a glibc below 2.38, `FetchContent` compiles the engine from source and a plain `find_package` stops ([The reasons](cmake.md#the-prebuilt-engine)). On Windows, `oly` takes the `ucrt` package for a UCRT MinGW and the `msvcrt` one for any other.
- **The Linux package needs glibc 2.38 or newer.** Measured on 2026-12-21 from the symbol versions that `objdump -T` lists in the packaged Enxame and in a template game, the highest of which is `GLIBC_2.38`. The build image has glibc 2.41, so the number is a property of the symbols the engine and SDL3 use, not of the image. `libstdc++` and `libgcc` are linked statically. A Windows package loads only system DLLs.
- **An SDL3 other than the fetched release is untested.** `OLY_USE_SYSTEM_SDL3` accepts any `3.2` or newer; the tests use the fetched `3.2.30`, installed static and shared, on Linux only.
- **The package holds no installer, signature, icon or updater.** It is a folder and a zip.
- **No shared library for foreign clients.** The C API headers are valid C and a C test drives an engine through them, but no build makes a `.so` or `.dll`.
- **Windows is checked under Wine and by hand only.** The test suite runs under Wine (`./spur windows-test`); no Windows machine runs it. The release builds the `windows-x64-ucrt` engine and tests games against it on Windows, with no window.
- **The Linux window is checked by hand only.** The tests use SDL's `dummy` video driver.
- **A web game first fetches the engine at a real tag after the release is published.** The release's consumer test compiles the commit being released instead.
- **`oly` has no help text of its own.** `oly` with no command lists the commands; [The `oly` command](cli.md) describes them.

## The crash log

- **Desktop only.** `installCrashHandler` is in the native host; a web game has no crash log.
- **It catches a fatal signal or exception, nothing else.** A contract violation that corrupts state without crashing (asserts are off in a distribution), a process killed from outside and a stack overflow on a thread other than the one that installed the handler (Linux) are not logged. A `std::exception` that `runGame` catches is not a crash: it gets the message box.
- **The stack walk is the system's.** A crash inside the allocator or the loader may deadlock or lose the log.
- **Frames in a library loaded after the install have no module.** They print as `unknown+<address>`.
- **A stack overflow under Wine leaves no log.** Wine does not run the handler; the Windows case is checked by hand only.

## The web

- **One thread.** A web build runs the systems of a phase on one thread: `threadCount` above 1 stops on `OLY_ASSERT`, and `0` means 1.
- **No pipeline.** `EngineConfig::pipelined` needs threads, so a web build stops on `OLY_ASSERT` when it is on, and the TypeScript client creates its engine sequential: the fixed steps and the render phases of a frame run one after the other ([The pipelined mode](cpp/engine-and-systems.md#the-pipelined-mode)).
- **No `fetch` source.** A web build has no `FileSource` and the `Engine` provides no `"file"` source, so a load needs an `AssetSource` the game provides and chooses, such as a `MemorySource` ([Sources](cpp/assets.md#sources)).
- **No host devices.** The web host provides no `HostWindow` and no `GpuDevice`: the frame runs unbracketed, and the TypeScript client draws on the canvas as before ([Host devices](../explanation/architecture/host-devices.md)).
- **No hot reload.** A web build has no loader threads, and nothing polls the asset source; only `AssetServer::pollNow` compares the stamps ([Hot reload](cpp/assets.md#hot-reload)).
- **Assets are C++ only.** The C API has no asset call: its reflection reports a handle field (`OLY_FIELD_HANDLE`) and nothing reads or writes it ([Constants](c-api.md#constants)). In TypeScript a handle field is layout only: the load check compares it, and no read or write touches it ([`HandleSpec`](typescript/schema.md#handlespec)).
- **No inspector.** `inspector` is not built under Emscripten, and `inspector_imgui` needs the native host.
- **TypeScript cannot read or write a resource.** A `resource` of the schema reaches TypeScript for the load check only.
- **Time per system is C++ only.** The C API and the TypeScript client do not expose it.
- **A phase a plugin declares is not reachable from the C API or TypeScript.** They register in the six built-in phases, by number.
- **The C API and TypeScript order one system against one system.** A constraint names a system, by its id or registration or by its name; a set and a function are C++ only. A script system is exclusive, so it needs an order against every system a plugin has in its phase.
- **The C API and TypeScript parts of a plugin have no build support.** A plugin's `.oly` reaches TypeScript; its own C functions and TypeScript code do not.

## The ECS

- **No fixed-size chunks and no enableable components**, and no phase plans them.
- **`Changed<T>` is C++ only, and filters rows.** A query takes one `Changed`, of a data component; `eachBlock` and `single` refuse it; the C API and TypeScript have no filter ([`Changed`](cpp/queries.md#changed)).
- **A mutable access marks even when it writes nothing.** A mutable query, `get<T>`, `olyComponentGet` and a write column of `olyQueryBegin` report a change for every row they reach ([Change ticks](contract/changes.md#change-ticks)).
- **`ComponentId` is valid only inside the process.** A save and a client name a type by its stable id.
- **Observers do not see direct field writes.** A write through `get`, `tryGet` or a query runs no observer; only `add`, `remove`, `destroy`, `spawn` and the flush do ([When observers run](contract/changes.md#when-observers-run)).
- **A cycle of observers can loop forever.** The commands an observer records are applied until nothing is pending; nothing stops observers that always record more ([When observers run](contract/changes.md#when-observers-run)).
- **An implied component leaves with its last implier**, even when the game added it before.
- **With implications, a flush can differ from its commands applied one by one.** The flush applies the net change: an implied component present before and after keeps its value, and a component the buffer adds stays even when the buffer removes its implier after it.
- **A resource that holds a pointer to the `World` or the `Engine` bypasses the declared access.** What a system does through it is not in its parameters.

## Systems and the loop

- **A query filter never makes two accesses disjoint.** Two systems of one phase that write one component conflict, even when their `With` and `Without` filters select different entities.
- **Parallel iteration exists only in systems.** `eachParallel` and `eachBlockParallel` are methods of the system parameter `Query`; `World::query`, handlers, tasks and hooks iterate on one thread ([Parallel queries](contract/parallel.md#parallel-queries)).
- **A block of a parallel query cannot spawn.** `BlockCommands` adds, removes and destroys, on entities that exist ([Parallel queries](contract/parallel.md#parallel-queries)).
- **The callback of a parallel query is not checked.** Its rules: [The callback of a parallel query](contract/parallel.md#the-callback-of-a-parallel-query).
- **Handlers, state hooks, scheduled tasks and observers run in registration order.** Only systems are ordered by constraints and names; the install order of the plugins moves the others.
- **A machine has at most 32 states.** The number of machines is not limited.
- **Two `Engine`s on one `World` share the scope tag of each machine.** A change of state in one destroys the entities scoped to that machine in the other. `olyEngineCreate` creates one `World` per `OlyEngine` ([Scope and clean-up](contract/states.md#scope-and-clean-up)).
- **A save holds what the schema reflects, and the C++ resources given to `saveResource`.** What it leaves out: [Save and restore](contract/save-and-restore.md).

## Plugins

- **`essentials` ends a transform chain at a parent with no `Position`.** That parent counts as the identity, and its own `Parent` does not reach its children.
- **A child can read its parent's zero `WorldTransform`.** When the parent gets its `Position` after the child, in the same command buffer, the child's `WorldTransform` is wrong until the next `Propagation` phase.
- **`essentials` installs once per `World`.** A `World` that outlives its `Engine` keeps giving `Position` a `WorldTransform` that nothing updates.
- **The late camera of `camera2d` does not see a pause requested inside the launched steps.** The frame that launched them still advances `LateCamera` by every step; the pause shows one frame late ([The late camera](plugins/camera2d.md#the-late-camera)).
- **`text2d` bakes a fixed set of characters at one size**, with no kerning, ligatures, right-to-left text or wrapping, and its font library is not safe with untrusted files ([text2d](plugins/text2d.md)).
- **A `recorder` video needs an `ffmpeg` that the engine does not ship**, on the `PATH` of whoever records, and has no sound ([recorder](plugins/recorder.md#video)).
- **The `recorder` video is not checked on a Windows machine.** The tests run under Wine with a program that stands in for `ffmpeg`.

## Performance

- **NF-P5 is not met at N = 100 000:** the coalesced flush is not 2× faster than direct adds ([Benchmark results](benchmarks/README.md#nf-p5-status)).
