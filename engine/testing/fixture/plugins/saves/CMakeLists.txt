oly_add_engine_test_game(saves_full_game
  ENVIRONMENT native
  SCHEMA ${CMAKE_CURRENT_SOURCE_DIR}/saves.oly
  SOURCES saves_test.cpp
  DEPENDS core ecs app input
  PLUGINS counting doubling kinematics lights)
target_link_libraries(saves_full_game PRIVATE oly_doctest_main)

add_test(NAME fixture.saves COMMAND saves_full_game)
