oly_add_test(MODULE physics2d NAME phases SOURCES phases.cpp SUPPORT engine/runtime/ecs/tests/support)
oly_add_test(MODULE physics2d NAME integration SOURCES integration.cpp SUPPORT engine/runtime/ecs/tests/support)
oly_add_test(MODULE physics2d NAME contacts SOURCES contacts.cpp SUPPORT engine/runtime/ecs/tests/support)

oly_add_contract_death(MODULE physics2d SOURCE contract_death.cpp
  CASES collider_two_shapes collider_no_shape collider_non_finite_bounds cell_size_not_positive)
oly_add_test(MODULE physics2d NAME events SOURCES events.cpp SUPPORT engine/runtime/ecs/tests/support)
oly_add_test(MODULE physics2d NAME determinism SOURCES determinism.cpp ../../../../engine/runtime/ecs/tests/support/alloc_counter.cpp SUPPORT engine/runtime/ecs/tests/support)
