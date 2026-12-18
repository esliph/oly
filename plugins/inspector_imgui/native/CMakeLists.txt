oly_add_engine_plugin(NAME inspector_imgui DEPENDS core ecs assets app input native_host PLUGINS inspector render2d profiler)
target_link_libraries(oly_inspector_imgui PRIVATE oly_imgui)

if(OLY_BUILD_TESTS)
  add_subdirectory(tests)
endif()
