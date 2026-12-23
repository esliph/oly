# Runs COMMAND (a ; list), requires exit 0 and checks the JSON in OUT: flushes[].phase is the phase order of a game with
# essentials2d and physics2d, physics2d.integrate runs in Physics, moveCamera in Update, advanceWaves in UpdateBefore, fireRailgun and expireSlugs in UpdateAfter after moveProjectiles, and fireTurrets and moveProjectiles run in UpdateAfter, after the physics.
execute_process(
  COMMAND ${COMMAND}
  RESULT_VARIABLE exitCode
  ERROR_VARIABLE errorText
  OUTPUT_QUIET)

if(NOT exitCode EQUAL 0)
  message(FATAL_ERROR "expected exit code 0, got ${exitCode}; stderr: ${errorText}")
endif()

file(READ ${OUT} json)
set(expectedPhases oly::app::RebuildDerived oly::app::UpdateBefore oly::app::Update oly::physics2d::Physics oly::essentials2d::Propagation oly::physics2d::Collision oly::app::UpdateAfter oly::camera2d::Framing oly::app::ExtractBefore oly::app::Extract oly::render2d::CollectAtlases oly::camera2d::LateView oly::app::Render)
list(LENGTH expectedPhases expectedCount)
string(JSON flushCount LENGTH "${json}" flushes)

if(NOT flushCount EQUAL expectedCount)
  message(FATAL_ERROR "expected ${expectedCount} flushes, got ${flushCount}")
endif()

set(actualPhases "")
math(EXPR lastFlush "${flushCount} - 1")

foreach(slot RANGE ${lastFlush})
  string(JSON phase GET "${json}" flushes ${slot} phase)
  list(APPEND actualPhases ${phase})
endforeach()

if(NOT actualPhases STREQUAL expectedPhases)
  message(FATAL_ERROR "phases are ${actualPhases}, expected ${expectedPhases}")
endif()

string(JSON systemCount LENGTH "${json}" systems)
math(EXPR lastSystem "${systemCount} - 1")
set(combatSystemsSeen 0)
set(integrationSeen 0)
set(cameraSeen 0)
set(wavesSeen 0)
set(railgunSystemsSeen 0)
set(moveProjectilesSlot -1)
set(firstRailgunSlot -1)

foreach(slot RANGE ${lastSystem})
  string(JSON name GET "${json}" systems ${slot} name)
  string(JSON phase GET "${json}" systems ${slot} phase)

  if((name STREQUAL "fireTurrets" OR name STREQUAL "moveProjectiles") AND NOT phase STREQUAL "oly::app::UpdateAfter")
    message(FATAL_ERROR "${name} runs in ${phase}, expected oly::app::UpdateAfter")
  endif()

  if((name STREQUAL "fireRailgun" OR name STREQUAL "expireSlugs") AND NOT phase STREQUAL "oly::app::UpdateAfter")
    message(FATAL_ERROR "${name} runs in ${phase}, expected oly::app::UpdateAfter")
  endif()

  if(name STREQUAL "fireRailgun" OR name STREQUAL "expireSlugs")
    math(EXPR railgunSystemsSeen "${railgunSystemsSeen} + 1")

    if(firstRailgunSlot EQUAL -1)
      set(firstRailgunSlot ${slot})
    endif()
  endif()

  if(name STREQUAL "moveProjectiles")
    set(moveProjectilesSlot ${slot})
  endif()

  if(name STREQUAL "advanceWaves")
    if(NOT phase STREQUAL "oly::app::UpdateBefore")
      message(FATAL_ERROR "advanceWaves runs in ${phase}, expected oly::app::UpdateBefore")
    endif()

    math(EXPR wavesSeen "${wavesSeen} + 1")
  endif()

  if(name STREQUAL "moveCamera")
    if(NOT phase STREQUAL "oly::app::Update")
      message(FATAL_ERROR "moveCamera runs in ${phase}, expected oly::app::Update")
    endif()

    math(EXPR cameraSeen "${cameraSeen} + 1")
  endif()

  if(name STREQUAL "physics2d.integrate")
    if(NOT phase STREQUAL "oly::physics2d::Physics")
      message(FATAL_ERROR "physics2d.integrate runs in ${phase}, expected oly::physics2d::Physics")
    endif()

    math(EXPR integrationSeen "${integrationSeen} + 1")
  endif()

  if(name STREQUAL "fireTurrets" OR name STREQUAL "moveProjectiles")
    math(EXPR combatSystemsSeen "${combatSystemsSeen} + 1")
  endif()
endforeach()

if(NOT combatSystemsSeen EQUAL 2)
  message(FATAL_ERROR "expected fireTurrets and moveProjectiles in systems, saw ${combatSystemsSeen} of them")
endif()

if(NOT railgunSystemsSeen EQUAL 2)
  message(FATAL_ERROR "expected fireRailgun and expireSlugs in systems, saw ${railgunSystemsSeen} of them")
endif()

if(NOT moveProjectilesSlot LESS ${firstRailgunSlot})
  message(FATAL_ERROR "moveProjectiles is at slot ${moveProjectilesSlot}, expected before the railgun systems (first at ${firstRailgunSlot})")
endif()

if(NOT wavesSeen EQUAL 1)
  message(FATAL_ERROR "expected advanceWaves once in systems, saw ${wavesSeen}")
endif()

if(NOT cameraSeen EQUAL 1)
  message(FATAL_ERROR "expected moveCamera once in systems, saw ${cameraSeen}")
endif()

if(NOT integrationSeen EQUAL 1)
  message(FATAL_ERROR "expected physics2d.integrate once in systems, saw ${integrationSeen}")
endif()
