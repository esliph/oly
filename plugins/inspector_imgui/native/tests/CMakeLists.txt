oly_add_test(MODULE inspector_imgui NAME overlay SOURCES overlay.cpp)
set_tests_properties(inspector_imgui.overlay PROPERTIES ENVIRONMENT SDL_VIDEO_DRIVER=dummy)

# The cases reach the widgets of the panel through their ImGui ids and read the text it draws.
target_link_libraries(inspector_imgui_overlay PRIVATE oly_imgui)
