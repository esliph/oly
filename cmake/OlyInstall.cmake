# The install rules of the engine package (OLY_INSTALL): what tools/release/build_engine_package.sh archives.
include(CMakePackageConfigHelpers)
include(OlyPackageCheck)

set(OLY_INSTALL_SOURCE_DIR ${CMAKE_CURRENT_LIST_DIR})

# oly_install_headers(<folder>): the headers of an include folder, public and generated.
function(oly_install_headers folder)
  install(DIRECTORY ${folder}/ DESTINATION include FILES_MATCHING PATTERN "*.h" PATTERN "*.hpp")
endfunction()

# oly_install_library(<target> <include folder>): exports oly_<name> as oly::<name>, its name in a source build.
function(oly_install_library target includeFolder)
  string(REGEX REPLACE "^oly_" "" exportName ${target})

  set_target_properties(${target} PROPERTIES EXPORT_NAME ${exportName})
  install(TARGETS ${target} EXPORT OlyTargets ARCHIVE DESTINATION lib OBJECTS DESTINATION lib)
  oly_install_headers(${includeFolder})

  get_target_property(binaryDirectory ${target} BINARY_DIR)
  set(generatedFolder ${binaryDirectory}/${target}_generated)
  get_target_property(interfaceFolders ${target} INTERFACE_INCLUDE_DIRECTORIES)

  if("${interfaceFolders}" MATCHES "${target}_generated")
    oly_install_headers(${generatedFolder})
  endif()
endfunction()

# _oly_install_registered(<outputVariable> <property> <directory pattern>): the targets of OLY_MODULES or OLY_PLUGINS under the
# folders that match, whose names go to <outputVariable>, so the package holds no build tool, no fixture and no game.
function(_oly_install_registered outputVariable property directoryPattern)
  get_property(entries GLOBAL PROPERTY ${property})
  set(installed "")

  foreach(entry IN LISTS entries)
    string(REPLACE "|" ";" fields "${entry}")
    list(GET fields 0 name)
    list(GET fields 1 directory)

    if(directory MATCHES "${directoryPattern}")
      oly_install_library(oly_${name} ${PROJECT_SOURCE_DIR}/${directory}/include)
      list(APPEND installed ${name})
    endif()
  endforeach()

  set(${outputVariable} "${installed}" PARENT_SCOPE)
endfunction()

# _oly_plugin_registry(<outputVariable> <plugins...>): one _oly_declare_plugin call per plugin, for OlyPlugins.cmake. A path is
# relative to the prefix, which the file names as ${olyPrefix}.
function(_oly_plugin_registry outputVariable)
  set(content "")

  foreach(plugin IN LISTS ARGN)
    foreach(property SCHEMA DEPENDENCIES INSTALL LICENSE)
      get_property(${property} GLOBAL PROPERTY OLY_PLUGIN_${property}_${plugin})
    endforeach()

    string(APPEND content "_oly_declare_plugin(NAME ${plugin} TARGET oly::${plugin} ENGINE TRUE")

    if(SCHEMA)
      install(FILES ${SCHEMA} DESTINATION share/oly/schema RENAME ${plugin}.oly)
      string(APPEND content " SCHEMA \"\${olyPrefix}/share/oly/schema/${plugin}.oly\"")
    endif()

    if(DEPENDENCIES)
      list(JOIN DEPENDENCIES " " dependencyList)
      string(APPEND content " DEPENDENCIES ${dependencyList}")
    endif()

    if(INSTALL)
      string(APPEND content " INSTALL ${INSTALL}")
    endif()

    if(LICENSE)
      install(FILES ${LICENSE} DESTINATION share/oly/licenses RENAME ${plugin}.txt)
      string(APPEND content " LICENSE \"\${olyPrefix}/share/oly/licenses/${plugin}.txt\"")
    endif()

    string(APPEND content ")\n")
  endforeach()

  set(${outputVariable} "${content}" PARENT_SCOPE)
endfunction()

function(_oly_install_share)
  foreach(key APP_SCHEMA LICENSE TOOLCHAIN SDL3_LICENSE)
    oly_engine_file(${key} ${key})
  endforeach()

  install(FILES ${APP_SCHEMA} DESTINATION share/oly/schema RENAME app.oly)
  install(FILES ${TOOLCHAIN} DESTINATION share/oly RENAME toolchain.env)
  install(FILES ${LICENSE} DESTINATION share/oly/licenses RENAME oly.txt)
  install(FILES ${SDL3_LICENSE} DESTINATION share/oly/licenses RENAME sdl3.txt)
endfunction()

# oly_install_package(<platform>): every install rule of the package. Call it after the modules and the plugins exist.
function(oly_install_package platform)
  _oly_install_registered(modules OLY_MODULES "^engine/(runtime|environments/native)/")
  _oly_install_registered(OLY_PACKAGE_PLUGINS OLY_PLUGINS "^plugins/")

  set_target_properties(oly_imgui PROPERTIES EXPORT_NAME imgui_backend)
  install(TARGETS oly_imgui EXPORT OlyTargets ARCHIVE DESTINATION lib)
  install(TARGETS oly-schema RUNTIME DESTINATION bin)
  _oly_install_share()

  set(packageFolder lib/cmake/Oly)
  set(generated ${CMAKE_CURRENT_BINARY_DIR}/oly_package)
  set(OLY_PACKAGE_PLATFORM ${platform})

  oly_probe_compiler(builder)
  oly_macro(OLY_PACKAGE_GLIBCXX_RELEASE "${builder_MACROS}" _GLIBCXX_RELEASE)

  oly_engine_file(toolchainFile TOOLCHAIN)
  oly_read_toolchain(${toolchainFile})

  set(OLY_PACKAGE_FUNCTIONS EngineFiles Environment BuildInfo Warnings Module Plugin Package Game Toolchain)
  set(OLY_PACKAGE_TARGETS ${modules} ${OLY_PACKAGE_PLUGINS} imgui_backend)
  list(TRANSFORM OLY_PACKAGE_TARGETS PREPEND oly::)
  list(JOIN OLY_PACKAGE_TARGETS " " OLY_PACKAGE_TARGETS)

  _oly_plugin_registry(registry ${OLY_PACKAGE_PLUGINS})
  file(WRITE ${generated}/OlyPlugins.cmake "${registry}")

  configure_package_config_file(${OLY_INSTALL_SOURCE_DIR}/OlyConfig.cmake.in ${generated}/OlyConfig.cmake
    INSTALL_DESTINATION ${packageFolder} NO_CHECK_REQUIRED_COMPONENTS_MACRO)
  write_basic_package_version_file(${generated}/OlyConfigVersion.cmake VERSION ${PROJECT_VERSION} COMPATIBILITY SameMinorVersion)

  install(EXPORT OlyTargets NAMESPACE oly:: DESTINATION ${packageFolder})
  install(FILES
    ${generated}/OlyConfig.cmake
    ${generated}/OlyConfigVersion.cmake
    ${generated}/OlyPlugins.cmake
    ${OLY_INSTALL_SOURCE_DIR}/OlyPackageCheck.cmake
    DESTINATION ${packageFolder})

  foreach(functions IN LISTS OLY_PACKAGE_FUNCTIONS)
    install(FILES ${OLY_INSTALL_SOURCE_DIR}/Oly${functions}.cmake DESTINATION ${packageFolder})
  endforeach()

  install(DIRECTORY ${OLY_INSTALL_SOURCE_DIR}/licenses ${OLY_INSTALL_SOURCE_DIR}/package DESTINATION ${packageFolder})
endfunction()
