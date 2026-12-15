oly_add_engine_plugin(NAME physics2d SCHEMA ${CMAKE_CURRENT_SOURCE_DIR}/../physics2d.oly DEPENDS core ecs app PLUGINS essentials2d shapes2d)

if(OLY_BUILD_TESTS)
  add_subdirectory(tests)
endif()

if(OLY_BUILD_BENCH)
  add_subdirectory(bench)
endif()
