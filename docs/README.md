# Oly documentation

Start with the tutorial if Oly is new to you. Come back to the how-to guides when you have a task, to the reference when you need a fact, and to the explanation when you want to know why.

## Tutorials

| Page | What you build |
|---|---|
| [Build an arena game](tutorials/README.md) | the series: a top-down arena in C++ on the desktop, in seven parts |
| [1. Create the game](tutorials/1-create-the-game.md) | a game made by `oly new`, with a square that moves |
| [2. Add enemies](tutorials/2-add-enemies.md) | enemies in the arena, drawn next to the player |
| [3. Chase the player](tutorials/3-chase-the-player.md) | enemies that move toward the player |
| [4. Spawn on a timer](tutorials/4-spawn-on-a-timer.md) | a spawner that brings enemies faster and faster |
| [5. Damage and health](tutorials/5-damage-and-health.md) | an enemy that hurts the player on contact, and a player that dies |
| [6. Menu and game over](tutorials/6-menu-and-game-over.md) | a menu, a round and a game-over screen that starts the next round |
| [7. Test the game](tutorials/7-test-the-game.md) | a test that runs the game with no display and checks the world |
| [Take the game to the web](tutorials/web.md) | the same game in the browser, with the C++ gameplay in WebAssembly and the drawing in TypeScript |

## How-to guides

### Gameplay

| Page | What it answers |
|---|---|
| [Fire projectiles with a lifetime](how-to/gameplay/projectile-with-a-lifetime.md) | How do I fire bullets at an interval and destroy each one after a fixed time? |
| [Spawn every N seconds](how-to/gameplay/spawn-every-n-seconds.md) | How do I spawn an entity at an interval while the game is in one state? |
| [Spawn at random positions](how-to/gameplay/random-spawn-positions.md) | How do I spawn at random points with a sequence a test can repeat? |
| [Ramp up the difficulty](how-to/gameplay/ramp-up-difficulty.md) | How do I make each wave bigger and faster than the last? |
| [Give an ability a cooldown](how-to/gameplay/ability-with-a-cooldown.md) | How do I start an ability, end it after a time and allow the next one after a recharge? |
| [Apply damage and handle death](how-to/gameplay/health-damage-and-death.md) | How do I take health where a hit lands and react to a death in several places? |
| [Apply a temporary status effect](how-to/gameplay/temporary-status-effect.md) | How do I give an entity an effect that ends by itself? |
| [Collect pickups](how-to/gameplay/pickups.md) | How do I remove a pickup the player touches and add to the score? |
| [Drop loot by chance](how-to/gameplay/drop-loot-by-chance.md) | How do I drop an item only some of the times an enemy dies? |
| [Move to a point](how-to/gameplay/move-to-a-point.md) | How do I send an entity to a point and slow it down as it arrives? |
| [Write text](how-to/gameplay/write-text.md) | How do I write a score, a title and a name over an entity in my own font? |
| [Animate with easing](how-to/gameplay/animate-with-easing.md) | How do I make something grow or move with a curve instead of a constant speed? |
| [Lead a moving target](how-to/gameplay/lead-a-moving-target.md) | How do I aim a shot so it meets a target that moves? |
| [Steer a homing projectile](how-to/gameplay/homing-projectile.md) | How do I steer an entity toward a target that may disappear? |
| [Attach one entity to another](how-to/gameplay/attach-one-entity-to-another.md) | How do I make an entity follow its owner at an offset and go away with it? |
| [Keep entities inside the screen](how-to/gameplay/keep-inside-the-screen.md) | How do I stop an entity at the edges, or wrap it around? |
| [Make the camera follow the player](how-to/gameplay/camera-that-follows.md) | How do I center the view on the player after everything that moves it? |
| [Draw free shapes](how-to/gameplay/draw-free-shapes.md) | How do I draw shadows, glows and bars with `canvas2d`? |
| [Count entities](how-to/gameplay/count-entities.md) | How do I count the entities a query matches? |
| [Find the nearest entity](how-to/gameplay/find-the-nearest-entity.md) | How do I find the entity nearest to a point? |
| [Make a crowd separate, chase and flock](how-to/gameplay/crowd-that-separates.md) | How do I make many agents chase a target and keep their distance? |
| [Pair two queries](how-to/gameplay/pair-two-queries.md) | How do I combine the entities of two queries in one system? |
| [Draw several kinds of entity with one function](how-to/gameplay/several-shapes-with-one-function.md) | How do I reuse one function for entities picked by different filters? |
| [Time a round](how-to/gameplay/round-timer.md) | How do I end a round after a time and show the time left? |
| [Run a sequence of timed steps](how-to/gameplay/sequence-of-timed-steps.md) | How do I run steps one after another, a fixed time apart? |
| [Rebind a key](how-to/gameplay/rebind-a-key.md) | How do I let the player choose the key of an action? |
| [Pause the game](how-to/gameplay/pause-screen.md) | How do I pause and resume with one key? |
| [Record a game](how-to/gameplay/record-a-game.md) | How do I write a video, pictures and a log of a run of my game? |
| [Move between menu, playing and game over](how-to/gameplay/menu-playing-game-over.md) | How do I move a game through a menu, a round and a game-over screen? |
| [Restart the game](how-to/gameplay/restart-the-game.md) | How do I start a fresh round without code that destroys what the last one created? |

