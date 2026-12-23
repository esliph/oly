oly_add_test(MODULE render2d NAME atlas SOURCES atlas.cpp support/atlas_file.cpp)
set_tests_properties(render2d.atlas PROPERTIES ENVIRONMENT SDL_VIDEO_DRIVER=dummy)

oly_add_test(MODULE render2d NAME chunks SOURCES chunks.cpp SUPPORT engine/runtime/ecs/tests/support)
oly_add_test(MODULE render2d NAME sprites SOURCES sprites.cpp support/atlas_file.cpp SUPPORT engine/runtime/ecs/tests/support)
target_include_directories(render2d_sprites PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/../src)
set_tests_properties(render2d.chunks render2d.sprites PROPERTIES ENVIRONMENT SDL_VIDEO_DRIVER=dummy)

oly_add_test(MODULE render2d NAME triangles SOURCES triangles.cpp support/atlas_file.cpp SUPPORT engine/runtime/app/tests/support)
target_include_directories(render2d_triangles PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/../src)
set_tests_properties(render2d.triangles PROPERTIES ENVIRONMENT SDL_VIDEO_DRIVER=dummy)

set(render2dDeathCases triangle_batch_past_indices triangle_index_past_vertices)

# It opens a GPU device, as the GPU tests below do.
if(NOT CMAKE_CROSSCOMPILING)
  list(APPEND render2dDeathCases set_receiver_twice)
endif()

oly_add_contract_death(MODULE render2d SOURCE contract_death.cpp CASES ${render2dDeathCases})

# Vulkan does not run under Wine: the GPU tests are for the native build only.
if(NOT CMAKE_CROSSCOMPILING)
  # Leak detection is off for the GPU tests: lavapipe leaks from JIT-compiled code, which sits in no module a LeakSanitizer
  # suppression can name (measured 2026-12-15 on Mesa from Debian trixie). AddressSanitizer stays on.
  set(oly_gpu_test_environment "SDL_VIDEO_DRIVER=offscreen;ASAN_OPTIONS=detect_leaks=0")

  # Also linked by the tests of the plugins that draw on render2d's device.
  add_library(oly_render2d_test_support STATIC support/atlas_file.cpp support/target_capture.cpp)
  target_include_directories(oly_render2d_test_support PUBLIC support)
  target_link_libraries(oly_render2d_test_support PUBLIC oly::render2d doctest::doctest)
  oly_warnings(oly_render2d_test_support)

  oly_add_test(MODULE render2d NAME device SOURCES device.cpp SUPPORT engine/runtime/ecs/tests/support)
  target_link_libraries(render2d_device PRIVATE oly_render2d_test_support)
  set_tests_properties(render2d.device PROPERTIES ENVIRONMENT "${oly_gpu_test_environment}")

  if(OLY_ASSERTS_ENABLED)
    set_tests_properties(render2d.contract_death.set_receiver_twice PROPERTIES ENVIRONMENT "${oly_gpu_test_environment}")
  endif()

  oly_add_test(MODULE render2d NAME draw SOURCES draw.cpp SUPPORT engine/runtime/ecs/tests/support)
  target_link_libraries(render2d_draw PRIVATE oly_render2d_test_support)
  set_tests_properties(render2d.draw PROPERTIES ENVIRONMENT "${oly_gpu_test_environment}")

  find_program(OLY_GLSLANG glslangValidator)
  add_test(NAME render2d.shaders_current
    COMMAND ${CMAKE_COMMAND} -DGLSLANG=${OLY_GLSLANG} -DOUTPUT_DIRECTORY=${CMAKE_CURRENT_BINARY_DIR}/shaders_current
            -P ${CMAKE_CURRENT_SOURCE_DIR}/shaders_current.cmake)

  if(NOT OLY_GLSLANG)
    set_tests_properties(render2d.shaders_current PROPERTIES DISABLED TRUE)
  endif()
endif()
