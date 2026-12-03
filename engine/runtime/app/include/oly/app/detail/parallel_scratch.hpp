#pragma once

namespace oly::app::detail {
  // What one system keeps between its parallel queries so a warm step allocates nothing. The Engine owns one per SystemId.
  struct ParallelScratch {};
}
