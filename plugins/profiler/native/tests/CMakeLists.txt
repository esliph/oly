oly_add_test(MODULE profiler NAME recorder SOURCES recorder.cpp ../../../../engine/runtime/ecs/tests/support/alloc_counter.cpp SUPPORT engine/runtime/ecs/tests/support)

oly_add_test(MODULE profiler NAME trace SOURCES trace.cpp SUPPORT engine/runtime/ecs/tests/support)

oly_add_contract_death(MODULE profiler SOURCE contract_death.cpp
  CASES profiler_timing_off profiler_timing_restarted profiler_start_after_first_frame)
