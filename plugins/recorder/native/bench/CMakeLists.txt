oly_add_bench(MODULE recorder NAME image SOURCES image.cpp)
target_compile_definitions(recorder_bench_image PRIVATE OLY_TEST_ENCODER="$<TARGET_FILE:recorder_test_encoder>")
add_dependencies(recorder_bench_image recorder_test_encoder)
