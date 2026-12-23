#include "oly/input/input_queue.hpp"

#include <doctest/doctest.h>

#include "oly/input/action_map.hpp"

using namespace oly::input;

TEST_CASE("applyTo replays in arrival order") {
  ActionMap map;
  const ButtonAction jump = map.declareButton("jump");

  map.bind(jump, Key::Space);

  InputQueue queue;

  queue.buttonDown(Key::Space);
  queue.buttonUp(Key::Space);
  queue.buttonDown(Key::Space);

  CHECK_FALSE(queue.empty());

  queue.applyTo(map);
  map.capture();

  CHECK(map.button(jump).held);
  CHECK(map.button(jump).pressed);
  CHECK(queue.empty());
}

TEST_CASE("releaseAll replays between the presses that surround it") {
  ActionMap map;
  const ButtonAction jump = map.declareButton("jump");

  map.bind(jump, Key::Space);

  InputQueue queue;

  queue.buttonDown(Key::Space);
  queue.releaseAll();

  queue.applyTo(map);
  map.capture();

  CHECK_FALSE(map.button(jump).held);
}

TEST_CASE("applyTo with nothing queued changes nothing") {
  ActionMap map;
  const ButtonAction jump = map.declareButton("jump");

  map.bind(jump, Key::Space);
  map.buttonDown(Key::Space);

  InputQueue queue;

  queue.applyTo(map);
  map.capture();

  CHECK(map.button(jump) == ButtonState{true, true, false});
}
