#pragma once

#include <cstdint>
#include <iosfwd>

namespace oly::profiler::detail {

  // Writes nanoseconds as microseconds with three decimals, with integer math so a nanosecond is never rounded.
  void writeMicroseconds(std::ostream& out, uint64_t nanoseconds);

}
