#include <iostream>

#include "oly/app/build_info.hpp"

int main() {
  std::cout << oly::app::buildInfo().game << " " << oly::app::buildInfo().gameVersion << "\n";

  return 0;
}
