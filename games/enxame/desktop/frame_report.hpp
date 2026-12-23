#pragma once

#include <string>

#include "oly/app/engine.hpp"

namespace enxame {

  // Records every frame of the window and writes the summary as JSON to path when the Engine is destroyed. Needs render2d
  // installed with a window, and turns its GPU measurement on for a minority of the frames.
  void addFrameReport(oly::app::Engine& engine, std::string path);

}
