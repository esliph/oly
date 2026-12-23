#include "oly/input/action_map.hpp"

#include <doctest/doctest.h>

#include <algorithm>

#include "oly/core/stable_id.hpp"

namespace {

  using namespace oly::input;

  struct Fixture {
    ActionMap map;
    ButtonAction jump = map.declareButton("jump");

    ButtonState state(ButtonAction action) {
      return map.button(action);
    }
  };

  constexpr ButtonState pressedHeld{true, true, false};
  constexpr ButtonState heldOnly{false, true, false};
  constexpr ButtonState releasedOnly{false, false, true};
  constexpr ButtonState idle{false, false, false};

}

TEST_CASE("pressed on the edge step, held while pressed, released on release") {
  Fixture fixture;

  fixture.map.bind(fixture.jump, Key::Space);

  fixture.map.buttonDown(Key::Space);
  fixture.map.capture();

  CHECK(fixture.state(fixture.jump) == pressedHeld);

  fixture.map.capture();

  CHECK(fixture.state(fixture.jump) == heldOnly);

  fixture.map.buttonUp(Key::Space);
  fixture.map.capture();

  CHECK(fixture.state(fixture.jump) == releasedOnly);

  fixture.map.capture();

  CHECK(fixture.state(fixture.jump) == idle);
}

TEST_CASE("a tap shorter than a step is not lost") {
  Fixture fixture;

  fixture.map.bind(fixture.jump, Key::Space);

  fixture.map.buttonDown(Key::Space);
  fixture.map.buttonUp(Key::Space);
  fixture.map.capture();

  CHECK(fixture.state(fixture.jump) == ButtonState{true, false, true});

  fixture.map.capture();

  CHECK(fixture.state(fixture.jump) == idle);
}

TEST_CASE("empty queue keeps the state") {
  Fixture fixture;

  fixture.map.bind(fixture.jump, Key::Space);

  fixture.map.buttonDown(Key::Space);
  fixture.map.capture();
  fixture.map.capture();
  fixture.map.capture();

  CHECK(fixture.state(fixture.jump).held);
  CHECK_FALSE(fixture.state(fixture.jump).pressed);
}

TEST_CASE("auto-repeat is ignored") {
  Fixture fixture;

  fixture.map.bind(fixture.jump, Key::Space);

  fixture.map.buttonDown(Key::Space);
  fixture.map.buttonDown(Key::Space);
  fixture.map.buttonDown(Key::Space);
  fixture.map.capture();

  CHECK(fixture.state(fixture.jump).pressed);

  fixture.map.buttonUp(Key::Space);
  fixture.map.capture();

  CHECK(fixture.state(fixture.jump).released);
  CHECK_FALSE(fixture.state(fixture.jump).held);
}

TEST_CASE("two keys on the same action: releasing one does not produce released") {
  Fixture fixture;

  fixture.map.bind(fixture.jump, Key::Space);
  fixture.map.bind(fixture.jump, Key::ShiftLeft);

  fixture.map.buttonDown(Key::Space);
  fixture.map.buttonDown(Key::ShiftLeft);
  fixture.map.capture();

  CHECK(fixture.state(fixture.jump) == pressedHeld);

  fixture.map.buttonUp(Key::Space);
  fixture.map.capture();

  CHECK_FALSE(fixture.state(fixture.jump).released);
  CHECK(fixture.state(fixture.jump).held);

  fixture.map.buttonUp(Key::ShiftLeft);
  fixture.map.capture();

  CHECK(fixture.state(fixture.jump).released);
}

TEST_CASE("same button on two actions: both react") {
  Fixture fixture;
  const ButtonAction confirm = fixture.map.declareButton("confirm");

  fixture.map.bind(fixture.jump, Key::Space);
  fixture.map.bind(confirm, Key::Space);

  fixture.map.buttonDown(Key::Space);
  fixture.map.capture();

  CHECK(fixture.state(fixture.jump).pressed);
  CHECK(fixture.state(confirm).pressed);
}

