#pragma once

#include <algorithm>
#include <cstddef>
#include <cstdint>

// Reading speed measured in one book, and the time left at that speed.
// Positions are whole-book progress in basis points (0..10000).
namespace readingPace {

struct Pace {
  uint32_t seconds = 0;
  uint32_t progressBp = 0;

  void add(const Pace& other) {
    seconds += other.seconds;
    progressBp += other.progressBp;
  }
  // A logged session. It may hold jumps inside it; only the clearest ones are left out.
  void add(const uint32_t sessionSeconds, const uint16_t fromBp, const uint16_t toBp) {
    // Over 1% in 20 seconds is a jump through the book, not reading.
    if (toBp <= fromBp || toBp - fromBp > static_cast<uint64_t>(sessionSeconds) * 5) return;
    seconds += sessionSeconds;
    progressBp += toBp - fromBp;
  }
  // Keeps the speed but gives it the weight of at most `maxSeconds`. Never makes a known speed unknown.
  void limitWeight(const uint32_t maxSeconds) {
    if (seconds <= maxSeconds) return;
    const auto scaled = static_cast<uint32_t>(static_cast<uint64_t>(progressBp) * maxSeconds / seconds);
    if (scaled < MIN_PROGRESS_BP) return;
    seconds = maxSeconds;
    progressBp = scaled;
  }
  // Call after each add() to make recent reading count more.
  void fade() {
    if (seconds >= 4 * 3600) limitWeight(2 * 3600);
  }
  bool known() const { return progressBp >= MIN_PROGRESS_BP && seconds >= MIN_SECONDS; }

 private:
  static constexpr uint32_t MIN_PROGRESS_BP = 300;
  static constexpr uint32_t MIN_SECONDS = 1200;
};

// Minutes to read `fraction` (0..1) of the book, rounded for display: at least 1, and in steps of 5
// from an hour up. -1 while the speed is unknown.
inline int minutesLeft(const Pace& pace, const float fraction) {
  if (!pace.known()) return -1;
  const float seconds = std::clamp(fraction, 0.0f, 1.0f) * 10000.0f * static_cast<float>(pace.seconds) /
                        static_cast<float>(pace.progressBp);
  const int minutes = static_cast<int>(std::min(seconds / 60.0f, 59999.0f) + 0.5f);
  return minutes < 60 ? std::max(minutes, 1) : (minutes + 2) / 5 * 5;
}

// Where the chapter holding the file that spans fileStartBp..fileEnd ends, as a fraction of the book.
// Without chapter starts the file is the chapter.
inline float chapterEnd(const uint16_t* starts, const size_t count, const uint16_t fileStartBp, const float fileEnd) {
  if (count == 0) return fileEnd;
  const uint16_t* const next = std::upper_bound(starts, starts + count, fileStartBp);
  return next == starts + count ? 1.0f : std::max(fileEnd, static_cast<float>(*next) / 10000.0f);
}

}  // namespace readingPace
