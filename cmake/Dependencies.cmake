include(FetchContent)

if(OLY_BUILD_TESTS)
  set(DOCTEST_WITH_TESTS OFF CACHE BOOL "" FORCE)
  set(DOCTEST_WITH_MAIN_IN_STATIC_LIB OFF CACHE BOOL "" FORCE)

  FetchContent_Declare(doctest
    GIT_REPOSITORY https://github.com/doctest/doctest.git
    GIT_TAG v2.5.3
    SYSTEM)
  FetchContent_MakeAvailable(doctest)

  # The doctest implementation is costly to compile: build it once, not in every test executable.
  add_library(oly_doctest_main STATIC ${PROJECT_SOURCE_DIR}/engine/runtime/core/tests/support/doctest_main.cpp)
  target_link_libraries(oly_doctest_main PUBLIC doctest::doctest)
  oly_warnings(oly_doctest_main)
  oly_wasm_exceptions(oly_doctest_main)
endif()

if(OLY_BUILD_BENCH)
  set(BENCHMARK_ENABLE_TESTING OFF CACHE BOOL "" FORCE)
  set(BENCHMARK_ENABLE_GTEST_TESTS OFF CACHE BOOL "" FORCE)
  set(BENCHMARK_ENABLE_INSTALL OFF CACHE BOOL "" FORCE)

  FetchContent_Declare(benchmark
    GIT_REPOSITORY https://github.com/google/benchmark.git
    GIT_TAG v1.8.3
    SYSTEM)
  FetchContent_MakeAvailable(benchmark)
endif()

if(OLY_BUILD_NATIVE_HOST)
  if(OLY_USE_SYSTEM_SDL3)
    include(OlySystemSdl3)
    oly_find_system_sdl3()
  else()
    # SDL ignores a misspelled option without a warning: check the configure summary when changing this list.
    set(SDL_SHARED OFF CACHE BOOL "" FORCE)
    set(SDL_STATIC ON CACHE BOOL "" FORCE)
    set(SDL_TEST_LIBRARY OFF CACHE BOOL "" FORCE)

    foreach(subsystem AUDIO CAMERA JOYSTICK HAPTIC HIDAPI SENSOR POWER)
      set(SDL_${subsystem} OFF CACHE BOOL "" FORCE)
    endforeach()

    if(OLY_INSTALL)
      set(SDL_INSTALL ON CACHE BOOL "" FORCE)
      set(SDL_INSTALL_CPACK OFF CACHE BOOL "" FORCE)
    endif()

    FetchContent_Declare(SDL3
      GIT_REPOSITORY https://github.com/libsdl-org/SDL.git
      GIT_TAG release-3.2.30
      GIT_SHALLOW TRUE
      SYSTEM)
    FetchContent_MakeAvailable(SDL3)

    oly_set_engine_file(SDL3_LICENSE ${sdl3_SOURCE_DIR}/LICENSE.txt)
    set(OLY_SDL3_TARGET SDL3::SDL3-static CACHE INTERNAL "The SDL3 the native host and the plugins link")
  endif()

  # stb has no CMakeLists.txt, so this only fetches it. The pinned commit has no tag for a shallow clone, so its archive.
  FetchContent_Declare(stb
    URL https://github.com/nothings/stb/archive/9f755b604db3492df2cbeb39bf84b81e3e3932e3.tar.gz
    URL_HASH SHA256=b129c3649de02603aef71d01510a4aa0ae790032d27a88e78f6f4085e5d70737
    DOWNLOAD_EXTRACT_TIMESTAMP TRUE
    SYSTEM)
  FetchContent_MakeAvailable(stb)

  set(OLY_STB_LICENSE ${stb_SOURCE_DIR}/LICENSE)

  # Dear ImGui has no CMakeLists.txt, so this only fetches it. It is for plugins: engine/ never includes it.
  FetchContent_Declare(imgui
    GIT_REPOSITORY https://github.com/ocornut/imgui.git
    GIT_TAG v1.91.9b
    GIT_SHALLOW TRUE
    SYSTEM)
  FetchContent_MakeAvailable(imgui)

  set(OLY_IMGUI_LICENSE ${imgui_SOURCE_DIR}/LICENSE.txt)

  add_library(oly_imgui STATIC
    ${imgui_SOURCE_DIR}/imgui.cpp
    ${imgui_SOURCE_DIR}/imgui_draw.cpp
    ${imgui_SOURCE_DIR}/imgui_tables.cpp
    ${imgui_SOURCE_DIR}/imgui_widgets.cpp
    ${imgui_SOURCE_DIR}/backends/imgui_impl_sdl3.cpp
    ${imgui_SOURCE_DIR}/backends/imgui_impl_sdlgpu3.cpp)
  target_include_directories(oly_imgui SYSTEM PUBLIC $<BUILD_INTERFACE:${imgui_SOURCE_DIR}> $<BUILD_INTERFACE:${imgui_SOURCE_DIR}/backends>)
  target_link_libraries(oly_imgui PUBLIC ${OLY_SDL3_TARGET})
endif()
