# Oly — roadmap of reusable game mechanics — design

Date: 2026-12-22. Written on `worktree-phase7c-engine-package` at `4e9b226`. A roadmap: it fixes the stages, their
order, their gates and the rules every stage keeps. Each stage gets its own brainstorm, spec and plan, one at a time.

Updated: 2026-12-23, on `feat/canvas2d` at `1763d40`, with a thirteenth experiment, metamorphosis: §2 gains its findings,
§5 gains stages 8 and 9 and the requirements of stage 7, and §8 gains their risks.

Updated: 2026-12-23, on `develop` at `713c7b3`: `particles2d` leaves stage 4 and is postponed with no date
**[user decision]**. Stage 4 is the camera alone: delivered, with its port still to do.

Updated: 2026-12-23, on `develop` at `03d0a0f`: stage 6, chains and limbs, is dropped and stays in the games
**[user decision]**.

Marking: **[user decision]** was decided in the conversation; **[author decision]** was my choice while writing, which
the user may review; **[fact]** was read in the code; **[inference]** is deduced from it; **[hypothesis]** needs a
measurement.

It complements `2026-11-24-aaa-roadmap-design.md`, which covers the engine's core, and changes none of its phases.

Input: twelve experiments made with the engine, kept outside the repository by the user (abissal, abisso, avenida,
colosso, errata, ladeira, mare-negra, orbita, pulsar, queimada, virada, whalefall). What they show is restated in §2, so
no stage depends on a file outside the repository.

## 1. Intent

Extract from the experiments the mechanics that other games can reuse, and offer them as engine features or plugins. The
focus stays on creating games **[user decision]**: a piece enters because it helps to make a game, not because the
experiments repeat it.

## 2. What the experiments show

The counts come from searches and partial reading, with nothing built or run. A piece under another name may be missing
from a count.

| Piece | Games | What repeats | What varies |
|---|---|---|---|
| Triangle batch for free drawing | 10 | vertices and indices, sprite and quad, clear after flush | color type, where the camera applies, blend handling |
| World-to-screen transform | 10 | `(world - camera) * zoom + half` | who applies it; three games use a projection instead |
| Text with an own font | 9 | glyph atlas, alignment | runtime TTF (5) or an atlas baked by a script (4) |
| Random | 12 | an integer generator and a unit float | generator, and where the state lives |
| `mix` and `smoothstep` | 9 each | the formula | names |
| Own vector type | 9 | `x`, `y` and the operators | one 3D, one in `f64` |
| Particles | 11 | velocity, drag, gravity, age, destroy at the end | 2D or height, age or remaining time, what happens on the ground |
| Procedural chains, limbs and paths | 7 | points that follow the one before (3), two-bone legs (2), stepping gait (3) | almost everything else |
| Camera shake | 6 | an offset from a trauma value | the decay |
| Visible area | 8 | a rectangle from the camera, to skip what is outside | the projection |
| Neighbour grid | 4 | rebuilt each step by counting sort, contiguous cells | payload, limit of neighbours |
| Bloom | 7 | a chain of smaller targets, added back | levels, threshold |
| Video recording | 12 | frame readback into a pipe to `ffmpeg` | codec, stills, ranges |
| Event log for a soundtrack | 8 | time, name and position of an event | the format |

- **[fact]** No experiment turns `render2d` on; all twelve draw with `sdl_renderer`. None says why.
- **[fact]** `render2d` draws `Sprite` and `TileChunk` only, with alpha blending and nearest sampling. The experiments
  need free triangles, additive light and linear sampling, and their comments complain of no mipmaps, no antialiasing and
  no shaders.
- **[fact]** Five experiments compile `stb_truetype` out of the Dear ImGui sources the engine fetches for
  `inspector_imgui`. That is not a public contract of the engine.
- **[fact]** `EngineContext` and `DirectContext` have no call that reaches a resource. Four experiments pass the `World`
  through `userData` to get one.

**Bias of the sample [inference].** Most experiments are scripted films, not games. Recording, bloom and cinematic cameras
count for less than their numbers, and the needs of an interactive game (menus, input feel, balance) barely appear.

### The thirteenth experiment

Metamorphosis, read on 2026-12-23: 120 000 entities go through eight equations. It is a scripted film too, so the bias
above holds. The table keeps the counts of the first twelve.

