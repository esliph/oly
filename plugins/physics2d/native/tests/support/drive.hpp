#pragma once

#include "oly/app/system_parameters.hpp"
#include "oly/physics2d/schema.generated.hpp"

// What a game does to move a body: write its velocity from its own input every step, before the physics.
struct Drive {
  float velocityX;
  float velocityY;
};

inline void applyDrive(oly::app::Query<oly::physics2d::Body, const Drive> bodies) {
  bodies.each([](oly::physics2d::Body& body, const Drive& drive) {
    body = oly::physics2d::Body{drive.velocityX, drive.velocityY};
  });
}
