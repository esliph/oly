# cmake -DGLSLANG=<path> -DOUTPUT_DIRECTORY=<scratch folder> -P shaders_current.cmake: fails when a committed header of
# shaders/compiled/ is not what its shader compiles to.
cmake_minimum_required(VERSION 3.25)

set(native ${CMAKE_CURRENT_LIST_DIR}/..)
file(REMOVE_RECURSE ${OUTPUT_DIRECTORY})
include(${native}/cmake/compile_shaders.cmake)

foreach(header sprite.vert.spv.h tile.vert.spv.h triangle.vert.spv.h sprite.frag.spv.h)
  file(READ ${OUTPUT_DIRECTORY}/${header} compiled)
  set(committed "")

  if(EXISTS ${native}/shaders/compiled/${header})
    file(READ ${native}/shaders/compiled/${header} committed)
  endif()

  if(NOT compiled STREQUAL committed)
    message(FATAL_ERROR "${header} is not what its shader compiles to: run ./spur shaders")
  endif()
endforeach()
