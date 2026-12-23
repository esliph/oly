oly_add_engine_plugin(NAME recorder DEPENDS core ecs app native_host)
# Private: only encoder.cpp calls SDL, to run the encoder.
target_link_libraries(oly_recorder PRIVATE ${OLY_SDL3_TARGET})
# stb_image_write is compiled into stills.cpp alone, so the package exports no target for it.
target_include_directories(oly_recorder SYSTEM PRIVATE $<BUILD_INTERFACE:${stb_SOURCE_DIR}>)
set_property(GLOBAL PROPERTY OLY_PLUGIN_LICENSE_recorder ${OLY_STB_LICENSE})

if(OLY_BUILD_TESTS)
  add_subdirectory(tests)
endif()
