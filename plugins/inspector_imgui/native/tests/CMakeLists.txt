# Vulkan does not run under Wine: the overlay draws on render2d's device, so it is tested on the native build only.
if(NOT CMAKE_CROSSCOMPILING)
  oly_add_test(MODULE inspector_imgui NAME overlay SOURCES overlay.cpp)
  # Leak detection is off for the reason given in render2d's tests.
  set_tests_properties(inspector_imgui.overlay PROPERTIES ENVIRONMENT "SDL_VIDEO_DRIVER=offscreen;ASAN_OPTIONS=detect_leaks=0")

  # The cases reach the widgets of the panel through their ImGui ids and read the text it draws.
  target_link_libraries(inspector_imgui_overlay PRIVATE oly_imgui oly_render2d_test_support)
endif()
