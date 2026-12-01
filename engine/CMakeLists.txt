# oly-schema runs at build time, so it is built for the machine; WASM builds use the schema-tool preset's. It comes before
# the runtime, whose app module runs it.
if(NOT EMSCRIPTEN)
  add_subdirectory(schema/codegen)
  add_subdirectory(environments/web/clients/typescript/codegen)
endif()

add_subdirectory(runtime)

if(EMSCRIPTEN)
  add_subdirectory(environments/web/host/native)
endif()

if(OLY_BUILD_NATIVE_HOST)
  add_subdirectory(environments/native/host)
endif()

if(OLY_BUILD_GAMES AND OLY_ENVIRONMENT STREQUAL "web")
  if(OLY_BUILD_TESTS)
    add_test(NAME ts.core.unit COMMAND ${OLY_NODE} --test ${PROJECT_SOURCE_DIR}/engine/environments/web/clients/typescript/core/dist-tests/unit/)
    add_test(NAME ts.web_host.unit COMMAND ${OLY_NODE} --test ${PROJECT_SOURCE_DIR}/engine/environments/web/host/js/dist-tests/)
  endif()

  add_subdirectory(testing)
elseif(OLY_BUILD_TESTS AND OLY_ENVIRONMENT STREQUAL "native")
  add_subdirectory(testing)
endif()
