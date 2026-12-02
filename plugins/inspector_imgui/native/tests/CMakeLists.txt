oly_add_test(MODULE inspector_imgui NAME overlay SOURCES overlay.cpp)
set_tests_properties(inspector_imgui.overlay PROPERTIES ENVIRONMENT SDL_VIDEO_DRIVER=dummy)
