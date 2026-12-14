oly_add_test(MODULE core NAME unit_small_map SOURCES unit_small_map.cpp)
oly_add_test(MODULE core NAME stable_id SOURCES stable_id.cpp)
oly_add_test(MODULE core NAME id_registry SOURCES id_registry.cpp)

set(coreDeathCases registry_collision)

if(EMSCRIPTEN)
  list(APPEND coreDeathCases job_pool_needs_threads)
else()
  list(APPEND coreDeathCases job_pool_too_many_threads)
endif()

oly_add_contract_death(MODULE core SOURCE contract_death.cpp CASES ${coreDeathCases})
oly_add_test(MODULE core NAME reflection SOURCES reflection.cpp)
oly_add_test(MODULE core NAME job_pool SOURCES job_pool.cpp)
oly_add_test(MODULE core NAME cpp23 SOURCES cpp23.cpp)