### In the browser

| Page | What it answers |
|---|---|
| [Show the score and a HUD](how-to/web/score-and-hud.md) | How do I keep the score in TypeScript and draw it over the game? |
| [Save a high score in the browser](how-to/web/high-score-in-the-browser.md) | How do I keep a value across visits and still test the game in Node? |
| [Draw a debug overlay](how-to/web/debug-overlay.md) | How do I show debug values on the canvas while I play? |
| [Test a web game](how-to/web/test-a-web-game.md) | How do I run the real game in Node, press keys and read the world? |
| [Export your own C functions](how-to/web/export-your-own-c-functions.md) | How do I export an extra `extern "C"` function from the WASM module of a game? |

### The game

| Page | What it answers |
|---|---|
| [Test a desktop game](how-to/test-a-desktop-game.md) | How do I run a desktop game with no display and check what its gameplay did? |
| [Drive the loop yourself](how-to/drive-the-loop-yourself.md) | How do I call `frame` from a test or a tool and choose the input? |
| [Debug the world](how-to/debug-the-world.md) | How do I check the `World`, look at its shape and edit it while the game runs? |
| [Fix common problems](how-to/fix-common-problems.md) | How do I find the cause when the game runs but does not do what I expect? |
| [Keep the hot path fast](how-to/keep-the-hot-path-fast.md) | How do I keep a system that runs over many entities cheap? |
| [Run systems in parallel](how-to/run-systems-in-parallel.md) | How do I use every core for the systems of a phase and for one large query? |
| [Save and restore](how-to/save-and-restore.md) | How do I write a game to bytes and load it into a new one? |
| [Load assets](how-to/load-assets.md) | How do I read an atlas or the chunks of a map from files, free what left, and see an edited file without a restart? |
| [Use a plugin](how-to/use-a-plugin.md) | How do I turn on a plugin that already exists? |
| [Write a plugin](how-to/write-a-plugin.md) | How do I move components, events and systems into a plugin and share it between games? |
| [Package a game](how-to/package-a-game.md) | How do I turn a desktop game into a folder and a zip for players, and read the crash log they send back? |
| [Upgrade the engine](how-to/upgrade-the-engine.md) | How do I move a game to another engine release? |
| [Set up the CI of a game](how-to/set-up-game-ci.md) | How do I run the tests of a game on every push? |
| [Use the engine without `oly`](how-to/use-the-engine-without-oly.md) | How do I build a desktop game with CMake alone, against the prebuilt engine? |
| [Build with an engine checkout](how-to/build-with-an-engine-checkout.md) | How do I change the engine and a game together? |

