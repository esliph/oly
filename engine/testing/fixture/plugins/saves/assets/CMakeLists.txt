# The fixture's own schema declares the Text asset and the types that hold its handle.
oly_add_engine_test_game(saves_assets_game
  ENVIRONMENT native
  SCHEMA ${CMAKE_CURRENT_SOURCE_DIR}/../../../fixture.oly
  SOURCES assets_test.cpp
  DEPENDS core ecs assets app input
  PLUGINS doubling)
target_link_libraries(saves_assets_game PRIVATE oly_doctest_main)

add_test(NAME fixture.saves.assets COMMAND saves_assets_game)
