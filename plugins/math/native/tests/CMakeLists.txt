oly_add_test(MODULE math NAME curves SOURCES curves.cpp)
oly_add_test(MODULE math NAME vector SOURCES vector.cpp)
oly_add_test(MODULE math NAME random SOURCES random.cpp)
oly_add_test(MODULE math NAME hash SOURCES hash.cpp)
oly_add_test(MODULE math NAME restore SOURCES restore.cpp)
oly_add_test(MODULE math NAME easing SOURCES easing.cpp)
oly_add_test(MODULE math NAME aiming SOURCES aiming.cpp)
oly_add_test(MODULE math NAME spring SOURCES spring.cpp)

oly_add_contract_death(MODULE math SOURCE contract_death.cpp
  CASES smoothstep_equal_edges turn_towards_negative_max_turn approach_negative_rate approach_negative_delta_time normalize_zero normalize_vector3_zero below_zero_count
    move_towards_negative_max_distance move_towards_vector_negative_max_distance wrap_empty_range fraction_equal_edges remap_equal_edges intercept_time_zero_speed
    spring_step_zero_frequency spring_step_negative_delta_time spring_step_damping_out_of_range)
