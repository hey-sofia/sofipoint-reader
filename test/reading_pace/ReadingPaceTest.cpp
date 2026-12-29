#include <gtest/gtest.h>

#include <vector>

#include "components/ChapterMarks.h"
#include "util/ReadingPace.h"

using readingPace::Pace;

namespace {
Pace paceOf(const uint32_t seconds, const uint16_t progressBp) {
  Pace pace;
  pace.add(seconds, 0, progressBp);
  return pace;
}

std::vector<int> marks(const std::vector<uint16_t>& starts, const int width) {
  std::vector<int> out;
  chapterMarks::forEach(starts.data(), starts.size(), width, [&](const int x) { out.push_back(x); });
  return out;
}
}  // namespace

TEST(ReadingPace, NeedsTwentyMinutesAndThreePercent) {
  EXPECT_EQ(readingPace::minutesLeft(Pace{}, 0.5f), -1);
  EXPECT_FALSE(paceOf(1199, 1000).known());
  EXPECT_FALSE(paceOf(3600, 299).known());
  EXPECT_TRUE(paceOf(1200, 300).known());
}

TEST(ReadingPace, IgnoresJumpsAndGoingBack) {
  Pace pace = paceOf(1200, 300);
  pace.add(20, 1000, 1101);
  pace.add(600, 5000, 4000);
  pace.add(600, 5000, 5000);
  EXPECT_EQ(pace.seconds, 1200u);
  EXPECT_EQ(pace.progressBp, 300u);
}

TEST(ReadingPace, RecentReadingCountsMore) {
  Pace pace;
  uint16_t at = 0;
  for (int i = 0; i < 10; ++i, at += 200) {
    pace.add(3600, at, at + 200);
    pace.fade();
  }
  // Twice as fast from here on.
  for (int i = 0; i < 6; ++i, at += 400) {
    pace.add(3600, at, at + 400);
    pace.fade();
  }
  EXPECT_LT(static_cast<float>(pace.seconds) / pace.progressBp, 10.5f);  // 18 before, 9 after
  EXPECT_TRUE(pace.known());
}

TEST(ReadingPace, FadingKeepsASlowSpeedInALongBookKnown) {
  Pace pace;
  for (uint16_t at = 0; at < 2000; at += 50) {
    pace.add(3600, at, at + 50);
    pace.fade();
    if (at >= 300) EXPECT_TRUE(pace.known()) << at;
  }
}

TEST(ReadingPace, LimitedWeightKeepsTheSpeed) {
  Pace pace = paceOf(7200, 2000);
  pace.limitWeight(3600);
  EXPECT_EQ(pace.seconds, 3600u);
  EXPECT_EQ(pace.progressBp, 1000u);
  pace = paceOf(36000, 400);
  pace.limitWeight(3600);
  EXPECT_TRUE(pace.known());
}

TEST(ReadingPace, RoundsForDisplay) {
  const Pace pace = paceOf(3000, 5000);  // 1% a minute
  EXPECT_EQ(readingPace::minutesLeft(pace, 0.12f), 12);
  EXPECT_EQ(readingPace::minutesLeft(pace, 0.124f), 12);
  EXPECT_EQ(readingPace::minutesLeft(pace, 0.0f), 1);
  EXPECT_EQ(readingPace::minutesLeft(pace, -0.1f), 1);
  EXPECT_EQ(readingPace::minutesLeft(pace, 0.59f), 59);
  EXPECT_EQ(readingPace::minutesLeft(pace, 0.60f), 60);
  EXPECT_EQ(readingPace::minutesLeft(pace, 0.62f), 60);
  EXPECT_EQ(readingPace::minutesLeft(pace, 0.63f), 65);
}

TEST(ReadingPace, ChapterEndsAtTheNextStart) {
  const uint16_t starts[] = {1000, 4000, 8000};
  EXPECT_FLOAT_EQ(readingPace::chapterEnd(starts, 3, 0, 0.05f), 0.1f);     // before the first chapter
  EXPECT_FLOAT_EQ(readingPace::chapterEnd(starts, 3, 1000, 0.2f), 0.4f);   // the first of its files
  EXPECT_FLOAT_EQ(readingPace::chapterEnd(starts, 3, 2000, 0.4f), 0.4f);   // the last of its files
  EXPECT_FLOAT_EQ(readingPace::chapterEnd(starts, 3, 8000, 0.9f), 1.0f);   // the last chapter
  EXPECT_FLOAT_EQ(readingPace::chapterEnd(nullptr, 0, 2000, 0.3f), 0.3f);  // no table of contents
}

TEST(ChapterMarks, SkipsTheEndsAndMarksThatTouch) {
  EXPECT_EQ(marks({0, 1000, 1050, 5000, 9999}, 528), (std::vector<int>{52, 264}));
}

TEST(ChapterMarks, DrawsNoneWhenCrowded) {
  std::vector<uint16_t> starts;
  for (int i = 0; i < 66; ++i) starts.push_back(static_cast<uint16_t>(i * 150));
  EXPECT_FALSE(marks(starts, 528).empty());
  starts.push_back(9950);
  EXPECT_TRUE(marks(starts, 528).empty());
  EXPECT_TRUE(marks({}, 528).empty());
}