TEST_CASE("repeated binding does not duplicate") {
  Fixture fixture;

  fixture.map.bind(fixture.jump, Key::Space);
  fixture.map.bind(fixture.jump, Key::Space);

  fixture.map.buttonDown(Key::Space);
  fixture.map.buttonUp(Key::Space);
  fixture.map.capture();

  CHECK(fixture.state(fixture.jump) == ButtonState{true, false, true});
}

TEST_CASE("releaseAll releases everything and the late keyup is ignored") {
  Fixture fixture;

  fixture.map.bind(fixture.jump, Key::W);

  fixture.map.buttonDown(Key::W);
  fixture.map.capture();
  fixture.map.releaseAll();
  fixture.map.buttonUp(Key::W);
  fixture.map.capture();

  CHECK(fixture.state(fixture.jump).released);

  fixture.map.capture();

  CHECK_FALSE(fixture.state(fixture.jump).released);
  CHECK_FALSE(fixture.state(fixture.jump).held);
}

TEST_CASE("axis: WASD, cancellation and normalized diagonal") {
  ActionMap map;
  const Axis2dAction move = map.declareAxis2d("move");

  map.bind(move, Axis2dBinding{Key::W, Key::S, Key::A, Key::D});

  map.buttonDown(Key::W);
  map.capture();

  CHECK(map.axis2d(move).x == doctest::Approx(0.0f));
  CHECK(map.axis2d(move).y == doctest::Approx(-1.0f));

  map.buttonDown(Key::S);
  map.capture();

  CHECK(map.axis2d(move).y == doctest::Approx(0.0f));

  map.buttonUp(Key::S);
  map.buttonDown(Key::D);
  map.capture();

  CHECK(map.axis2d(move).x == doctest::Approx(0.70710677f));
  CHECK(map.axis2d(move).y == doctest::Approx(-0.70710677f));
}

TEST_CASE("axis with two bindings: each direction is OR") {
  ActionMap map;
  const Axis2dAction move = map.declareAxis2d("move");

  map.bind(move, Axis2dBinding{Key::W, Key::S, Key::A, Key::D});
  map.bind(move, Axis2dBinding{Key::ArrowUp, Key::ArrowDown, Key::ArrowLeft, Key::ArrowRight});

  map.buttonDown(Key::A);
  map.buttonDown(Key::ArrowRight);
  map.capture();

  CHECK(map.axis2d(move).x == doctest::Approx(0.0f));
  CHECK(map.axis2d(move).y == doctest::Approx(0.0f));

  map.buttonUp(Key::A);
  map.buttonUp(Key::ArrowRight);
  map.buttonDown(Key::W);
  map.buttonDown(Key::ArrowUp);
  map.capture();

  CHECK(map.axis2d(move).x == doctest::Approx(0.0f));
  CHECK(map.axis2d(move).y == doctest::Approx(-1.0f));
}

TEST_CASE("pointer: invalid until the first pointerMove, then the last position") {
  ActionMap map;
  const PointerAction aim = map.declarePointer("aim");

  map.capture();

  CHECK_FALSE(map.pointer(aim).valid);

  map.pointerMove(1.0f, 2.0f);
  map.pointerMove(3.0f, 4.0f);
  map.capture();

  CHECK(map.pointer(aim).x == 3.0f);
  CHECK(map.pointer(aim).y == 4.0f);
  CHECK(map.pointer(aim).valid);
}

TEST_CASE("rebinding with the button pressed produces no edges") {
  Fixture fixture;

  fixture.map.buttonDown(Key::Space);
  fixture.map.capture();

  fixture.map.bind(fixture.jump, Key::Space);
  fixture.map.capture();

  CHECK(fixture.state(fixture.jump) == heldOnly);

  fixture.map.clearBindings(fixture.jump.id);
  fixture.map.capture();

  CHECK(fixture.state(fixture.jump) == idle);
}

