oly_add_test(MODULE native_host NAME window SOURCES window.cpp)
set_tests_properties(native_host.window PROPERTIES ENVIRONMENT SDL_VIDEO_DRIVER=dummy)

oly_add_test(MODULE native_host NAME input SOURCES input.cpp)
set_tests_properties(native_host.input PROPERTIES ENVIRONMENT SDL_VIDEO_DRIVER=dummy)

oly_add_test(MODULE native_host NAME game SOURCES game.cpp)
set_tests_properties(native_host.game PROPERTIES ENVIRONMENT SDL_VIDEO_DRIVER=dummy)

oly_add_test(MODULE native_host NAME distribution SOURCES distribution.cpp)

oly_add_test(MODULE native_host NAME event_filters SOURCES event_filters.cpp)
set_tests_properties(native_host.event_filters PROPERTIES ENVIRONMENT SDL_VIDEO_DRIVER=dummy)

oly_add_contract_death(MODULE native_host SOURCE contract_death.cpp CASES add_filter_inside_filter remove_filter_inside_filter remove_unknown_filter)
