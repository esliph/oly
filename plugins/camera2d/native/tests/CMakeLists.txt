oly_add_test(MODULE camera2d NAME camera SOURCES camera.cpp SUPPORT engine/runtime/ecs/tests/support)
oly_add_test(MODULE camera2d NAME view SOURCES view.cpp)
oly_add_test(MODULE camera2d NAME settings SOURCES settings.cpp)
oly_add_test(MODULE camera2d NAME bounds SOURCES bounds.cpp)
oly_add_test(MODULE camera2d NAME shake SOURCES shake.cpp)
oly_add_test(MODULE camera2d NAME follow SOURCES follow.cpp SUPPORT engine/runtime/ecs/tests/support)

oly_add_contract_death(MODULE camera2d SOURCE contract_death.cpp
  CASES viewport_not_set zoom_range_invalid bounds_inverted bounds_without_viewport two_targets)
