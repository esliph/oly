# Plugin conventions are in _oly_add_plugin_target. This file only defines functions, so cmake/tests/plugin_order.cmake
# can include it in script mode.

# oly_schema_tool(<toolVariable> <dependencyVariable>): the oly-schema a custom command runs, and what it depends on.
function(oly_schema_tool toolVariable dependencyVariable)
  if(TARGET oly-schema)
    # A target COMMAND gets CMAKE_CROSSCOMPILING_EMULATOR, so the Windows build runs oly-schema.exe under Wine.
    set(${toolVariable} oly-schema PARENT_SCOPE)
    set(${dependencyVariable} oly-schema PARENT_SCOPE)

    return()
  endif()

  oly_has_engine_file(isPrebuilt SCHEMA_COMMAND)

  if(isPrebuilt)
    oly_engine_file(command SCHEMA_COMMAND)
    oly_engine_file(tool SCHEMA_TOOL)
    set(${toolVariable} "${command}" PARENT_SCOPE)
    set(${dependencyVariable} ${tool} PARENT_SCOPE)

    return()
  endif()

  if(NOT EXISTS ${OLY_SCHEMA_TOOL})
    if(OLY_ENGINE_IS_TOP_LEVEL)
      message(FATAL_ERROR "oly-schema not found at ${OLY_SCHEMA_TOOL}: run './spur schema-tool' (or './spur ts') before configuring a web build")
    endif()

    message(FATAL_ERROR "oly-schema not found at ${OLY_SCHEMA_TOOL}: pass -DOLY_SCHEMA_TOOL=<path to oly-schema>")
  endif()

  set(${toolVariable} ${OLY_SCHEMA_TOOL} PARENT_SCOPE)
  set(${dependencyVariable} ${OLY_SCHEMA_TOOL} PARENT_SCOPE)
endfunction()

# oly_check_plugin_name(<name>): a plugin name is [a-z][a-z0-9_]* and is not game, app or oly, the names the generated code
# gives to the game and to the engine. oly-schema checks the same rule.
function(oly_check_plugin_name name)
  if("${name}" STREQUAL "game" OR "${name}" STREQUAL "app" OR "${name}" STREQUAL "oly")
    message(FATAL_ERROR "plugin name ${name} is reserved: game, app and oly")
  endif()

  if(NOT "${name}" MATCHES "^[a-z][a-z0-9_]*$")
    message(FATAL_ERROR "plugin name ${name} must match [a-z][a-z0-9_]*")
  endif()
endfunction()

# _oly_plugin_schema_dependencies(<outputVariable> <plugins...>): the plugins with a schema among `plugins` and their
# transitive dependencies, dependencies first.
function(_oly_plugin_schema_dependencies outputVariable)
  oly_plugin_order(closure ${ARGN})
  set(withSchema "")

  foreach(plugin IN LISTS closure)
    get_property(schemaFile GLOBAL PROPERTY OLY_PLUGIN_SCHEMA_${plugin})

    if(schemaFile)
      list(APPEND withSchema ${plugin})
    endif()
  endforeach()

  set(${outputVariable} "${withSchema}" PARENT_SCOPE)
endfunction()