TEST_CASE("rebinding only takes effect from the next capture") {
  Fixture fixture;

  fixture.map.bind(fixture.jump, Key::Space);
  fixture.map.buttonDown(Key::Space);

  CHECK_FALSE(fixture.state(fixture.jump).pressed);
}

TEST_CASE("isBound works for button and axis") {
  ActionMap map;
  const ButtonAction jump = map.declareButton("jump");
  const Axis2dAction move = map.declareAxis2d("move");

  map.bind(jump, Key::Space);
  map.bind(move, Axis2dBinding{Key::W, Key::S, Key::A, Key::D});

  CHECK(map.isBound(Key::Space));
  CHECK(map.isBound(Key::D));
  CHECK_FALSE(map.isBound(Key::Q));

  map.clearBindings(jump.id);

  CHECK_FALSE(map.isBound(Key::Space));
}

TEST_CASE("snapshot: one ActionState per ActionId with the bits") {
  ActionMap map;
  const ButtonAction jump = map.declareButton("jump");
  const Axis2dAction move = map.declareAxis2d("move");
  const PointerAction aim = map.declarePointer("aim");

  map.bind(jump, Key::Space);
  map.bind(move, Axis2dBinding{Key::W, Key::S, Key::A, Key::D});

  CHECK(map.actionCount() == 3);
  CHECK(actionKind(aim.id) == ActionKind::Pointer);
  CHECK(actionName(move.id) == "move");

  map.buttonDown(Key::Space);
  map.buttonDown(Key::D);
  map.pointerMove(5.0f, 6.0f);
  map.capture();

  const auto snapshot = map.snapshot();
  const ActionId highest = std::max({jump.id, move.id, aim.id});

  REQUIRE(snapshot.size() == highest + 1);
  CHECK(snapshot[jump.id].flags == (ActionPressed | ActionHeld));
  CHECK(snapshot[move.id].x == 1.0f);
  CHECK(snapshot[move.id].flags == 0u);
  CHECK(snapshot[aim.id].flags == ActionValid);
  CHECK(snapshot[aim.id].x == 5.0f);
  CHECK(snapshot[aim.id].y == 6.0f);
}

TEST_CASE("ids are per process and start at 1") {
  const ButtonAction first = buttonAction("ids::first");
  const Axis2dAction second = axis2dAction("ids::second");

  CHECK(first.id >= 1);
  CHECK(buttonAction("ids::first").id == first.id);
  CHECK(second.id == first.id + 1);
  CHECK(actionName(first.id) == "ids::first");
  CHECK(actionKind(second.id) == ActionKind::Axis2d);
  CHECK(resolveAction(oly::core::stableIdOf("ids::first"), "ids::first", ActionKind::Button) == first.id);
}

TEST_CASE("an undeclared slot reads zero in the snapshot") {
  const ButtonAction skipped = buttonAction("slots::skipped");

  ActionMap map;
  const ButtonAction used = map.declareButton("slots::used");

  map.bind(used, Key::Space);
  map.buttonDown(Key::Space);
  map.capture();

  REQUIRE(map.snapshot().size() > skipped.id);
  CHECK_FALSE(map.declared(skipped.id));
  CHECK(map.declared(used.id));
  CHECK(map.snapshot()[skipped.id].flags == 0u);
  CHECK(map.snapshot()[0].flags == 0u);
  CHECK(map.snapshot()[used.id].flags == (ActionPressed | ActionHeld));
  CHECK(map.actionCount() == 1);
}

TEST_CASE("the snapshot has a slot per id up to the highest declared") {
  const ButtonAction low = buttonAction("range::low");
  const ButtonAction high = buttonAction("range::high");
  ActionMap map;

  CHECK(map.snapshot().empty());

  map.declare(low.id);

  CHECK(map.snapshot().size() == low.id + 1);

  map.declare(high.id);

  CHECK(map.snapshot().size() == high.id + 1);
  CHECK(map.actionCount() == 2);
}
