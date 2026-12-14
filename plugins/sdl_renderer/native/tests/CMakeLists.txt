oly_add_test(MODULE sdl_renderer NAME device SOURCES device.cpp SUPPORT engine/runtime/ecs/tests/support)
set_tests_properties(sdl_renderer.device PROPERTIES ENVIRONMENT SDL_VIDEO_DRIVER=dummy)
