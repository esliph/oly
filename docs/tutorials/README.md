# Tutorial

[Docs](../README.md#tutorials)

In this series we build one small game with Oly: a top-down arena. We move a white square with the keyboard. Red enemies arrive in waves from the corners and chase us; each one that reaches us takes a point of health, and each yellow pickup we touch adds to the score. The game opens on a menu, ends on a game over screen, and starts again with `Enter`.

We write the game in C++ for the desktop, one part at a time. Every part starts from the game as the previous part left it, ends with a game that runs, and shows each file it changes in full or as an exact excerpt. The last part runs the same game in the browser.

## What we need

- A Linux or Windows computer, with the tools that [part 1](1-create-the-game.md) lists and checks.
- Some C++: functions, structs, lambdas and templates as a user. We do not need to know an ECS.
- For the browser part, Emscripten and Node.js, which [that part](web.md) lists.

## The parts

1. [Create the game](1-create-the-game.md): a square that moves in a window, made from the template.
2. [Add enemies](2-add-enemies.md): enemies that bounce off the walls, and two kinds of entity on screen.
3. [Chase the player](3-chase-the-player.md): enemies that follow the player.
4. [Spawn on a timer](4-spawn-on-a-timer.md): waves on the game clock, faster each time, and pickups.
5. [Damage and health](5-damage-and-health.md): touching an enemy hurts, touching a pickup scores, and the game stops at zero health.
6. [Menu and game over](6-menu-and-game-over.md): a menu, a round and a game over screen, with a restart.
7. [Test the game](7-test-the-game.md): a test that plays a round without a window.

Then [The same game in the browser](web.md): the C++ gameplay in WebAssembly, with the keys and the drawing in TypeScript.
