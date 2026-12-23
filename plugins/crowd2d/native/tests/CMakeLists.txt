oly_add_test(MODULE crowd2d NAME point_grid SOURCES point_grid.cpp ../../../../engine/runtime/ecs/tests/support/alloc_counter.cpp SUPPORT engine/runtime/ecs/tests/support)
oly_add_test(MODULE crowd2d NAME flocking SOURCES flocking.cpp)
oly_add_test(MODULE crowd2d NAME crowd SOURCES crowd.cpp SUPPORT engine/runtime/ecs/tests/support)

oly_add_contract_death(MODULE crowd2d SOURCE contract_death.cpp
  CASES cell_size_zero cell_size_infinite add_not_finite add_too_far search_center_not_finite search_center_too_far search_radius_negative search_radius_infinite
    search_after_add search_after_clear separation_zero_reach flock_zero_reach)
