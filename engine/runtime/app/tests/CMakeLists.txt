oly_add_test(MODULE app NAME loop SOURCES loop.cpp SUPPORT engine/runtime/ecs/tests/support)
oly_add_test(MODULE app NAME task_queue SOURCES task_queue.cpp)

# A web build has no threads: the simulation thread exists on native only.
if(NOT EMSCRIPTEN)
  oly_add_test(MODULE app NAME simulation_thread SOURCES simulation_thread.cpp)
  oly_add_test(MODULE app NAME pipeline SOURCES pipeline.cpp SUPPORT engine/runtime/ecs/tests/support)
endif()

oly_add_test(MODULE app NAME frame_resources SOURCES frame_resources.cpp SUPPORT engine/runtime/ecs/tests/support)
oly_add_test(MODULE app NAME extraction SOURCES extraction.cpp SUPPORT engine/runtime/ecs/tests/support)
oly_add_test(MODULE app NAME states SOURCES states.cpp SUPPORT engine/runtime/ecs/tests/support)
oly_add_test(MODULE app NAME context_resources SOURCES context_resources.cpp SUPPORT engine/runtime/ecs/tests/support)
oly_add_test(MODULE app NAME state_scope SOURCES state_scope.cpp SUPPORT engine/runtime/ecs/tests/support)
oly_add_test(MODULE app NAME machines SOURCES machines.cpp SUPPORT engine/runtime/ecs/tests/support)
oly_add_test(MODULE app NAME schedule SOURCES schedule.cpp SUPPORT engine/runtime/ecs/tests/support)
oly_add_test(MODULE app NAME systems SOURCES systems.cpp SUPPORT engine/runtime/ecs/tests/support)
oly_add_test(MODULE app NAME pause SOURCES pause.cpp SUPPORT engine/runtime/ecs/tests/support)
oly_add_test(MODULE app NAME archetype_collection SOURCES archetype_collection.cpp SUPPORT engine/runtime/ecs/tests/support)
oly_add_test(MODULE app NAME recovery SOURCES recovery.cpp SUPPORT engine/runtime/ecs/tests/support)
oly_add_test(MODULE app NAME events SOURCES events.cpp SUPPORT engine/runtime/ecs/tests/support)
oly_add_test(MODULE app NAME events_loop SOURCES events_loop.cpp SUPPORT engine/runtime/ecs/tests/support)
oly_add_test(MODULE app NAME actions SOURCES actions.cpp SUPPORT engine/runtime/ecs/tests/support)
oly_add_test(MODULE app NAME plugins SOURCES plugins.cpp SUPPORT engine/runtime/ecs/tests/support)
oly_add_test(MODULE app NAME services SOURCES services.cpp SUPPORT engine/runtime/ecs/tests/support)
oly_add_test(MODULE app NAME host_devices SOURCES host_devices.cpp)
oly_add_test(MODULE app NAME frame_services SOURCES frame_services.cpp SUPPORT engine/runtime/ecs/tests/support)
oly_add_test(MODULE app NAME assets SOURCES assets.cpp SUPPORT engine/runtime/ecs/tests/support)
oly_add_test(MODULE app NAME timing SOURCES timing.cpp SUPPORT engine/runtime/ecs/tests/support)
oly_add_test(MODULE app NAME frame_record SOURCES frame_record.cpp ../../ecs/tests/support/alloc_counter.cpp SUPPORT engine/runtime/ecs/tests/support)
oly_add_test(MODULE app NAME system_parameters SOURCES system_parameters.cpp SUPPORT engine/runtime/ecs/tests/support)
oly_add_test(MODULE app NAME system_order SOURCES system_order.cpp SUPPORT engine/runtime/ecs/tests/support)
oly_add_test(MODULE app NAME exclusive_states SOURCES exclusive_states.cpp SUPPORT engine/runtime/ecs/tests/support)
oly_add_test(MODULE app NAME registration_failure SOURCES registration_failure.cpp SUPPORT engine/runtime/ecs/tests/support)
oly_add_test(MODULE app NAME saved_resources SOURCES saved_resources.cpp SUPPORT engine/runtime/ecs/tests/support)
oly_add_test(MODULE app NAME parallel_schedule SOURCES parallel_schedule.cpp SUPPORT engine/runtime/ecs/tests/support)
oly_add_test(MODULE app NAME change_detection SOURCES change_detection.cpp SUPPORT engine/runtime/ecs/tests/support)
oly_add_test(MODULE app NAME parallel_query SOURCES parallel_query.cpp ../../ecs/tests/support/alloc_counter.cpp SUPPORT engine/runtime/ecs/tests/support)

