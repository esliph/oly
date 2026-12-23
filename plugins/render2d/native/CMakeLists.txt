oly_add_engine_plugin(NAME render2d SCHEMA ${CMAKE_CURRENT_SOURCE_DIR}/../render2d.oly DEPENDS core ecs assets app native_host PLUGINS essentials2d)
# Public: a draw system calls SDL on Device::gpu() and Device::commandBuffer().
target_link_libraries(oly_render2d PUBLIC ${OLY_SDL3_TARGET})
target_include_directories(oly_render2d PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/shaders/compiled)

if(OLY_BUILD_TESTS)
  add_subdirectory(tests)
endif()

if(OLY_BUILD_BENCH)
  add_subdirectory(bench)
endif()