## Reference

### The behaviour a game relies on

| Page | What it answers |
|---|---|
| [The loop](reference/contract/loop.md) | What does one `frame` run, in which order, and what do pause, hiding and an exception change? |
| [Changes and validity](reference/contract/changes.md) | When does a change to the `World` apply, and what stays valid? |
| [Events](reference/contract/events.md) | When does an event reach its handlers, in which order, and what may a handler do? |
| [Input](reference/contract/input.md) | When is an action pressed, held or released, and when is input captured? |
| [Schedule](reference/contract/schedule.md) | When does a scheduled task run, and what do cancel, pause and states do to it? |
| [States](reference/contract/states.md) | How does a machine change state, and what does its scope clean? |
| [Parallel systems](reference/contract/parallel.md) | Which systems must be ordered, which run side by side, and what may a parallel query callback do? |
| [Save and restore](reference/contract/save-and-restore.md) | What does a save hold, and when may `save` and `restore` be called? |
| [Schema](reference/contract/schema.md) | What does a game rely on when its `.oly` file meets the engine's and the plugins' files? |

### C++

| Page | What it answers |
|---|---|
| [World and entities in C++](reference/cpp/world-and-entities.md) | Which calls create, read, change and destroy entities, record commands and observe changes? |
| [Queries in C++](reference/cpp/queries.md) | Which calls build a query, visit its rows, in parallel too, and read its only row? |
| [Engine, loop and systems in C++](reference/cpp/engine-and-systems.md) | Which calls create the engine, register and order systems, and save, pause or hide the game? |
| [Events in C++](reference/cpp/events.md) | Which calls declare, emit and handle an event? |
| [Input in C++](reference/cpp/input.md) | Which calls bind buttons to actions and read actions, the axis and the pointer? |
| [Assets in C++](reference/cpp/assets.md) | Which types name an asset by a handle, give bytes to the assets through a source, and load, lease and store them? |
| [Schedule in C++](reference/cpp/schedule.md) | Which calls run a task after a delay or every interval, cancel it and carry a payload? |
| [States in C++](reference/cpp/states.md) | Which calls declare machines, request a change, restrict systems to states and scope entities? |
| [Schema in C++](reference/cpp/schema.md) | Which files and functions does the build generate for a schema? |
| [Plugins in C++](reference/cpp/plugins.md) | Which calls write a plugin, install it and reach an installed plugin? |

### TypeScript

| Page | What it answers |
|---|---|
| [TypeScript client](reference/typescript/README.md) | What does the TypeScript API offer, and where is each part? |
| [The web host in TypeScript](reference/typescript/web-host.md) | Which calls load the WASM module, run the loop in a browser tab and deliver input? |
| [World and entities in TypeScript](reference/typescript/world-and-entities.md) | Which calls create, read, change and destroy entities in TypeScript? |
| [Queries in TypeScript](reference/typescript/queries.md) | Which calls build a query and visit its rows in TypeScript? |
| [Engine, loop and systems in TypeScript](reference/typescript/engine-and-systems.md) | Which calls create the engine, register systems and run the loop in TypeScript? |
| [Events in TypeScript](reference/typescript/events.md) | Which calls declare, emit and handle an event in TypeScript? |
| [Input in TypeScript](reference/typescript/input.md) | Which calls bind buttons and read actions in TypeScript? |
| [Schedule in TypeScript](reference/typescript/schedule.md) | Which calls run a task after a delay or every interval in TypeScript? |
| [States in TypeScript](reference/typescript/states.md) | Which calls request a state change and run hooks in TypeScript? |
| [Schema in TypeScript](reference/typescript/schema.md) | Which modules and checks does a schema give TypeScript? |

### Plugins

