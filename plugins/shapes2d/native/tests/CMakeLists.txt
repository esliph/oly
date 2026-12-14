oly_add_test(MODULE shapes2d NAME components SOURCES components.cpp SUPPORT engine/runtime/ecs/tests/support)
oly_add_test(MODULE shapes2d NAME geometry SOURCES geometry.cpp)

oly_add_contract_death(MODULE shapes2d SOURCE contract_death.cpp
  CASES pose_circle_negative_radius pose_box_negative_half_width pose_axis_aligned_negative_half_height pose_capsule_negative_half_length)
oly_add_test(MODULE shapes2d NAME overlap SOURCES overlap.cpp)
