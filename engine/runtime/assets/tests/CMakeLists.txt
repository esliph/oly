oly_add_test(MODULE assets NAME sources SOURCES sources.cpp)
oly_add_test(MODULE assets NAME server SOURCES server.cpp)
oly_add_test(MODULE assets NAME dependencies SOURCES dependencies.cpp)
oly_add_test(MODULE assets NAME hot_reload SOURCES hot_reload.cpp)

# A web build has no loader threads and polls only on pollNow: the hot reload cases that need a loader thread or the poll
# interval skip there, because a gated loader running inline on the test's own thread would spin forever.
if(EMSCRIPTEN)
  target_compile_definitions(assets_hot_reload PRIVATE OLY_HAS_THREADS=0)
else()
  target_compile_definitions(assets_hot_reload PRIVATE OLY_HAS_THREADS=1)
endif()

# Loader threads and gates can hang a suite instead of failing it: a bound turns a hang into a failure.
set_tests_properties(assets.sources assets.server assets.dependencies assets.hot_reload PROPERTIES TIMEOUT 120)

oly_add_contract_death(MODULE assets SOURCE contract_death.cpp CASES load_without_loader load_without_source release_below_zero release_stale_handle register_extension_twice register_after_load dependency_out_of_range dependency_wrong_type)