- **[fact]** It orders nine systems in a chain only because all of them write one component, although each runs in a
  different state of one machine. Abisso, colosso and errata also order systems that conflict and whose states never
  coincide.
- **[fact]** It writes its own `Vector3`, as mare-negra does, and `essentials3d` has an internal 3D vector. `math` has only
  `Vector2`.
- **[fact]** It adds up its light in a `float` buffer on the CPU, with bloom, tone mapping and dithering. The target of
  `render2d` has 8 bits per channel, where many faint additive shapes lose precision or saturate.
- **[fact]** That buffer costs about 90 to 130 ms a frame, on one thread: 120 000 synthetic points at 1920 × 1080, GCC 14
  with `-O3`, in Docker on WSL2. Only the order of magnitude counts.
- **[fact]** It pipes its frames to `ffmpeg`, as the other twelve do, and ignores a failed write and the exit code. It
  builds a shell command with the path between single quotes, so a path with a `'` breaks it.

What stays in that game **[author decision]**: the equations, the complex numbers and the integrators (only orbita shares
one, the leapfrog); the timeline of its acts and its perspective camera, which §3 already leaves out; and the trail its
light leaves.

## 3. Goals, non-goals, anti-goals

Goals:

- A game gets the pieces of §5 from a plugin, with no copy of the code of another game.
- Each plugin is independent: a game turns on only what it uses and pays nothing for the rest.
- Each stage closes with an experiment ported to the new piece and its own version deleted.

Non-goals:

- Audio, UI and gamepad input: `limits.md` lists them as not planned, and this roadmap does not change that.
- Procedural chains, limbs and gaits: each game writes its own (§5, stage 6).
- Projected views (2.5D, isometric, perspective), film scripts and timelines: each belongs to its game.
- Keeping the look of an experiment identical after it is ported.

Anti-goals (a stage that does one of these fails even if it works):

- A game concept enters `engine/` or `plugins/` (a fish, a wave, a soldier).
- A plugin grows an option that only one experiment needs.
- A second drawing layer over `sdl_renderer`.

## 4. Approaches

**Where free drawing lives.**

| | Approach | Trade-off | Verdict |
|---|---|---|---|
| A | over `render2d` | shaders, mipmaps and antialiasing become possible, and the engine keeps one drawing path; costs more, and the experiments change renderer | **chosen [user decision]** |
| B | over `sdl_renderer` | faster, since the experiments' code already works that way; keeps its limits and gives the engine two paths | rejected |

**Where the math lives.**

| | Approach | Trade-off | Verdict |
|---|---|---|---|
| A | a plugin `math` | a game turns it on, and other plugins depend on it; `Vector2` breaks no rule of the core | **chosen**: proposed by the user, recommended by the author |
| B | in `core` | always there, but the core does not use it, and a 2D type may not enter it | rejected |
| C | recipes in the how-to guides | no API to keep, but each game copies the code again | rejected |

**Order.** Mechanics of games come before tools for showing a game, so neighbour search goes ahead of recording
**[user decision on the focus, author decision on the order]**. For the same reason the light passes (stage 9) come after
the mechanics and before recording **[author decision]**.

## 5. The stages

| Stage | Content | Depends on |
|---|---|---|
| 1 — foundation | the plugin `math`; resources reachable from handlers, tasks and state hooks | — |
| 2 — free drawing | the plugin `canvas2d` over `render2d` | 1 |
| 3 — text | the plugin `text2d` over `canvas2d` | 2 |
| 8 — exclusive states and `Vector3` | no order between systems whose states never coincide; `Vector3` in `math` | 1 |
| 4 — camera | `camera2d` extended | 1 |
| 5 — neighbour search | many agents that separate, group or chase | 1 |
| 9 — light | a `float` target, bloom and tone mapping in `render2d` | 2 |
| 7 — recording | the plugin `recorder` | 2 |

The rows are in the default order. A number only names its stage: 8 and 9 came later, and the specs already written cite
the others by number. Stage 6 was dropped, and its number is not reused. A stage whose dependencies are met may move
earlier, decided when the previous stage closes.

### Stage 1 — foundation

`math`: headers and an `.oly`, no system and no install, like `shapes2d` **[author decision]**.

- Curves: `mix`, `smoothstep`, `approach` (an exponential approach that does not depend on the step length), and
  wrapping and turning an angle.
