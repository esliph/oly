oly_add_test(MODULE canvas2d NAME batches SOURCES batches.cpp)
oly_add_test(MODULE canvas2d NAME shapes SOURCES shapes.cpp)

oly_add_contract_death(MODULE canvas2d SOURCE contract_death.cpp
  CASES polygon_two_points polygon_color_count ellipse_two_segments)
