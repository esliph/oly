oly_add_engine_plugin(NAME camera2d SCHEMA ${CMAKE_CURRENT_SOURCE_DIR}/../camera2d.oly DEPENDS core ecs app input PLUGINS essentials2d math shapes2d)

if(OLY_BUILD_TESTS)
  add_subdirectory(tests)
endif()
