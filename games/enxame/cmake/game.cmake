oly_environment(enxameEnvironment)

file(GLOB coreSources CONFIGURE_DEPENDS core/*.cpp)

add_library(enxame_core STATIC ${coreSources})
# The core names S7's frozen constants, and those include the workload types of the native sources.
target_include_directories(enxame_core PUBLIC core native native/workloads)
target_link_libraries(enxame_core PUBLIC oly::ecs)
oly_warnings(enxame_core)

add_subdirectory(plugins/waves)
add_subdirectory(plugins/railgun)

# S5's frozen run: 2 000 enemies over 10 000 steps. The web build checks the same value (Row 3 of docs/reference/benchmarks/enxame/README.md).
set(enxameS5Hash 0x21c16d888746fd84)

if(enxameEnvironment STREQUAL "web")
  # The asset loaders read the atlas with SDL's BMP loader, which the web build does not link: its S7 takes the naive store.
  file(GLOB simulationSources CONFIGURE_DEPENDS native/*.cpp web/*.cpp)
  list(REMOVE_ITEM simulationSources ${CMAKE_CURRENT_SOURCE_DIR}/native/assets.cpp)

  oly_add_game(enxame_s5
    ENVIRONMENT web
    DIMENSION 2d
    SCHEMA ${CMAKE_CURRENT_SOURCE_DIR}/enxame.oly
    SOURCES ${simulationSources}
    DEPENDS ecs assets app input capi
    PLUGINS physics2d camera2d waves railgun
    DEV_PLUGINS profiler)
  target_include_directories(enxame_s5 PRIVATE native native/workloads)
  target_compile_definitions(enxame_s5 PRIVATE ENXAME_HAS_ASSET_LOADERS=0)
  target_link_libraries(enxame_s5 PRIVATE enxame_core)
  # The run reads its arguments and writes its JSON on the real file system, and its exit code reaches Node.
  # oly_add_game exports only _malloc and _free, so without _main the module never calls main.
  target_link_options(enxame_s5 PRIVATE -sNODERAWFS=1 -sEXIT_RUNTIME=1 -sEXPORTED_FUNCTIONS=_main,_malloc,_free)

  set(webModule ${CMAKE_BINARY_DIR}/games/enxame_s5.mjs)
  set(webRun ${OLY_NODE};${CMAKE_CURRENT_SOURCE_DIR}/web/run.mjs;${webModule})
  set(out ${CMAKE_CURRENT_BINARY_DIR}/hash_web_S5.json)

  add_test(NAME enxame.web.hash.S5
    COMMAND ${CMAKE_COMMAND} "-DCOMMAND=${webRun};--headless;--scenario;S5;--size;2000;--steps;10000;--threads;1;--commit;test;--out;${out}" -DOUT=${out} -DSCENARIO=S5 -DHASH=${enxameS5Hash}
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/check_hash.cmake)

  add_test(NAME enxame.web.usage.missing_out
    COMMAND ${CMAKE_COMMAND} "-DCOMMAND=${webRun};--headless;--scenario;S5;--size;2000;--commit;test" -DEXIT_CODE=64 "-DTEXT=needs --out"
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/expect_exit.cmake)
else()
  file(GLOB gameSources CONFIGURE_DEPENDS native/*.cpp desktop/*.cpp)

  oly_add_game(enxame
    ENVIRONMENT native
    DIMENSION 2d
    SCHEMA ${CMAKE_CURRENT_SOURCE_DIR}/enxame.oly
    SOURCES ${gameSources}
    DEPENDS ecs assets app input native_host
    PLUGINS physics2d camera2d waves railgun render2d
    DEV_PLUGINS inspector_imgui profiler)
  target_include_directories(enxame PRIVATE native native/workloads desktop)
  target_link_libraries(enxame PRIVATE enxame_core)
  target_compile_definitions(enxame PRIVATE ENXAME_HAS_ASSET_LOADERS=1)

  # S7 and the game read these files from <executable folder>/assets. The stamp depends on the binary, which holds the writer and everything the terrain draws from (random.hpp, S1's obstacle rate).
  set(enxameAssetDirectory $<TARGET_FILE_DIR:enxame>/assets)

  add_custom_command(
    OUTPUT ${CMAKE_CURRENT_BINARY_DIR}/assets.stamp
    COMMAND enxame --write-assets ${enxameAssetDirectory}
    COMMAND ${CMAKE_COMMAND} -E touch ${CMAKE_CURRENT_BINARY_DIR}/assets.stamp
    DEPENDS enxame
    COMMENT "Writing the asset files of the Enxame")
  add_custom_target(enxame_assets ALL DEPENDS ${CMAKE_CURRENT_BINARY_DIR}/assets.stamp)
  add_dependencies(enxame_assets enxame)
  oly_game_assets(enxame DIRECTORY ${enxameAssetDirectory} DEPENDS enxame_assets)

  # The asset tests need the game's schema header and the libraries it names, so they borrow the game's include folders and
  # libraries, and build after it.
  get_target_property(enxameIncludeDirectories enxame INCLUDE_DIRECTORIES)
  get_target_property(enxameLibraries enxame LINK_LIBRARIES)

  add_executable(enxame_unit tests/unit.cpp native/assets.cpp native/asset_writer.cpp native/streaming.cpp native/draw_snapshot.cpp desktop/frame_samples.cpp desktop/terrain_chunks.cpp desktop/window_sprites.cpp)
  target_include_directories(enxame_unit PRIVATE ${enxameIncludeDirectories})
  target_link_libraries(enxame_unit PRIVATE ${enxameLibraries})
  target_compile_definitions(enxame_unit PRIVATE ENXAME_HAS_ASSET_LOADERS=1)
  add_dependencies(enxame_unit enxame)
  oly_warnings(enxame_unit)

  add_test(NAME enxame.unit COMMAND enxame_unit)

  add_executable(enxame_railgun tests/railgun.cpp)
  target_link_libraries(enxame_railgun PRIVATE railgun)
  oly_warnings(enxame_railgun)

  add_test(NAME enxame.railgun COMMAND enxame_railgun)

  # The window draws on render2d's device, and Vulkan does not run under Wine. Leak detection is off for the reason given in
  # render2d's tests.
  if(NOT CMAKE_CROSSCOMPILING)
    add_test(NAME enxame.headless COMMAND enxame --frames 120)
    set_tests_properties(enxame.headless PROPERTIES ENVIRONMENT "SDL_VIDEO_DRIVER=offscreen;ASAN_OPTIONS=detect_leaks=0")
  endif()

  # enxame_expect_exit(<name> <exit code> <stderr text> <arguments...>)
  # The argument @OUT@ becomes a per-test file path that must not exist after the run.
  function(enxame_expect_exit name exitCode text)
    set(out ${CMAKE_CURRENT_BINARY_DIR}/usage_${name}.json)
    set(commandArguments ${ARGN})
    list(TRANSFORM commandArguments REPLACE "^@OUT@$" "${out}")

    set(checkOut "")

    if(NOT "${commandArguments}" STREQUAL "${ARGN}")
      set(checkOut "-DOUT=${out}")
    endif()

    add_test(NAME enxame.usage.${name}
      COMMAND ${CMAKE_COMMAND} "-DCOMMAND=$<TARGET_FILE:enxame>;${commandArguments}" -DEXIT_CODE=${exitCode} "-DTEXT=${text}" ${checkOut}
              -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/expect_exit.cmake)
  endfunction()

  enxame_expect_exit(size_not_frozen 64 "is not one of S1's" --headless --scenario S1 --size 7 --commit test --out @OUT@)
  enxame_expect_exit(missing_out 64 "needs --out" --headless --scenario S1 --size 1000 --commit test)
  enxame_expect_exit(missing_commit 64 "needs --commit" --headless --scenario S1 --size 1000 --out @OUT@)
  enxame_expect_exit(unknown_scenario 64 "unknown scenario S9" --headless --scenario S9 --size 1 --commit test --out @OUT@)
  enxame_expect_exit(bad_commit 64 "--commit must match" --headless --scenario S1 --size 1000 --commit a/b --out @OUT@)
  enxame_expect_exit(save_needs_save_at 64 "--save needs --save-at" --headless --scenario S1 --size 1000 --save a.bin --commit test --out @OUT@)
  enxame_expect_exit(restore_with_save_at 64 "--restore and --save-at exclude each other" --headless --scenario S1 --size 1000 --restore a.bin --save-at 5 --commit test --out @OUT@)
  enxame_expect_exit(restore_missing_file 1 "cannot read" --headless --scenario S1 --size 1000 --restore missing/save.bin --commit test --out @OUT@)
  enxame_expect_exit(frame_report_needs_window 64 "--frame-report is for the window" --headless --scenario S1 --size 1000 --frame-report a.json --commit test --out @OUT@)
  enxame_expect_exit(size_not_frozen_s7 64 "is not one of S7's" --headless --scenario S7 --size 1 --commit test --out @OUT@)
  enxame_expect_exit(unwritable_out 1 "cannot write" --headless --scenario S1 --size 1000 --steps 3 --commit test --out missing/folder/x.json)
  enxame_expect_exit(zero_steps 64 "--steps must be at least 1" --headless --scenario S1 --size 1000 --steps 0 --commit test --out @OUT@)
  enxame_expect_exit(full_disk 1 "cannot write /dev/full" --headless --scenario S1 --size 1000 --steps 3 --commit test --out /dev/full)
  enxame_expect_exit(bad_threads 64 "--threads must be" --headless --scenario S1 --size 1000 --threads x --commit test --out @OUT@)
  enxame_expect_exit(archetype_idle 64 "--archetype-idle must be a number" --headless --scenario S1 --size 1000 --archetype-idle x --commit test --out @OUT@)
  enxame_expect_exit(hash_trace_needs_a_file 64 "--hash-trace needs a file" --headless --scenario S5 --size 2000 --commit test --out @OUT@ --hash-trace)
  enxame_expect_exit(unwritable_trace 1 "cannot write missing/folder/trace.txt" --headless --scenario S1 --size 1000 --steps 3 --commit test --out @OUT@ --hash-trace missing/folder/trace.txt)
  enxame_expect_exit(full_disk_trace 1 "cannot write /dev/full" --headless --scenario S1 --size 1000 --steps 3 --commit test --out /dev/null --hash-trace /dev/full)
  enxame_expect_exit(hash_trace_refused_for_s4 64 "--hash-trace is not supported for S4" --headless --scenario S4 --size 1000 --commit test --out @OUT@ --hash-trace s4_trace.txt)
  enxame_expect_exit(trace_needs_a_file 64 "--trace needs a file" --headless --scenario S1 --size 1000 --commit test --out @OUT@ --trace)
  enxame_expect_exit(trace_needs_timing 64 "--trace needs timing on" --headless --scenario S1 --size 1000 --timing off --commit test --out @OUT@ --trace t.json)
  enxame_expect_exit(trace_needs_headless 64 "--trace is for --headless" --scenario S1 --size 1000 --trace t.json)
  enxame_expect_exit(trace_refused_for_s4 64 "--trace is not supported for S4" --headless --scenario S4 --size 1000 --commit test --out @OUT@ --trace s4_profile.json)
  enxame_expect_exit(unwritable_profile_trace 1 "cannot write missing/folder/trace.json" --headless --scenario S1 --size 1000 --steps 3 --commit test --out @OUT@ --trace missing/folder/trace.json)

  # The trace goes to <file>.tmp first, and that name is a link to /dev/full: the write fails, and neither the trace nor the temporary file may stay.
  set(fullDiskTrace ${CMAKE_CURRENT_BINARY_DIR}/usage_trace_full_disk.json)

  add_test(NAME enxame.usage.trace_full_disk
    COMMAND ${CMAKE_COMMAND} "-DCOMMAND=$<TARGET_FILE:enxame>;--headless;--scenario;S1;--size;1000;--steps;3;--commit;test;--out;/dev/null;--trace;${fullDiskTrace}"
            -DEXIT_CODE=1 "-DTEXT=cannot write ${fullDiskTrace}" -DOUT=${fullDiskTrace} -DFULL_DISK_AT=${fullDiskTrace}.tmp
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/expect_exit.cmake)

  # enxame_check_run(<name> <scenario> <timing on|off> <arguments...>)
  function(enxame_check_run name scenario timing)
    set(out ${CMAKE_CURRENT_BINARY_DIR}/run_${name}.json)

    add_test(NAME enxame.run.${name}
      COMMAND ${CMAKE_COMMAND} "-DCOMMAND=$<TARGET_FILE:enxame>;${ARGN};--out;${out}" -DOUT=${out} -DSCENARIO=${scenario} -DTIMING=${timing}
              -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/check_run.cmake)
  endfunction()

  enxame_check_run(S1 S1 on --headless --scenario S1 --size 1000 --steps 5 --commit test)
  enxame_check_run(S1_untimed S1 off --headless --scenario S1 --size 1000 --steps 5 --commit test --timing off)
  enxame_check_run(S5 S5 on --headless --scenario S5 --size 2000 --steps 5 --commit test)
  enxame_check_run(S2 S2 on --headless --scenario S2 --size 50000 --steps 5 --commit test)
  enxame_check_run(S3 S3 on --headless --scenario S3 --size 10000 --steps 5 --commit test)
  enxame_check_run(S6 S6 on --headless --scenario S6 --size 1000 --steps 5 --commit test)
  enxame_check_run(S8 S8 on --headless --scenario S8 --size 2000 --steps 120 --commit test)
  enxame_check_run(S8w S8w on --headless --scenario S8w --size 2000 --steps 120 --commit test)
  enxame_check_run(S7 S7 on --headless --scenario S7 --size 10000 --steps 120 --commit test)
  enxame_check_run(S4 S4 on --headless --scenario S4 --size 1000 --commit test)

  # enxame_check_hash(<name> <scenario> <hash> <arguments...>), the test enxame.hash.<name>
  function(enxame_check_hash name scenario hash)
    set(out ${CMAKE_CURRENT_BINARY_DIR}/hash_${name}.json)

    add_test(NAME enxame.hash.${name}
      COMMAND ${CMAKE_COMMAND} "-DCOMMAND=$<TARGET_FILE:enxame>;${ARGN};--out;${out}" -DOUT=${out} -DSCENARIO=${scenario} -DHASH=${hash}
              -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/check_hash.cmake)
  endfunction()

  # enxame_check_laps(<name> <assets|naive> <arguments...>): the run measured that chunk source, and the live chunk count after
  # the first and the second streaming lap are equal.
  function(enxame_check_laps name chunkSource)
    set(out ${CMAKE_CURRENT_BINARY_DIR}/laps_${name}.json)

    add_test(NAME enxame.streaming.${name}
      COMMAND ${CMAKE_COMMAND} "-DCOMMAND=$<TARGET_FILE:enxame>;${ARGN};--out;${out}" -DOUT=${out} -DCHUNK_SOURCE=${chunkSource} -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/check_laps.cmake)
  endfunction()

  enxame_check_laps(S7_3072 assets --headless --scenario S7 --size 10000 --steps 3072 --commit test)
  enxame_check_laps(S7_full assets --headless --scenario S7 --size 10000 --commit test)
  enxame_check_laps(S7_naive_full naive --headless --scenario S7 --size 10000 --naive-chunks --commit test)

  enxame_check_hash(S1 S1 0xa32813f53bc7a507 --headless --scenario S1 --size 1000 --steps 120 --threads 1 --commit test)
  enxame_check_hash(S2 S2 0xf66e1e60dd9ed320 --headless --scenario S2 --size 50000 --steps 120 --threads 1 --commit test)
  enxame_check_hash(S3 S3 0xfad7c3a7f5579772 --headless --scenario S3 --size 10000 --steps 120 --threads 1 --commit test)
  enxame_check_hash(S6 S6 0x33f8f95eae13d5e5 --headless --scenario S6 --size 1000 --steps 120 --threads 1 --commit test)
  enxame_check_hash(S1_threads8 S1 0xa32813f53bc7a507 --headless --scenario S1 --size 1000 --steps 120 --threads 8 --commit test)
  enxame_check_hash(S1_threads16 S1 0xa32813f53bc7a507 --headless --scenario S1 --size 1000 --steps 120 --threads 16 --commit test)
  enxame_check_hash(S2_threads8 S2 0xf66e1e60dd9ed320 --headless --scenario S2 --size 50000 --steps 120 --threads 8 --commit test)
  enxame_check_hash(S2_threads16 S2 0xf66e1e60dd9ed320 --headless --scenario S2 --size 50000 --steps 120 --threads 16 --commit test)
  enxame_check_hash(S3_threads8 S3 0xfad7c3a7f5579772 --headless --scenario S3 --size 10000 --steps 120 --threads 8 --commit test)
  enxame_check_hash(S3_threads16 S3 0xfad7c3a7f5579772 --headless --scenario S3 --size 10000 --steps 120 --threads 16 --commit test)
  enxame_check_hash(S6_threads8 S6 0x33f8f95eae13d5e5 --headless --scenario S6 --size 1000 --steps 120 --threads 8 --commit test)
  enxame_check_hash(S6_threads16 S6 0x33f8f95eae13d5e5 --headless --scenario S6 --size 1000 --steps 120 --threads 16 --commit test)
  enxame_check_hash(S8 S8 0xcbf29ce484222325 --headless --scenario S8 --size 2000 --steps 120 --threads 1 --commit test)
  # 100 steps, not 120: at step 120 the wave is cleared and the world is empty.
  enxame_check_hash(S8w S8w 0x8add7feb85392009 --headless --scenario S8w --size 2000 --steps 100 --threads 1 --commit test)
  enxame_check_hash(S8w_threads8 S8w 0x8add7feb85392009 --headless --scenario S8w --size 2000 --steps 100 --threads 8 --commit test)
  # S7's hash is the same through the asset server and the naive store: the chunks never touch the World.
  enxame_check_hash(S7 S7 0xf4ab584491db9b32 --headless --scenario S7 --size 10000 --steps 120 --threads 1 --commit test)
  enxame_check_hash(S7_threads8 S7 0xf4ab584491db9b32 --headless --scenario S7 --size 10000 --steps 120 --threads 8 --commit test)
  enxame_check_hash(S7_naive S7 0xf4ab584491db9b32 --headless --scenario S7 --size 10000 --steps 120 --threads 1 --naive-chunks --commit test)
  # 1700 steps cross the switch from the resident to the streaming segment at step 1536.
  enxame_check_hash(S7_streaming S7 0x9c12fb1aec1a9e28 --headless --scenario S7 --size 10000 --steps 1700 --threads 1 --commit test)
  enxame_check_hash(S7_streaming_threads8 S7 0x9c12fb1aec1a9e28 --headless --scenario S7 --size 10000 --steps 1700 --threads 8 --commit test)
  enxame_check_hash(S7_streaming_naive S7 0x9c12fb1aec1a9e28 --headless --scenario S7 --size 10000 --steps 1700 --threads 1 --naive-chunks --commit test)
  enxame_check_hash(S5 S5 ${enxameS5Hash} --headless --scenario S5 --size 2000 --steps 10000 --threads 1 --commit test)
  enxame_check_hash(S5_threads8 S5 ${enxameS5Hash} --headless --scenario S5 --size 2000 --steps 10000 --threads 8 --commit test)
  # The pipeline never changes a replay: the same hash with the steps on the simulation thread, and with the CPU render workload.
  enxame_check_hash(S5_pipelined S5 ${enxameS5Hash} --headless --scenario S5 --size 2000 --steps 10000 --threads 1 --pipelined --commit test)
  enxame_check_hash(S5_pipelined_threads8 S5 ${enxameS5Hash} --headless --scenario S5 --size 2000 --steps 10000 --threads 8 --pipelined --commit test)
  enxame_check_hash(S1_pipelined S1 0xa32813f53bc7a507 --headless --scenario S1 --size 1000 --steps 120 --threads 1 --render-workload --pipelined --commit test)
  enxame_check_hash(S1_pipelined_threads8 S1 0xa32813f53bc7a507 --headless --scenario S1 --size 1000 --steps 120 --threads 8 --render-workload --pipelined --commit test)
  # The profiler only reads the records of the engine: the hash with a trace is the hash without it.
  enxame_check_hash(S1_traced S1 0xa32813f53bc7a507 --headless --scenario S1 --size 1000 --steps 120 --threads 8 --pipelined --trace ${CMAKE_CURRENT_BINARY_DIR}/hash_S1_traced.trace.json --commit test)

  add_test(NAME enxame.trace.S1
    COMMAND ${CMAKE_COMMAND} "-DCOMMAND=$<TARGET_FILE:enxame>;--headless;--scenario;S1;--size;1000;--steps;5;--threads;8;--pipelined;--commit;test;--out;${CMAKE_CURRENT_BINARY_DIR}/trace_S1.json;--trace;${CMAKE_CURRENT_BINARY_DIR}/trace_S1.trace.json"
            -DOUT=${CMAKE_CURRENT_BINARY_DIR}/trace_S1.json -DTRACE=${CMAKE_CURRENT_BINARY_DIR}/trace_S1.trace.json
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/check_trace.cmake)

  # enxame_check_waves(<name> <arguments...>): the waves of S8 at the size and steps below are those the phase 2 code recorded.
  function(enxame_check_waves name)
    set(out ${CMAKE_CURRENT_BINARY_DIR}/waves_${name}.json)

    add_test(NAME enxame.waves.${name}
      COMMAND ${CMAKE_COMMAND} "-DCOMMAND=$<TARGET_FILE:enxame>;${ARGN};--out;${out}" -DOUT=${out} -DARCHETYPES=257 -DLIVE_ENTITIES=0 -DCOLUMN_BYTES=589824 -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/check_waves.cmake)
  endfunction()

  enxame_check_waves(S8_threads1 --headless --scenario S8 --size 2000 --steps 120 --threads 1 --commit test)
  enxame_check_waves(S8_threads8 --headless --scenario S8 --size 2000 --steps 120 --threads 8 --commit test)

  # enxame_check_wave_growth(<name> <bounded|growing> <arguments...>): 20 waves of S8w, row 14 of the roadmap.
  function(enxame_check_wave_growth name expect)
    set(out ${CMAKE_CURRENT_BINARY_DIR}/waves_${name}.json)

    add_test(NAME enxame.waves.${name}
      COMMAND ${CMAKE_COMMAND} "-DCOMMAND=$<TARGET_FILE:enxame>;${ARGN};--out;${out}" -DOUT=${out} -DEXPECT=${expect} -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/check_wave_growth.cmake)
  endfunction()

  enxame_check_wave_growth(S8w_bounded bounded --headless --scenario S8w --size 2000 --steps 1200 --commit test)
  enxame_check_wave_growth(S8w_growing growing --headless --scenario S8w --size 2000 --steps 1200 --archetype-idle 0 --commit test)

  add_test(NAME enxame.hash_trace
    COMMAND ${CMAKE_COMMAND} "-DCOMMAND=$<TARGET_FILE:enxame>;--headless;--scenario;S5;--size;2000;--steps;300;--threads;1;--commit;test"
            -DTRACE=${CMAKE_CURRENT_BINARY_DIR}/trace_threads1.txt -DOUT=${CMAKE_CURRENT_BINARY_DIR}/trace_threads1.json -DSTEPS=300
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/check_hash_trace.cmake)

  add_test(NAME enxame.hash_trace_threads8
    COMMAND ${CMAKE_COMMAND} "-DCOMMAND=$<TARGET_FILE:enxame>;--headless;--scenario;S5;--size;2000;--steps;300;--threads;8;--commit;test"
            -DTRACE=${CMAKE_CURRENT_BINARY_DIR}/trace_threads8.txt -DOUT=${CMAKE_CURRENT_BINARY_DIR}/trace_threads8.json -DSTEPS=300
            -DREFERENCE=${CMAKE_CURRENT_BINARY_DIR}/trace_threads1.txt
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/check_hash_trace.cmake)

  add_test(NAME enxame.hash_trace_pipelined
    COMMAND ${CMAKE_COMMAND} "-DCOMMAND=$<TARGET_FILE:enxame>;--headless;--scenario;S5;--size;2000;--steps;300;--threads;8;--pipelined;--commit;test"
            -DTRACE=${CMAKE_CURRENT_BINARY_DIR}/trace_pipelined.txt -DOUT=${CMAKE_CURRENT_BINARY_DIR}/trace_pipelined.json -DSTEPS=300
            -DREFERENCE=${CMAKE_CURRENT_BINARY_DIR}/trace_threads1.txt
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/check_hash_trace.cmake)

  # The 1-thread run writes the reference the 8-thread and the pipelined runs compare with, also when only one of them is selected.
  set_tests_properties(enxame.hash_trace PROPERTIES FIXTURES_SETUP enxameTraceReference)
  set_tests_properties(enxame.hash_trace_threads8 enxame.hash_trace_pipelined PROPERTIES FIXTURES_REQUIRED enxameTraceReference)

  add_test(NAME enxame.phase_order
    COMMAND ${CMAKE_COMMAND} "-DCOMMAND=$<TARGET_FILE:enxame>;--headless;--scenario;S5;--size;2000;--steps;3;--commit;test;--out;${CMAKE_CURRENT_BINARY_DIR}/phase_order.json"
            -DOUT=${CMAKE_CURRENT_BINARY_DIR}/phase_order.json -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/check_phase_order.cmake)

  add_test(NAME enxame.replay_determinism
    COMMAND ${CMAKE_COMMAND} "-DCOMMAND=$<TARGET_FILE:enxame>;--headless;--scenario;S5;--size;2000;--steps;2500;--commit;test"
            -DOUT=${CMAKE_CURRENT_BINARY_DIR}/replay -DHASH=0x184baf3fb2cb3a5c -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/replay_determinism.cmake)

  # enxame_check_save(<scenario> <size> <hash> <split frame> <steps>)
  function(enxame_check_save scenario size hash split steps)
    add_test(NAME enxame.save.${scenario}
      COMMAND ${CMAKE_COMMAND} "-DCOMMAND=$<TARGET_FILE:enxame>" "-DARGUMENTS=--headless;--scenario;${scenario};--size;${size};--steps;${steps};--commit;test"
              -DSCENARIO=${scenario} -DHASH=${hash} -DSPLIT=${split} -DDIRECTORY=${CMAKE_CURRENT_BINARY_DIR}/save_${scenario}
              -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/check_save.cmake)
  endfunction()

  enxame_check_save(S1 1000 0xa32813f53bc7a507 60 120)
  enxame_check_save(S2 50000 0xf66e1e60dd9ed320 60 120)
endif()
