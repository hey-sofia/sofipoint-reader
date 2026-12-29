#pragma once

#include <cstdint>

// Share of the way from one new moon to the next, 0 to 1. Up to about half a day off.
inline float moonPhase(const int64_t unixTime) {
  constexpr int64_t NEW_MOON = 947182440;  // 6 January 2000, 18:14 UTC
  constexpr int64_t MONTH = 2551443;       // seconds
  const int64_t age = ((unixTime - NEW_MOON) % MONTH + MONTH) % MONTH;
  return static_cast<float>(age) / MONTH;
}
