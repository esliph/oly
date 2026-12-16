oly_add_engine_plugin(NAME render2d SCHEMA ${CMAKE_CURRENT_SOURCE_DIR}/../render2d.oly DEPENDS core ecs assets app native_host PLUGINS essentials2d)
# Public: a draw system calls SDL on Device::gpu() and Device::commandBuffer().
target_link_libraries(oly_render2d PUBLIC SDL3::SDL3-static)

find_program(OLY_GLSLANG glslangValidator REQUIRED)
set(shaderDirectory ${CMAKE_CURRENT_BINARY_DIR}/render2d_shaders)

function(_oly_render2d_shader source name)
  set(shader ${CMAKE_CURRENT_SOURCE_DIR}/shaders/${source})
  set(spirv ${shaderDirectory}/${source}.spv)
  set(header ${shaderDirectory}/${source}.spv.hpp)
  add_custom_command(
    OUTPUT ${header}
    COMMAND ${CMAKE_COMMAND} -E make_directory ${shaderDirectory}
    COMMAND ${OLY_GLSLANG} -V --target-env vulkan1.0 -o ${spirv} ${shader}
    COMMAND ${CMAKE_COMMAND} -DINPUT=${spirv} -DOUTPUT=${header} -DNAME=${name} -P ${CMAKE_CURRENT_SOURCE_DIR}/cmake/embed_spirv.cmake
    DEPENDS ${shader} ${CMAKE_CURRENT_SOURCE_DIR}/cmake/embed_spirv.cmake
    COMMENT "Compiling shader ${source}"
    VERBATIM)
  target_sources(oly_render2d PRIVATE ${header})
endfunction()

_oly_render2d_shader(sprite.vert SpriteVertexSpirv)
_oly_render2d_shader(tile.vert TileVertexSpirv)
_oly_render2d_shader(sprite.frag SpriteFragmentSpirv)
target_include_directories(oly_render2d PRIVATE ${shaderDirectory})

if(OLY_BUILD_TESTS)
  add_subdirectory(tests)
endif()
