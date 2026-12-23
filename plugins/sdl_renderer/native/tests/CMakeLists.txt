oly_add_test(MODULE sdl_renderer NAME device SOURCES device.cpp SUPPORT engine/runtime/ecs/tests/support)
set_tests_properties(sdl_renderer.device PROPERTIES ENVIRONMENT SDL_VIDEO_DRIVER=dummy)

oly_add_contract_death(MODULE sdl_renderer SOURCE contract_death.cpp CASES set_receiver_twice)

if(OLY_ASSERTS_ENABLED)
  set_tests_properties(sdl_renderer.contract_death.set_receiver_twice PROPERTIES ENVIRONMENT SDL_VIDEO_DRIVER=dummy)
endif()
