oly_add_engine_plugin(NAME inspector_imgui DEPENDS core ecs assets app input native_host PLUGINS inspector render2d profiler)
target_link_libraries(oly_inspector_imgui PRIVATE oly_imgui)
set_property(GLOBAL PROPERTY OLY_PLUGIN_LICENSE_inspector_imgui ${OLY_IMGUI_LICENSE})

if(OLY_BUILD_TESTS)
  add_subdirectory(tests)
endif()
