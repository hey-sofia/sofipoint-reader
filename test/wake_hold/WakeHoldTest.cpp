#include <gtest/gtest.h>

#include "WakeHold.h"

namespace {
constexpr uint32_t REQUIRED = 400;
}

TEST(WakeHold, ReleasedBeforeSetupIsRejected) {
  EXPECT_EQ(checkWakeHold(false, false, 0, REQUIRED), WakeHold::Rejected);
  EXPECT_EQ(checkWakeHold(false, true, 950, REQUIRED), WakeHold::Rejected);
}

TEST(WakeHold, SlowStartUpCountsAsTheWholeHold) {
  EXPECT_EQ(checkWakeHold(true, false, 400, REQUIRED), WakeHold::Accepted);
  EXPECT_EQ(checkWakeHold(true, false, 900, REQUIRED), WakeHold::Accepted);
}

TEST(WakeHold, FastStartUpWaitsForTheRest) {
  EXPECT_EQ(checkWakeHold(true, true, 399, REQUIRED), WakeHold::Waiting);
  EXPECT_EQ(checkWakeHold(true, true, 400, REQUIRED), WakeHold::Accepted);
  EXPECT_EQ(checkWakeHold(true, false, 150, REQUIRED), WakeHold::Rejected);
}

TEST(WakeHold, ReleaseWhileDrawingCountsFromTheRelease) {
  EXPECT_EQ(checkWakeHold(true, false, 399, REQUIRED), WakeHold::Rejected);
  EXPECT_EQ(checkWakeHold(true, false, 401, REQUIRED), WakeHold::Accepted);
}
