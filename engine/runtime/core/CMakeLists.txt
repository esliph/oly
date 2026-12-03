oly_add_module(NAME core)
target_compile_definitions(oly_core PUBLIC OLY_ENABLE_ASSERTS=${OLY_ASSERTS_ENABLED})

# A web build has no pthreads (the engine runs one thread there), and -pthread would change its ABI.
if(NOT EMSCRIPTEN)
  find_package(Threads REQUIRED)
  target_link_libraries(oly_core PUBLIC Threads::Threads)
  target_compile_definitions(oly_core PRIVATE OLY_HAS_THREADS=1)
else()
  target_compile_definitions(oly_core PRIVATE OLY_HAS_THREADS=0)
endif()

if(OLY_BUILD_TESTS)
  add_subdirectory(tests)
endif()
