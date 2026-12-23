oly_add_bench(MODULE text2d NAME text SOURCES text.cpp)
# The benchmark reads the font of the tests.
target_compile_definitions(text2d_bench_text PRIVATE OLY_TEXT2D_BENCH_FONT="${CMAKE_CURRENT_SOURCE_DIR}/../tests/fonts/Silkscreen-Regular.ttf")
