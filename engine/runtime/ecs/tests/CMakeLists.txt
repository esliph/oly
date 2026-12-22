oly_add_test(MODULE ecs NAME unit_table SOURCES unit_table.cpp)
oly_add_test(MODULE ecs NAME unit_type_info SOURCES unit_type_info.cpp)
oly_add_test(MODULE ecs NAME unit_entity SOURCES unit_entity.cpp)
oly_add_test(MODULE ecs NAME unit_archetype SOURCES unit_archetype.cpp)
oly_add_test(MODULE ecs NAME unit_world SOURCES unit_world.cpp support/alloc_counter.cpp)
oly_add_test(MODULE ecs NAME invariants SOURCES invariants.cpp)
oly_add_test(MODULE ecs NAME fuzz_vs_model SOURCES fuzz_vs_model.cpp)
set_tests_properties(ecs.fuzz_vs_model PROPERTIES LABELS slow)
oly_add_test(MODULE ecs NAME nontrivial SOURCES nontrivial.cpp)
oly_add_test(MODULE ecs NAME queries SOURCES queries.cpp)
oly_add_test(MODULE ecs NAME command_buffer SOURCES command_buffer.cpp)
oly_add_test(MODULE ecs NAME query_by_id SOURCES query_by_id.cpp support/alloc_counter.cpp)
oly_add_test(MODULE ecs NAME surface SOURCES surface.cpp)
oly_add_test(MODULE ecs NAME observers SOURCES observers.cpp)
oly_add_test(MODULE ecs NAME implications SOURCES implications.cpp)
oly_add_test(MODULE ecs NAME resources SOURCES resources.cpp)
oly_add_test(MODULE ecs NAME component_identity SOURCES component_identity.cpp)
oly_add_test(MODULE ecs NAME snapshot SOURCES snapshot.cpp)
oly_add_test(MODULE ecs NAME change_detection SOURCES change_detection.cpp)
oly_add_test(MODULE ecs NAME archetype_removal SOURCES archetype_removal.cpp)

oly_add_contract_death(MODULE ecs SOURCE contract_death.cpp
  CASES add_during_each get_dead_entity flush_during_each collect_during_each collect_in_observer_during_flush command_after_destroy remove_after_destroy destroy_during_each_block
        query_by_id_tag_in_read query_by_id_repeated_component query_by_id_unknown_component
        query_by_id_iteration_out_of_order add_during_query_by_id_iteration get_by_id_missing spawn_during_each
        single_empty single_many try_single_many structural_change_in_observer observe_during_each observe_in_observer
        remove_unknown_observer remove_observer_in_observer observe_by_id_in_observer observe_by_id_unknown_component
        imply_after_archetype remove_implied_component
        restore_on_used_world restore_non_trivial_component restore_resource_wrong_size restore_resource_non_trivial restore_duplicate_signature restore_first_archetype_not_empty restore_duplicate_archetype_id restore_archetype_id_out_of_range restore_empty_since_above_collections restore_first_archetype_not_id_zero image_with_reserved_entity insert_resource_twice resource_not_inserted stable_id_collision resource_stable_id_collision append_other_world each_in_without_guard each_in_stale_block
        change_tick_of_dead_entity change_tick_of_missing_component get_with_future_tick
        each_block_with_changed single_with_changed each_block_in_with_changed try_single_with_changed each_with_future_tick
        each_in_after_tick_advance each_block_in_after_tick_advance)
