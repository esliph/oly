add_subdirectory(essentials2d/native)
add_subdirectory(shapes2d/native)
add_subdirectory(essentials3d/native)
add_subdirectory(physics2d/native)
add_subdirectory(camera2d/native)
# The inspector reads floats with std::from_chars, which the libc++ of Emscripten deletes, and it is native only.
if(NOT EMSCRIPTEN)
  add_subdirectory(inspector/native)
endif()

if(OLY_BUILD_NATIVE_HOST)
  add_subdirectory(sdl_renderer/native)
  add_subdirectory(inspector_imgui/native)
endif()
