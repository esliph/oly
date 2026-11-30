foreach(variant IN ITEMS lights_first bells_first)
  if(variant STREQUAL "lights_first")
    set(plugins lights bells)
  else()
    set(plugins bells lights)
  endif()

  oly_add_engine_test_game(order_${variant}_game
    ENVIRONMENT native
    SCHEMA ${CMAKE_CURRENT_SOURCE_DIR}/order.oly
    SOURCES order_test.cpp ${PROJECT_SOURCE_DIR}/engine/runtime/core/tests/support/doctest_main.cpp
    DEPENDS ecs app input
    PLUGINS ${plugins})
  target_link_libraries(order_${variant}_game PRIVATE doctest::doctest)

  if(variant STREQUAL "lights_first")
    target_compile_definitions(order_${variant}_game PRIVATE ORDER_LIGHTS_FIRST)
  endif()

  add_test(NAME fixture.order.${variant} COMMAND order_${variant}_game)
endforeach()
