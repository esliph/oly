oly_add_module(NAME app DEPENDS input ecs assets core)

# A web build has no pthreads: the engine refuses EngineConfig::pipelined there.
if(EMSCRIPTEN)
  target_compile_definitions(oly_app PRIVATE OLY_HAS_THREADS=0)
else()
  target_compile_definitions(oly_app PRIVATE OLY_HAS_THREADS=1)
endif()

# The header of the engine's own schema, which the generated headers of games and plugins include.
oly_schema_tool(schemaTool schemaToolDependency)
oly_engine_file(appSchema APP_SCHEMA)
set(generatedRoot ${CMAKE_CURRENT_BINARY_DIR}/oly_app_generated)
set(generatedHeader ${generatedRoot}/oly/app/schema.generated.hpp)

add_custom_command(
  OUTPUT ${generatedHeader}
  COMMAND ${schemaTool} --app ${appSchema} --emit cpp-plugin=${generatedRoot}/oly/app
  DEPENDS ${appSchema} ${schemaToolDependency}
  COMMENT "Generating the C++ schema of the engine"
  VERBATIM)

target_sources(oly_app PRIVATE ${generatedHeader})
target_include_directories(oly_app PUBLIC $<BUILD_INTERFACE:${generatedRoot}>)

if(OLY_BUILD_TESTS)
  add_subdirectory(tests)
endif()