| Page | What it answers |
|---|---|
| [Plugins](reference/plugins/README.md) | Which plugins does the engine ship, and how does a game turn each one on? |
| [essentials2d](reference/plugins/essentials2d.md) | Which components place and nest entities in 2D? |
| [essentials3d](reference/plugins/essentials3d.md) | Which components place and nest entities in 3D? |
| [physics2d](reference/plugins/physics2d.md) | What does `Body` do, in which phase, and what separates solid colliders? |
| [shapes2d](reference/plugins/shapes2d.md) | Which shapes and shape components does `shapes2d` add? |
| [math](reference/plugins/math.md) | Which curves, vector operations, random generator and hash does `math` add? |
| [crowd2d](reference/plugins/crowd2d.md) | Which grid finds the neighbours of many agents, and what does it guarantee? |
| [canvas2d](reference/plugins/canvas2d.md) | Which calls draw free shapes, and how do they mix with sprites? |
| [text2d](reference/plugins/text2d.md) | Which calls write text in a TTF font, and what does the font path mean? |
| [camera2d](reference/plugins/camera2d.md) | Which resource, actions and system make the 2D camera? |
| [inspector](reference/plugins/inspector.md) | Which calls list the `World` and read or write a field by path? |
| [inspector_imgui](reference/plugins/inspector-imgui.md) | What does the inspector panel show, and how does it take input? |
| [profiler](reference/plugins/profiler.md) | How are the timings of the last frames kept and written as a trace? |
| [recorder](reference/plugins/recorder.md) | How does a game record itself, and what clock do the outputs share? |

### Tools, build and hosts

| Page | What it answers |
|---|---|
| [The `oly` command](reference/cli.md) | How do I install `oly`, and which commands, options, Docker modes and variables does it have? |
| [The game template](reference/game-template.md) | Which files does `oly new` write for a web game and for a desktop game? |
| [CMake](reference/cmake.md) | Which arguments do `oly_add_game` and `oly_add_plugin` take, and which options does a game set? |
| [Native host](reference/native-host.md) | Which calls open the window and run the loop, and what does the host do with each window event? |
| [C API](reference/c-api.md) | Which `oly*` functions, types and constants can a client in another language use? |
| [Errors](reference/errors.md) | What does this message mean, and how do I fix it? |
| [Glossary](reference/glossary.md) | What does each name mean in C++, the C API and TypeScript? |
| [Limits](reference/limits.md) | What does the engine not do, and what are the limits of what it does? |
| [Benchmark results](reference/benchmarks/README.md) | How fast is the engine, and which targets does it meet? |
| [WASM and TypeScript boundary results](reference/benchmarks/bridge/README.md) | What did the boundary benchmarks measure, and how? |
| [Phase 0 baseline](reference/benchmarks/enxame/README.md) | What did the phase 0 scenarios measure, and how noisy is each? |
| [text2d load and write](reference/benchmarks/text2d/README.md) | What does it cost to load a font and to write text in a frame? |
| [recorder frame cost](reference/benchmarks/recorder/README.md) | What does recording add to a frame of 1080p? |

## Explanation

| Page | What it answers |
|---|---|
| [Environments and hosts](explanation/environments-and-hosts.md) | How do the core, an environment, a host and a client fit together, and why does the engine not draw? |
| [Schema](explanation/schema.md) | Why does a game declare its data once, in a `.oly` file? |
| [The ECS model](explanation/ecs-model.md) | How does the archetype ECS store entities, and why is a query cheap? |
| [The loop](explanation/the-loop.md) | Why a fixed step, phases and deferred changes? |
| [Events](explanation/events.md) | Why do events arrive in batches and rounds, and when is an event the right tool? |
| [Input](explanation/input.md) | Why does gameplay read actions instead of keys? |
| [States and scope](explanation/states-and-scope.md) | Why do states own the clean-up of what they create? |
| [Game clock](explanation/game-clock.md) | How does the schedule run on the game clock, and when is a component timer better? |
| [Plugins](explanation/plugins.md) | How does a game turn on engine-level features, and who owns what? |
| [Transforms](explanation/transforms.md) | Why is `WorldTransform` derived from local `Position`, `Rotation`, `Scale` and `Parent`? |
| [Web boundary](explanation/web-boundary.md) | Why does work cross between C++ and TypeScript by block? |
| [Cost model](explanation/cost-model.md) | What does a change cost, and why? |
| [Parallel systems](explanation/parallel-systems.md) | Why do systems declare what they touch, and how does that let them run side by side? |
| [Save and reflection](explanation/save-and-reflection.md) | Why does a save hold what the schema reflects, and which C++ resources may join it? |
| [Assets](explanation/assets.md) | Why are asset handles plain values with explicit leases, and why does a load land at one apply point? |

