oly_add_engine_plugin(NAME text2d SCHEMA ${CMAKE_CURRENT_SOURCE_DIR}/../text2d.oly DEPENDS core ecs assets app native_host PLUGINS essentials2d math render2d canvas2d)
# stb_truetype is compiled into font_bake.cpp alone, so the package exports no target for it.
target_include_directories(oly_text2d SYSTEM PRIVATE $<BUILD_INTERFACE:${stb_SOURCE_DIR}>)
set_property(GLOBAL PROPERTY OLY_PLUGIN_LICENSE_text2d ${OLY_STB_LICENSE})

if(OLY_BUILD_TESTS)
  add_subdirectory(tests)
endif()

if(OLY_BUILD_BENCH)
  add_subdirectory(bench)
endif()