- `Vector2` with sum, scale, length, normalize and rotate.
- `struct Random { state: u64 }`, which a game puts in its own resources. The state is then in the save, and two systems
  with a generator each do not conflict. One global resource would make every system that draws a number conflict.
- A stateless hash to a unit float, from an entity or any key, safe inside `eachParallel`.
- The generator and its conversion to `float` are the engine's own code: the distributions of `<random>` give different
  sequences in different standard libraries.
- Value noise stays out: three experiments use it.

Resources in handlers: `EngineContext` gets a way to reach a resource. Handlers, tasks and hooks run outside the systems,
so there is no declared access to check **[inference]**; the stage's spec confirms it before it fixes the call.

### Stage 2 — `canvas2d`

- Shapes: quad, triangle, polygon, ellipse, line, ribbon (a strip with a width and a color per point) and atlas sprite,
  with a color per vertex.
- Blending: alpha and additive. Sampling: nearest and linear.
- The code that generates triangles is separate from the device, so tests check it with no window.
- World or screen coordinates, chosen by the game per layer.
- Bloom, vignette and light masks are not in this stage. Bloom is in stage 9; the other two come later, as passes over
  `render2d`, when a game asks.

Open for the stage's spec: how the canvas interleaves with the layers of `render2d.drawFrame`, and how a game fills a
canvas in `Extract` under the pipelined mode.

### Stage 3 — `text2d`

A TTF font as an asset, UTF-8, alignment, letter spacing and text measurement. Its font library is a declared dependency
of the plugin, not a file of Dear ImGui.

### Stage 4 — camera

`camera2d`:

- Shake from a trauma value, smooth follow of a target, limits of the map, world-to-screen and its inverse, and the
  visible rectangle.
- The pan and zoom of today keep working. A game that writes `Camera` itself orders against `moveCamera`, as today.

Delivered in `develop` (`2026-12-23-camera2d-gameplay-design.md`). The port of rule 2 (§6) is still to do, so the stage is
not closed.

### Postponed — `particles2d`

Out of stage 4, with no date **[user decision]**. No other stage depends on it. What was planned, for when it returns:

- Position, velocity, drag, gravity, age and duration; size and color over life; emission in bursts; destruction at the
  end of life.
- It starts with a benchmark of the two layouts: `Position`, which brings `WorldTransform`, against an own `x` and `y`.
  See §7 for why the answer may change later.
- Height, for 2.5D particles, stays out until a second kind of game needs it.
- It needs stages 1 and 2.

### Stage 5 — neighbour search

First, a benchmark: `physics2d::ColliderIndex` against a grid of points rebuilt each step, on the workload of a crowd
that separates. The experiments wrote four grids, but none states that `ColliderIndex` was tried and rejected.

- If `ColliderIndex` is close enough, the stage delivers a how-to guide and no new structure.
- If not, it delivers a point grid, and the spec decides whether it belongs to `physics2d` or to its own plugin.

Separation, grouping and chasing are functions over the result, in the same stage.

Delivered in `develop` as the plugin `crowd2d` (`2026-12-23-crowd2d-design.md`), with `pulsar` ported (§6, rule 2).

### Dropped — stage 6, chains and limbs

It stays in the games **[user decision]**. No other stage depends on it. What the reading of the experiments found:

- **[fact]** Three small calculations repeat: a chain whose points keep a distance from the one before (abisso, errata,
  whalefall), a two-bone limb that reaches a point (errata, colosso), and a foot that moves from one place to another and
  reports its landing (errata, mare-negra, colosso).
- **[fact]** What starts a step differs: the distance to the foot in errata, a clock in mare-negra and colosso.
- **[fact]** Neither `pulsar` nor `abissal` uses any of the three.

### Stage 7 — `recorder`

Frame readback, video through `ffmpeg`, stills at given moments and an event log. It helps to show a game, not to create
one, so it comes last **[author decision]**.

- It records a game that draws with `sdl_renderer` and one that draws with `render2d`.
- It reports an `ffmpeg` that does not start, stops early or ends with an error.
- Any valid path works: it never becomes part of a shell command as raw text.

### Stage 8 — exclusive states and `Vector3`

Two small and independent pieces, each with its own spec if the first one grows.

Exclusive states, in `app`:

- Two systems do not conflict when both are restricted to states of one machine and share none of them. Every system of a
  step runs under the same states, so the two never run in one step.
