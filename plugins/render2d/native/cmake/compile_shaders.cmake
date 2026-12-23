# cmake -DGLSLANG=<path> -DOUTPUT_DIRECTORY=<folder> -P compile_shaders.cmake: writes <folder>/<shader>.spv.h for each
# shader of render2d.
cmake_minimum_required(VERSION 3.25)

set(shaders
  "sprite.vert|SpriteVertexSpirv"
  "tile.vert|TileVertexSpirv"
  "triangle.vert|TriangleVertexSpirv"
  "sprite.frag|SpriteFragmentSpirv")

file(MAKE_DIRECTORY ${OUTPUT_DIRECTORY})

foreach(shader IN LISTS shaders)
  string(REPLACE "|" ";" fields "${shader}")
  list(GET fields 0 source)
  list(GET fields 1 identifier)
  set(spirv ${OUTPUT_DIRECTORY}/${source}.spv)

  execute_process(
    COMMAND ${GLSLANG} -V --target-env vulkan1.0 -o ${spirv} ${CMAKE_CURRENT_LIST_DIR}/../shaders/${source}
    OUTPUT_VARIABLE log
    ERROR_VARIABLE log
    RESULT_VARIABLE result)

  if(NOT result EQUAL 0)
    message(FATAL_ERROR "${source} does not compile:\n${log}")
  endif()

  file(READ ${spirv} bytes HEX)
  file(REMOVE ${spirv})
  string(REGEX REPLACE "([0-9a-f][0-9a-f])" "0x\\1," bytes "${bytes}")
  file(WRITE ${OUTPUT_DIRECTORY}/${source}.spv.h "#pragma once\n\ninline constexpr unsigned char ${identifier}[] = {${bytes}};\n")
endforeach()
