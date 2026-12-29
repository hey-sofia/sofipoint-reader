#pragma once

#include <cstddef>
#include <cstdint>

// Chapter starts on a progress bar for the whole book.
namespace chapterMarks {

constexpr int WIDTH = 2;

// Calls draw(x) for each start (basis points of the book, ascending) on a bar `barWidth` pixels wide.
// Draws none when they would crowd the bar, and skips one that would touch the bar's ends or the last mark.
template <typename Draw>
void forEach(const uint16_t* starts, const size_t count, const int barWidth, Draw draw) {
  constexpr int MIN_AVERAGE_GAP = 8;
  constexpr int MIN_GAP = 5;
  if (count * MIN_AVERAGE_GAP > static_cast<size_t>(barWidth)) return;
  int previous = 0;
  for (size_t i = 0; i < count; ++i) {
    const int x = static_cast<int>(static_cast<int64_t>(starts[i]) * barWidth / 10000);
    if (x - previous < MIN_GAP || x + WIDTH > barWidth) continue;
    draw(x);
    previous = x;
  }
}

}  // namespace chapterMarks
