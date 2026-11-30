oly_add_engine_plugin(NAME essentials2d SCHEMA ${CMAKE_CURRENT_SOURCE_DIR}/../essentials2d.oly DEPENDS ecs app core)

if(OLY_BUILD_TESTS)
  add_subdirectory(tests)
endif()

if(OLY_BUILD_BENCH)
  add_subdirectory(bench)
endif()
