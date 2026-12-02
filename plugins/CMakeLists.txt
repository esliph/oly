add_subdirectory(essentials2d/native)
add_subdirectory(essentials3d/native)
add_subdirectory(physics2d/native)
add_subdirectory(camera2d/native)
add_subdirectory(inspector/native)

if(OLY_BUILD_NATIVE_HOST)
  add_subdirectory(inspector_imgui/native)
endif()
