oly_add_module(NAME app DEPENDS input ecs assets core)

# The header of the engine's own schema, which the generated headers of games and plugins include.
oly_schema_tool(schemaTool schemaToolDependency)
oly_app_schema(appSchema)
set(generatedRoot ${CMAKE_CURRENT_BINARY_DIR}/oly_app_generated)
set(generatedHeader ${generatedRoot}/oly/app/schema.generated.hpp)
add_custom_command(
  OUTPUT ${generatedHeader}
  COMMAND ${schemaTool} --app ${appSchema} --emit cpp-plugin=${generatedRoot}/oly/app
  DEPENDS ${appSchema} ${schemaToolDependency}
  COMMENT "Generating the C++ schema of the engine"
  VERBATIM)
target_sources(oly_app PRIVATE ${generatedHeader})
target_include_directories(oly_app PUBLIC ${generatedRoot})

if(OLY_BUILD_TESTS)
  add_subdirectory(tests)
endif()
