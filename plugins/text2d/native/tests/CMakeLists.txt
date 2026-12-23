oly_add_test(MODULE text2d NAME font_label SOURCES font_label.cpp)
target_include_directories(text2d_font_label PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/../src)

# The font opens by a path relative to this folder, which also works under Wine.
oly_add_test(MODULE text2d NAME font SOURCES font.cpp)
set_tests_properties(text2d.font PROPERTIES WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR})

oly_add_test(MODULE text2d NAME utf8 SOURCES utf8.cpp)
target_include_directories(text2d_utf8 PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/../src)

oly_add_test(MODULE text2d NAME measure SOURCES measure.cpp)

oly_add_contract_death(MODULE text2d SOURCE contract_death.cpp
  CASES measure_size_zero write_size_zero measure_size_infinite write_size_infinite)

oly_add_test(MODULE text2d NAME writer SOURCES writer.cpp)
set_tests_properties(text2d.writer PROPERTIES WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR})

# Vulkan does not run under Wine: the capture test is for the native build only.
if(NOT CMAKE_CROSSCOMPILING)
  oly_add_test(MODULE text2d NAME draw SOURCES draw.cpp)
  target_link_libraries(text2d_draw PRIVATE oly_render2d_test_support)
  # Leak detection is off for the reason given in render2d's tests.
  set_tests_properties(text2d.draw PROPERTIES ENVIRONMENT "SDL_VIDEO_DRIVER=offscreen;ASAN_OPTIONS=detect_leaks=0" WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR})
endif()
