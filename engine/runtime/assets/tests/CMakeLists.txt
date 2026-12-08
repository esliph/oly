oly_add_test(MODULE assets NAME sources SOURCES sources.cpp)
oly_add_test(MODULE assets NAME server SOURCES server.cpp)
oly_add_test(MODULE assets NAME dependencies SOURCES dependencies.cpp)
oly_add_test(MODULE assets NAME hot_reload SOURCES hot_reload.cpp)

oly_add_contract_death(MODULE assets SOURCE contract_death.cpp CASES load_without_loader load_without_source release_below_zero release_stale_handle register_extension_twice register_after_load dependency_out_of_range dependency_wrong_type)
