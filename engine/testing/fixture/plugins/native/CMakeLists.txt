oly_add_engine_test_game(plugin_fixture_game
  ENVIRONMENT native
  SCHEMA ${CMAKE_CURRENT_SOURCE_DIR}/plugin_fixture.oly
  SOURCES plugins_test.cpp
  DEPENDS core ecs assets app
  PLUGINS doubling)
target_link_libraries(plugin_fixture_game PRIVATE oly_doctest_main)

add_test(NAME fixture.plugins COMMAND plugin_fixture_game)