## Working on the engine

| Page | What it answers |
|---|---|
| [Set up the toolchain](how-to/contributor/set-up-the-toolchain.md) | How do I build the engine and run its tests? |
| [Make a change to the engine](how-to/contributor/make-a-change.md) | How do I take a change from the request to a merged pull request? |
| [Run the benchmarks](how-to/contributor/run-benchmarks.md) | How do I measure the engine and record the result? |
| [Cut a release](how-to/contributor/cut-a-release.md) | How do I publish a version of the engine? |
| [Commands](reference/contributor/commands.md) | Which `./spur` tasks, services and presets does the repository have? |
| [Boundary rules](reference/contributor/boundary-rules.md) | Which includes and imports does the boundary lint reject? |
| [Repository map](reference/contributor/repository.md) | Where is each part of the repository? |
| [Oly architecture](explanation/architecture/README.md) | What are the parts of the engine, and how do they connect? |
| [Modules and boundaries](explanation/architecture/modules-and-boundaries.md) | How does each module depend on the others, and how are the boundaries enforced? |
| [`app`: the `Engine`](explanation/architecture/app.md) | How does the `Engine` run the loop, the systems and the events? |
| [`ecs`: the archetype ECS](explanation/architecture/ecs.md) | How does the ECS store and query data? |
| [Jobs](explanation/architecture/jobs.md) | How does the job system run the systems of a phase on several threads? |
| [`input`: actions](explanation/architecture/input.md) | How does the action map decide what is pressed, held and released? |
| [Schema, `oly-schema` and each game's WASM module](explanation/architecture/schema-and-codegen.md) | How does a `.oly` file become code in each language? |
| [Plugins in the engine](explanation/architecture/plugins.md) | How does a plugin install, own its parts and merge its schema? |
| [`capi`: the C API](explanation/architecture/capi.md) | How is the C API designed, and how does the per-engine script invoker work? |
| [TypeScript packages](explanation/architecture/ts-packages.md) | How are `@oly/core`, `@oly/web-host` and `@oly/testing` built? |
| [Publishing](explanation/architecture/publishing.md) | How does a game outside this repository get the engine, and why is a release built this way? |
| [Build, tests and tools](explanation/architecture/build-and-tests.md) | How are the build, the tests and the tools organized? |
| [Main architectural decisions](explanation/architecture/decisions.md) | Why is the engine built this way, and what does each decision cost? |
| [Specs and plans](superpowers/README.md) | Where is the record of how the engine was designed and built? |

## Conventions

| Page | What it answers |
|---|---|
| [Docs style](reference/contributor/docs-style.md) | Which type is a page, where does it go, and what does a change to the public surface update? |
| [Code style](reference/contributor/code-style.md) | Which rules do the code and its examples follow? |

- `cpp` blocks use the `oly::ecs`, `oly::app`, `oly::input` and `oly::assets` namespaces. `ts` blocks appear only in the TypeScript pages, in `## In TypeScript` sections, in `how-to/web/` and in the web tutorial.
- Commands are `oly` commands, run from Git Bash on Windows ([The `oly` command](reference/cli.md)). Inside the engine repository they are `./spur` tasks, which run inside Docker ([Commands](reference/contributor/commands.md)).
- "Contract error" means the engine refuses the call: C++ stops on `OLY_ASSERT` in debug builds, and TypeScript throws `ContractError` ([Errors](reference/errors.md)).
