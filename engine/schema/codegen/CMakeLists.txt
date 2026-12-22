oly_add_module(NAME schema DEPENDS core)

add_executable(oly-schema tool/main.cpp)
target_link_libraries(oly-schema PRIVATE oly::schema)
oly_warnings(oly-schema)
set_target_properties(oly-schema PROPERTIES RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin)

# The package's oly-schema runs on a machine whose libstdc++ and glibc are not the ones it was linked with.
if(OLY_INSTALL)
  target_link_options(oly-schema PRIVATE -static)
endif()

if(OLY_BUILD_TESTS)
  add_subdirectory(tests)
endif()
