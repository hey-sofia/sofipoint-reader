#pragma once

#include <cstdint>

// Black line art stored as runs, made by scripts/convert_line_art.py. Each row has the number of
// runs, then for each run the white pixels before it and its black pixels.
struct LineArt {
  const uint8_t* runs;
  int width;
  int height;
};
