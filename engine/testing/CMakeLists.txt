add_subdirectory(fixture/plugins/counting)
add_subdirectory(fixture/plugins/doubling)
add_subdirectory(fixture/plugins/kinematics)
add_subdirectory(fixture/plugins/thruster)
add_subdirectory(fixture/plugins/lights)
add_subdirectory(fixture/plugins/bells)
add_subdirectory(fixture/plugins/tuning)

if(OLY_ENVIRONMENT STREQUAL "web")
  oly_add_engine_test_game(fixture_game
    ENVIRONMENT web
    SCHEMA ${CMAKE_CURRENT_SOURCE_DIR}/fixture/fixture.oly
    SOURCES fixture/systems.cpp
    DEPENDS core ecs app capi input
    PLUGINS doubling
    TYPESCRIPT ${CMAKE_CURRENT_SOURCE_DIR}/fixture/schema)

  if(OLY_BUILD_TESTS)
    add_test(NAME ts.testing.wasm COMMAND ${OLY_NODE} --test ${PROJECT_SOURCE_DIR}/engine/testing/dist/tests/wasm/)
    set_tests_properties(ts.testing.wasm PROPERTIES ENVIRONMENT OLY_FIXTURE_MODULE=$<TARGET_FILE:fixture_game>)
  endif()

  # The native-only fixtures are not built on web, but the boundary lint still reads their sources: register their owner.
  oly_register_target(OLY_GAMES plugin_fixture_game ${CMAKE_CURRENT_SOURCE_DIR}/fixture/plugins/native core ecs assets app counting doubling)
  oly_register_target(OLY_GAMES namespaces_fixture_game ${CMAKE_CURRENT_SOURCE_DIR}/fixture/plugins/namespaces core ecs app kinematics thruster)
  oly_register_target(OLY_GAMES order_lights_first_game ${CMAKE_CURRENT_SOURCE_DIR}/fixture/plugins/order ecs app input lights bells)
  oly_register_target(OLY_GAMES order_bells_first_game ${CMAKE_CURRENT_SOURCE_DIR}/fixture/plugins/order ecs app input lights bells)
  oly_register_target(OLY_GAMES saves_full_game ${CMAKE_CURRENT_SOURCE_DIR}/fixture/plugins/saves core ecs app input counting doubling kinematics lights)
  oly_register_target(OLY_GAMES saves_assets_game ${CMAKE_CURRENT_SOURCE_DIR}/fixture/plugins/saves/assets core ecs assets app input counting doubling)
  oly_register_target(OLY_GAMES saves_reader_game ${CMAKE_CURRENT_SOURCE_DIR}/fixture/plugins/saves/reader core ecs app input counting doubling thruster bells)
  oly_register_target(OLY_GAMES tuning_game ${CMAKE_CURRENT_SOURCE_DIR}/fixture/plugins/tuning_game core ecs app tuning)
else()
  add_subdirectory(fixture/plugins/native)
  add_subdirectory(fixture/plugins/namespaces)
  add_subdirectory(fixture/plugins/order)
  add_subdirectory(fixture/plugins/saves)
  add_subdirectory(fixture/plugins/tuning_game)
endif()