- It reverses a decision of `2026-11-26-phase1-declared-access-design.md` ("Restricting a system to states or to paused
  steps does not exempt it from the conflict check"), which gives no reason. The part on paused steps stays.
- States of two different machines never exempt a pair.
- `setSystemStates` and `setSystemStateMask` may change a restriction between two frames, after the check of the first
  one. A change that makes two systems with no order conflict must be an error, not a data race. The spec decides how.
- The how-to and the contract of parallel systems change with it (`docs/reference/contract/parallel.md`).

`Vector3`, in `math`:

- Sum, difference, scale, `dot`, `cross`, `length`, `normalize` and `mix`, with the rules of `Vector2` for contract errors
  and for the same bits on `native` and `web`.
- It reopens a non-goal of `2026-12-23-math-and-context-resources-design.md`. Matrices and quaternions stay out.

### Stage 9 — light

In `render2d`, since it owns the target and the passes:

- A `float` target, so additive shapes add up past 1 and faint ones keep their precision.
- Bloom and tone mapping, over that target. Dithering, if 8 bits show bands on the screen.
- A game that does not turn it on keeps the target and the cost of today.
- The trail of metamorphosis, a target that keeps the light of the frame before, stays out: one game uses it.

Open for the stage's spec: whether text and HUD layers stay out of the bloom, and the cost on a real GPU, since Docker
draws on the CPU.

## 6. Rules every stage keeps

1. **One stage at a time.** Brainstorm, spec, plan, implementation.
2. **Port to prove.** A stage closes when `pulsar` (a small interactive game) or `abissal` (about 129 000 entities, by its
   README) uses the new piece and its own version is gone. The port happens outside this repository, and the engine never
   names an experiment. When neither game uses the piece, the stage's spec names another experiment. For exclusive states
   and `Vector3` it is metamorphosis.
3. **Measure before choosing a layout.** A claim of cost with no number is a **[hypothesis]**, and the spec says which
   benchmark confirms it.
4. **The repository's rules hold.** Engine plugins in `plugins/`, `engine/` never depends on them, and a public API change
   updates `docs/` and `CHANGELOG.md` in the same change.
5. **Native first.** The spec of a stage says what `web` gets. `canvas2d`, `text2d` and the light passes are `native` only,
   because `render2d` is.

## 7. To revisit at another time: `Position` without `WorldTransform`

A game cannot use `Position` alone, and this has to be reviewed at another moment **[user decision]**. It is not a stage
of this roadmap.

- **[fact]** `essentials2d` and `essentials3d` register `imply<Position, WorldTransform>()`, so every entity with
  `Position` gets a `WorldTransform`. A game cannot turn off the essentials of its dimension.
- **[fact]** In 2D that is 20 bytes on top of the 8 of `Position`, an observer at each spawn and a propagation for each
  entity that moves.
- **[fact]** `docs/explanation/transforms.md` measures the propagation of a root at 3.1 ns at 100 000 entities, about
  0.3 ms for a step where all of them move. The cost of the spawn is not measured.
- **[fact]** Two experiments (colosso and whalefall) state this as the reason their particles keep an own `x` and `y`.
  Such an entity cannot have a parent, be a `Sprite` or take part in `physics2d`.
- **[inference]** The review reaches everything that reads `WorldTransform`: `render2d`, `physics2d`, `shapes2d` and the
  hierarchy.

Until then, a plugin of this roadmap that keeps its own position says so in its reference page, with the reason. The
layout benchmark is postponed with `particles2d` (§5), so this review has no numbers of its own yet.

## 8. Risks

| Risk | Effect | Owner |
|---|---|---|
| The sample is mostly films | a plugin serves a film and not a game | every stage: rule 2, with `pulsar` first where it applies |
| `render2d` needs Vulkan | a machine that ran an experiment with OpenGL or software cannot run the port | 2 |
| `canvas2d` needs changes inside `render2d` | the stage grows | 2: its spec settles the interleaving before the plan |
| The review of §7 changes `Position` after `particles2d` is delivered | `particles2d` changes its public components | `particles2d`, if it returns: its spec says what would change |
| `sinf` and `expf` differ between `native` and `web` | a function of `math` breaks an equal hash across environments | 1: its spec says which functions give that guarantee |
| A state restriction changes after the first frame | two systems that the check exempted run side by side and race | 8: its spec refuses or checks the change |
| The light passes are measured only on a CPU Vulkan driver | their cost on a real GPU is unknown | 9: a measurement on real hardware before it closes |