# oly_plugin_schema_arguments(<outputVariable> <outputSchemas> <plugins...>): the oly-schema arguments of plugins given in
# install order: --engine-plugin or --plugin <p>=<file> for each plugin with a schema, then --uses <p>=<q,...> for each with
# a schema-bearing transitive dependency. <outputSchemas> lists the files, for DEPENDS.
function(oly_plugin_schema_arguments outputVariable outputSchemas)
  set(pluginArguments "")
  set(usesArguments "")
  set(schemas "")

  foreach(plugin IN LISTS ARGN)
    get_property(schemaFile GLOBAL PROPERTY OLY_PLUGIN_SCHEMA_${plugin})

    if(NOT schemaFile)
      continue()
    endif()

    get_property(isEngine GLOBAL PROPERTY OLY_PLUGIN_ENGINE_${plugin})
    get_property(directDependencies GLOBAL PROPERTY OLY_PLUGIN_DEPENDENCIES_${plugin})
    _oly_plugin_schema_dependencies(used ${directDependencies})

    if(isEngine)
      list(APPEND pluginArguments --engine-plugin ${plugin}=${schemaFile})
    else()
      list(APPEND pluginArguments --plugin ${plugin}=${schemaFile})
    endif()

    list(APPEND schemas ${schemaFile})

    if(used)
      list(JOIN used "," usedList)
      list(APPEND usesArguments --uses ${plugin}=${usedList})
    endif()
  endforeach()

  set(${outputVariable} ${pluginArguments} ${usesArguments} PARENT_SCOPE)
  set(${outputSchemas} ${schemas} PARENT_SCOPE)
endfunction()

# _oly_declare_plugin(NAME <p> TARGET <target> ENGINE <bool> [SCHEMA <file>] [DEPENDENCIES <plugins...>] [INSTALL <header>]
# [LICENSE <file>]): the registry oly_add_game and oly_plugin_order read. _oly_add_plugin_target fills it in a source build, and
# the OlyPlugins.cmake of the package for the plugins it holds.
function(_oly_declare_plugin)
  cmake_parse_arguments(PLUGIN "" "NAME;TARGET;ENGINE;SCHEMA;INSTALL;LICENSE" "DEPENDENCIES" ${ARGN})

  foreach(property TARGET ENGINE SCHEMA INSTALL DEPENDENCIES)
    set_property(GLOBAL PROPERTY OLY_PLUGIN_${property}_${PLUGIN_NAME} "${PLUGIN_${property}}")
  endforeach()

  if(PLUGIN_LICENSE)
    set_property(GLOBAL PROPERTY OLY_PLUGIN_LICENSE_${PLUGIN_NAME} ${PLUGIN_LICENSE})
  endif()
endfunction()

