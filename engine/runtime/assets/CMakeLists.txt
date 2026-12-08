oly_add_module(NAME assets DEPENDS ecs core)

# A web build has no pthreads: every load runs inside the apply point there.
if(EMSCRIPTEN)
  target_compile_definitions(oly_assets PRIVATE OLY_HAS_THREADS=0)
else()
  target_compile_definitions(oly_assets PRIVATE OLY_HAS_THREADS=1)
endif()

# The browser has no file system the engine reads from: a web build leaves the file source out.
if(EMSCRIPTEN)
  get_target_property(assetsSources oly_assets SOURCES)
  list(FILTER assetsSources EXCLUDE REGEX "file_source\\.cpp$")
  set_property(TARGET oly_assets PROPERTY SOURCES ${assetsSources})
endif()

if(OLY_BUILD_TESTS)
  add_subdirectory(tests)
endif()
