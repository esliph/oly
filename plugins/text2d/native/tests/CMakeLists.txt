oly_add_test(MODULE text2d NAME font_label SOURCES font_label.cpp)
target_include_directories(text2d_font_label PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/../src)

# The font opens by a path relative to this folder, which also works under Wine.
oly_add_test(MODULE text2d NAME font SOURCES font.cpp)
set_tests_properties(text2d.font PROPERTIES WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR})