# _oly_add_plugin_target(<isEngine> NAME <p> [SCHEMA <file.oly>] DEPENDS <modules...> [PLUGINS <plugins...>])
# An engine plugin is target oly_<p> (alias oly::<p>), namespace oly::<p>, header include/oly/<p>/plugin.hpp and generated
# oly/<p>/schema.generated.hpp. It has src/*.cpp when it has a plugin.hpp; with neither it is an INTERFACE library. A public
# plugin is target <p>, namespace <p>, include/<p>/plugin.hpp and <p>/schema.generated.hpp; with no src/*.cpp it is an
# INTERFACE library, and with no plugin.hpp it has no install.
function(_oly_add_plugin_target isEngine)
  cmake_parse_arguments(PLUGIN "" "NAME;SCHEMA" "DEPENDS;PLUGINS" ${ARGN})
  set(name ${PLUGIN_NAME})

  oly_check_plugin_name(${name})

  if(isEngine)
    set(target oly_${name})
    set(headerDirectory oly/${name})
    set(schemaFlag --engine-plugin)
  else()
    set(target ${name})
    set(headerDirectory ${name})
    set(schemaFlag --plugin)
  endif()

  file(GLOB pluginSources CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/src/*.cpp)
  set(installInclude "")

  if(EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/include/${headerDirectory}/plugin.hpp)
    set(installInclude ${headerDirectory}/plugin.hpp)
  endif()

  if(pluginSources)
    add_library(${target} STATIC ${pluginSources})
    set(scope PUBLIC)
  elseif(isEngine AND installInclude)
    message(FATAL_ERROR "plugin ${name}: has plugin.hpp but no src/*.cpp; an engine plugin with an install defines oly::${name}::Plugin")
  else()
    add_library(${target} INTERFACE)
    set(scope INTERFACE)
  endif()

  if(isEngine)
    add_library(oly::${name} ALIAS ${target})
  endif()

  target_include_directories(${target} ${scope} $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include> $<INSTALL_INTERFACE:include>)
  target_compile_features(${target} ${scope} cxx_std_23)

  if(pluginSources)
    oly_warnings(${target})
  endif()

  foreach(dependency IN LISTS PLUGIN_DEPENDS)
    target_link_libraries(${target} ${scope} oly::${dependency})
  endforeach()

  foreach(dependency IN LISTS PLUGIN_PLUGINS)
    get_property(dependencyTarget GLOBAL PROPERTY OLY_PLUGIN_TARGET_${dependency})

    if(NOT dependencyTarget)
      message(FATAL_ERROR "plugin ${name}: unknown plugin ${dependency}")
    endif()

    target_link_libraries(${target} ${scope} ${dependencyTarget})
  endforeach()

  set(schemaFile "")

  if(PLUGIN_SCHEMA)
    cmake_path(ABSOLUTE_PATH PLUGIN_SCHEMA BASE_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR} OUTPUT_VARIABLE schemaFile)
    oly_schema_tool(schemaTool schemaToolDependency)
    oly_plugin_order(dependencies ${PLUGIN_PLUGINS})
    oly_plugin_schema_arguments(dependencyArguments dependencySchemas ${dependencies})
    _oly_plugin_schema_dependencies(usedPlugins ${PLUGIN_PLUGINS})
    set(usesArguments "")

    if(usedPlugins)
      list(JOIN usedPlugins "," usedList)
      set(usesArguments --uses ${name}=${usedList})
    endif()

    oly_engine_file(appSchema APP_SCHEMA)
    set(generatedRoot ${CMAKE_CURRENT_BINARY_DIR}/${target}_generated)
    set(generatedHeader ${generatedRoot}/${headerDirectory}/schema.generated.hpp)

    add_custom_command(
      OUTPUT ${generatedHeader}
      COMMAND ${schemaTool} --app ${appSchema} ${dependencyArguments} ${schemaFlag} ${name}=${schemaFile} ${usesArguments} --emit cpp-plugin=${generatedRoot}/${headerDirectory}
      DEPENDS ${schemaFile} ${appSchema} ${dependencySchemas} ${schemaToolDependency}
      COMMENT "Generating the C++ schema of plugin ${name}"
      VERBATIM)

    if(pluginSources)
      target_sources(${target} PRIVATE ${generatedHeader})
    else()
      # An INTERFACE library builds nothing: a target that generates the header, which its consumers wait for.
      add_custom_target(${target}_schema DEPENDS ${generatedHeader})
      add_dependencies(${target} ${target}_schema)
    endif()

    target_include_directories(${target} ${scope} $<BUILD_INTERFACE:${generatedRoot}>)
  endif()

  _oly_declare_plugin(NAME ${name} TARGET ${target} ENGINE ${isEngine} SCHEMA ${schemaFile} DEPENDENCIES ${PLUGIN_PLUGINS} INSTALL ${installInclude})
  oly_register_target(OLY_PLUGINS ${name} ${CMAKE_CURRENT_SOURCE_DIR} ${PLUGIN_DEPENDS} ${PLUGIN_PLUGINS})
endfunction()

# oly_add_engine_plugin(NAME <p> [SCHEMA <file.oly>] DEPENDS <modules...> [PLUGINS <plugins...>])
# A plugin of the engine or of its tests: namespace oly::<p>. With SCHEMA, oly-schema generates its header with
# --engine-plugin, and the .oly is recorded so that oly_add_game merges it into each game that turns the plugin on.
function(oly_add_engine_plugin)
  _oly_add_plugin_target(TRUE ${ARGN})
endfunction()

# oly_add_plugin(NAME <p> [SCHEMA <file.oly>] DEPENDS <modules...> [PLUGINS <plugins...>])
# A plugin of a game or of a third party: namespace <p>, schema emitted with --plugin. It may have no src/ and no
# plugin.hpp: setUpGame installs only a plugin that has a plugin.hpp.
function(oly_add_plugin)
  _oly_add_plugin_target(FALSE ${ARGN})
endfunction()

# Depth-first: the dependencies of `plugin` go into _olyPluginOrder before it. `chain` is the path from the listed
# plugin, which names the cycle when the walk meets a plugin already on it.
function(_oly_plugin_visit plugin chain)
  if(plugin IN_LIST _olyPluginOrder)
    return()
  endif()

  if(plugin IN_LIST chain)
    list(FIND chain ${plugin} cycleStart)
    list(SUBLIST chain ${cycleStart} -1 cycle)
    list(APPEND cycle ${plugin})
    list(JOIN cycle " -> " cycleText)

    message(FATAL_ERROR "plugin cycle: ${cycleText}")
  endif()

  get_property(known GLOBAL PROPERTY OLY_PLUGIN_DEPENDENCIES_${plugin} SET)

  if(NOT known)
    message(FATAL_ERROR "unknown plugin ${plugin}")
  endif()

  get_property(dependencies GLOBAL PROPERTY OLY_PLUGIN_DEPENDENCIES_${plugin})
  set(dependencyChain ${chain} ${plugin})

  foreach(dependency IN LISTS dependencies)
    _oly_plugin_visit(${dependency} "${dependencyChain}")
  endforeach()

  list(APPEND _olyPluginOrder ${plugin})
  set(_olyPluginOrder "${_olyPluginOrder}" PARENT_SCOPE)
endfunction()

# oly_plugin_order(<outputVariable> <plugins...>): the install order of the plugins and their transitive dependencies,
# each once, dependencies first; among independent plugins, the order of the list.
function(oly_plugin_order outputVariable)
  set(_olyPluginOrder "")

  foreach(plugin IN LISTS ARGN)
    _oly_plugin_visit(${plugin} "")
  endforeach()

  set(${outputVariable} "${_olyPluginOrder}" PARENT_SCOPE)
endfunction()

# oly_dimension_plugin(<outputVariable> <dimension>): the essentials plugin of a game's DIMENSION.
function(oly_dimension_plugin outputVariable dimension)
  if(dimension STREQUAL "2d")
    set(${outputVariable} essentials2d PARENT_SCOPE)
  elseif(dimension STREQUAL "3d")
    set(${outputVariable} essentials3d PARENT_SCOPE)
  else()
    message(FATAL_ERROR "${dimension}: DIMENSION is 2d or 3d")
  endif()
endfunction()

# oly_select_plugins(<outputVariable> <distribution> PLUGINS <p...> DEV_PLUGINS <p...>): the install order of the plugins a
# game turns on: PLUGINS, then DEV_PLUGINS, which a distribution leaves out together with the dependencies only they reach.
# Both conflicts are checked in every build, so a game cannot pass a configure here and fail in a distribution.
function(oly_select_plugins outputVariable distribution)
  cmake_parse_arguments(SELECT "" "" "PLUGINS;DEV_PLUGINS" ${ARGN})

  foreach(plugin IN LISTS SELECT_DEV_PLUGINS)
    if(plugin IN_LIST SELECT_PLUGINS)
      message(FATAL_ERROR "development plugin ${plugin} is also in PLUGINS")
    endif()
  endforeach()

  foreach(plugin IN LISTS SELECT_PLUGINS)
    oly_plugin_order(closure ${plugin})
    list(REMOVE_ITEM closure ${plugin})

    foreach(developmentPlugin IN LISTS SELECT_DEV_PLUGINS)
      if(developmentPlugin IN_LIST closure)
        message(FATAL_ERROR "plugin ${plugin} is in PLUGINS and depends on the development plugin ${developmentPlugin}")
      endif()
    endforeach()
  endforeach()

  if(distribution)
    oly_plugin_order(selected ${SELECT_PLUGINS})
  else()
    oly_plugin_order(selected ${SELECT_PLUGINS} ${SELECT_DEV_PLUGINS})
  endif()

  set(${outputVariable} "${selected}" PARENT_SCOPE)
endfunction()
