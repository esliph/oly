oly_add_test(MODULE physics2d NAME phases SOURCES phases.cpp SUPPORT engine/runtime/ecs/tests/support)
oly_add_test(MODULE physics2d NAME integration SOURCES integration.cpp SUPPORT engine/runtime/ecs/tests/support)
oly_add_test(MODULE physics2d NAME contacts SOURCES contacts.cpp SUPPORT engine/runtime/ecs/tests/support)
oly_add_test(MODULE physics2d NAME collider_index SOURCES collider_index.cpp SUPPORT engine/runtime/ecs/tests/support)

oly_add_contract_death(MODULE physics2d SOURCE contract_death.cpp
  CASES collider_two_shapes collider_no_shape collider_non_finite_bounds cell_size_not_positive index_containing_point_not_finite index_overlapping_shape_not_finite index_overlapping_capsule_end_not_finite index_raycast_direction_not_unit index_raycast_origin_not_finite penetration_slop_invalid)
oly_add_test(MODULE physics2d NAME events SOURCES events.cpp SUPPORT engine/runtime/ecs/tests/support)
oly_add_test(MODULE physics2d NAME determinism SOURCES determinism.cpp ../../../../engine/runtime/ecs/tests/support/alloc_counter.cpp SUPPORT engine/runtime/ecs/tests/support)
set_tests_properties(physics2d.determinism PROPERTIES LABELS slow)
oly_add_test(MODULE physics2d NAME response SOURCES response.cpp SUPPORT engine/runtime/ecs/tests/support)
oly_add_test(MODULE physics2d NAME response_steps SOURCES response_steps.cpp SUPPORT engine/runtime/ecs/tests/support)
oly_add_test(MODULE physics2d NAME restore SOURCES restore.cpp SUPPORT engine/runtime/ecs/tests/support)
