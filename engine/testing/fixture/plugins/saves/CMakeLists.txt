oly_add_engine_test_game(saves_full_game
  ENVIRONMENT native
  SCHEMA ${CMAKE_CURRENT_SOURCE_DIR}/saves.oly
  SOURCES saves_test.cpp
  DEPENDS core ecs app input
  PLUGINS counting doubling kinematics lights)
target_link_libraries(saves_full_game PRIVATE oly_doctest_main)

add_test(NAME fixture.saves COMMAND saves_full_game "--test-case-exclude=write the cross-build save")

# fixture.saves.write makes the save that the reader game, a build with the thruster and bells plugins and without kinematics and
# lights, loads in fixture.saves.read.
add_test(NAME fixture.saves.write
  COMMAND saves_full_game "--test-case=write the cross-build save"
  WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR})
set_tests_properties(fixture.saves.write PROPERTIES FIXTURES_SETUP saves_file)

oly_add_engine_test_game(saves_reader_game
  ENVIRONMENT native
  SCHEMA ${CMAKE_CURRENT_SOURCE_DIR}/saves_v2.oly
  SOURCES saves_reader_test.cpp
  DEPENDS core ecs app input
  PLUGINS counting doubling thruster bells)
target_link_libraries(saves_reader_game PRIVATE oly_doctest_main)

add_test(NAME fixture.saves.read
  COMMAND saves_reader_game
  WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR})
set_tests_properties(fixture.saves.read PROPERTIES FIXTURES_REQUIRED saves_file)
