oly_add_engine_test_game(tuning_game
  ENVIRONMENT native
  SCHEMA ${CMAKE_CURRENT_SOURCE_DIR}/tuning_game.oly
  SOURCES tuning_test.cpp
  DEPENDS core ecs app
  PLUGINS tuning)
target_link_libraries(tuning_game PRIVATE oly_doctest_main)

add_test(NAME fixture.tuning COMMAND tuning_game)
