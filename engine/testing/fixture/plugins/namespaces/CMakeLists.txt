oly_add_engine_test_game(namespaces_fixture_game
  ENVIRONMENT native
  SCHEMA ${CMAKE_CURRENT_SOURCE_DIR}/namespaces.oly
  SOURCES namespaces_test.cpp ${PROJECT_SOURCE_DIR}/engine/runtime/core/tests/support/doctest_main.cpp
  DEPENDS ecs app
  PLUGINS kinematics thruster)
target_link_libraries(namespaces_fixture_game PRIVATE doctest::doctest)

add_test(NAME fixture.namespaces COMMAND namespaces_fixture_game)
