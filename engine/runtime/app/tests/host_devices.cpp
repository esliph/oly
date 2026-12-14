#include "oly/app/host_devices.hpp"

#include <doctest/doctest.h>

using oly::app::letterbox;
using oly::app::Viewport;

TEST_CASE("letterbox fills a window of the same aspect") {
  const Viewport viewport = letterbox({1280, 720}, {640, 360});

  CHECK(viewport.x == 0.0f);
  CHECK(viewport.y == 0.0f);
  CHECK(viewport.width == 1280.0f);
  CHECK(viewport.height == 720.0f);
}

TEST_CASE("letterbox centers the logical area in a wider window") {
  const Viewport viewport = letterbox({1280, 720}, {640, 480});

  CHECK(viewport.x == 160.0f);
  CHECK(viewport.y == 0.0f);
  CHECK(viewport.width == 960.0f);
  CHECK(viewport.height == 720.0f);
}

TEST_CASE("letterbox centers the logical area in a taller window") {
  const Viewport viewport = letterbox({640, 480}, {640, 360});

  CHECK(viewport.x == 0.0f);
  CHECK(viewport.y == 60.0f);
  CHECK(viewport.width == 640.0f);
  CHECK(viewport.height == 360.0f);
}

TEST_CASE("letterbox floors the fitted side and keeps a half-pixel offset") {
  const Viewport viewport = letterbox({1001, 500}, {640, 360});

  CHECK(viewport.width == 888.0f);
  CHECK(viewport.height == 500.0f);
  CHECK(viewport.x == 56.5f);
}

TEST_CASE("letterbox of a minimized window is empty") {
  const Viewport viewport = letterbox({0, 0}, {640, 360});

  CHECK(viewport.width == 0.0f);
  CHECK(viewport.height == 0.0f);
}
