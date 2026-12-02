oly_add_engine_test_game(saves_reader_game
  ENVIRONMENT native
  SCHEMA ${CMAKE_CURRENT_SOURCE_DIR}/saves_v2.oly
  SOURCES saves_reader_test.cpp
  DEPENDS core ecs app input
  PLUGINS counting doubling thruster bells)
target_link_libraries(saves_reader_game PRIVATE oly_doctest_main)

add_test(NAME fixture.saves.read
  COMMAND saves_reader_game
  WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}/..)
set_tests_properties(fixture.saves.read PROPERTIES FIXTURES_REQUIRED saves_file)
