add_subdirectory(fixture/plugins/counting)
add_subdirectory(fixture/plugins/doubling)
add_subdirectory(fixture/plugins/kinematics)
add_subdirectory(fixture/plugins/thruster)

if(OLY_ENVIRONMENT STREQUAL "web")
  oly_add_engine_test_game(fixture_game
    ENVIRONMENT web
    SCHEMA ${CMAKE_CURRENT_SOURCE_DIR}/fixture/fixture.oly
    SOURCES fixture/systems.cpp
    DEPENDS ecs app capi input
    PLUGINS doubling
    TYPESCRIPT ${CMAKE_CURRENT_SOURCE_DIR}/fixture/schema)

  if(OLY_BUILD_TESTS)
    add_test(NAME ts.testing.wasm COMMAND ${OLY_NODE} --test ${PROJECT_SOURCE_DIR}/engine/testing/dist/tests/wasm/)
    set_tests_properties(ts.testing.wasm PROPERTIES ENVIRONMENT OLY_FIXTURE_MODULE=$<TARGET_FILE:fixture_game>)
  endif()

  # The native-only fixtures are not built on web, but the boundary lint still reads their sources: register their owner.
  oly_register_target(OLY_GAMES namespaces_fixture_game ${CMAKE_CURRENT_SOURCE_DIR}/fixture/plugins/namespaces ecs app kinematics thruster)
else()
  add_subdirectory(fixture/plugins/native)
  add_subdirectory(fixture/plugins/namespaces)
endif()
