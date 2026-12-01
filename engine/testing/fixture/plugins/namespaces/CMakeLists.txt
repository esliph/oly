oly_add_engine_test_game(namespaces_fixture_game
  ENVIRONMENT native
  SCHEMA ${CMAKE_CURRENT_SOURCE_DIR}/namespaces.oly
  SOURCES namespaces_test.cpp
  DEPENDS core ecs app
  PLUGINS kinematics thruster)
target_link_libraries(namespaces_fixture_game PRIVATE oly_doctest_main)

add_test(NAME fixture.namespaces COMMAND namespaces_fixture_game)
add_test(NAME fixture.namespaces.resolution
  COMMAND namespaces_fixture_game "--test-case=setUpGame resolves every schema type before its first use")