# A negative case holds one system the adapter must refuse: its build fails by design, so the printed compiler error is the
# pass condition.
function(oly_add_negative_compile case expected)
  add_library(app_negative_${case} OBJECT EXCLUDE_FROM_ALL negative/${case}.cpp)
  target_link_libraries(app_negative_${case} PRIVATE oly::app)

  add_test(NAME app.negative_compile.${case} COMMAND ${CMAKE_COMMAND} --build ${CMAKE_BINARY_DIR} --target app_negative_${case})

  # Two builds of one binary tree at once write the same build-tool state and can run the same step, so the cases never overlap.
  set_tests_properties(app.negative_compile.${case} PROPERTIES PASS_REGULAR_EXPRESSION "${expected}" RESOURCE_LOCK oly_binary_tree_build
    LABELS slow)
endfunction()

# Builds nothing of its own: ./spur check app negative_compile builds the target of a suite, and the cases build theirs.
add_custom_target(app_negative_compile)
add_dependencies(app_negative_compile oly_app)

oly_add_negative_compile(unknown_parameter "is not a system parameter")
oly_add_negative_compile(write_through_const_query "read-only|const-qualified")
oly_add_negative_compile(write_through_const_resource "read-only|const-qualified")
oly_add_negative_compile(block_commands_spawn "no member named .spawn.")
oly_add_negative_compile(each_block_with_changed "Changed|constraints not satisfied")

set(contractDeathCases add_system_during_frame while_paused_frame_system while_paused_before_frame_phase while_paused_rebuild_system system_cycle phase_cycle unordered_phases duplicate_system_name add_system_after_first_frame missing_resource write_write_conflict while_paused_conflict restriction_change_conflict restriction_from_factory_conflict every_conflict_is_listed read_write_conflict resource_conflict missing_constraint_target contradicting_cross_phase_constraint undeclared_event frame_time_backwards emit_undeclared_event on_undeclared_event declare_event_twice on_during_frame declare_event_during_frame event_round_limit events_wrong_type declare_action_during_frame action_of_another_engine schedule_negative_delay schedule_not_finite_delay every_zero_interval schedule_null_function task_payload_wrong_type cancel_slot_out_of_range declare_machine_during_frame declare_machine_twice request_state_out_of_range state_request_conflict machine_unresolved machine_undeclared request_other_machine machine_second_parent machine_cycle on_enter_during_frame system_states_during_frame system_state_mask_undeclared system_states_unknown_system handler_states_unknown_handler scope_dead_entity scope_inactive_machine scope_undeclared_machine install_plugin_twice install_plugin_after_first_frame config_left_over plugin_not_installed set_timing_enabled_during_frame declare_reflection_twice declare_reflection_after_first_frame save_inside_system save_without_reflection save_with_pending_task save_with_pending_state_request save_component_without_stable_id restore_after_first_frame restore_on_used_world restore_twice save_resource_after_first_frame save_resource_after_restore save_resource_type_twice save_resource_name_twice save_resource_named_as_schema_type schema_type_named_as_saved_resource save_without_saved_resource restore_without_saved_resource block_emit_undeclared nested_parallel_query parallel_lookup_get_written parallel_lookup_try_get_written parallel_lookup_changed_written parallel_block_lookup_get_written parallel_query_each_written parallel_query_each_block_written parallel_query_single_written parallel_query_try_single_written parallel_query_changed_written lookup_changed_dead_entity two_providers_without_choice choose_absent_provider two_frame_providers_without_choice choose_absent_frame_provider provide_frame_service_twice provide_frame_service_after_resolution frame_service_cycle provide_service_twice provide_service_after_resolution choose_service_after_resolution provide_asset_source_after_load asset_server_unordered frame_resource_conflict frame_resource_in_fixed_step query_in_render resource_in_render commands_in_render back_snapshot_in_render frame_parameter_in_plugin_fixed_phase snapshot_added_twice snapshot_not_added extract_while_paused context_missing_resource)

# The web build has no file source, so the second provider of this case exists on native only.
if(NOT EMSCRIPTEN)
  list(APPEND contractDeathCases two_asset_sources_without_choice)
endif()

oly_add_contract_death(MODULE app SOURCE contract_death.cpp CASES ${contractDeathCases})
