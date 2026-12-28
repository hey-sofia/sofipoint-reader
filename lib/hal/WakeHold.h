#pragma once

#include <cstdint>

// Decides whether the press that woke the device was a hold. Times count from the wake, so
// start-up is part of the hold.
enum class WakeHold : uint8_t { Rejected, Waiting, Accepted };

// lastHeldMs: when the button was last seen down. It may be released since: drawing takes a while.
constexpr WakeHold checkWakeHold(const bool heldAtSetup, const bool heldNow, const uint32_t lastHeldMs,
                                 const uint32_t requiredMs) {
  if (!heldAtSetup) return WakeHold::Rejected;
  if (lastHeldMs >= requiredMs) return WakeHold::Accepted;
  return heldNow ? WakeHold::Waiting : WakeHold::Rejected;
}
