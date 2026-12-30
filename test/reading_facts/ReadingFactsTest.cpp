#include <gtest/gtest.h>

#include <vector>

#include "util/ReadingFacts.h"

using namespace readingFacts;

namespace {
constexpr int64_t MIDNIGHT = 20000 * 86400LL;
constexpr int64_t NOW = MIDNIGHT + 23 * 3600;

Session at(const int daysAgo, const int hour, const uint32_t minutes, const uint16_t from = 0, const uint16_t to = 0,
           const uint32_t book = 1) {
  return {MIDNIGHT - daysAgo * 86400LL + hour * 3600, book, minutes * 60, 0, from, to};
}
Summary run(const std::vector<Session>& sessions, const int64_t now = NOW, const bool complete = true) {
  return summarize(sessions.data(), sessions.size(), now, complete);
}
Days daysOf(const std::vector<Session>& sessions, const int64_t now = NOW, const bool complete = true) {
  Days out;
  countDays(out, sessions.data(), sessions.size(), now, complete);
  return out;
}
bool has(const Summary& s, const Fact fact) { return s.has(fact); }
}  // namespace

TEST(ReadingFacts, EmptyLogHasNoFacts) {
  const Summary s = run({});
  EXPECT_EQ(s.factCount, 0);
  EXPECT_EQ(s.pick(7, Fact::None), Fact::None);
}

TEST(ReadingFacts, IgnoresSessionsFromAWrongClock) {
  EXPECT_EQ(run({at(-3, 12, 50)}).weekSeconds, 0u);
  EXPECT_EQ(run({at(0, 20, 50)}, 0).weekSeconds, 0u);
}

TEST(ReadingFacts, StreakMayEndYesterday) {
  EXPECT_EQ(run({at(3, 21, 5), at(2, 21, 5), at(1, 21, 5)}).streakDays, 3);
  EXPECT_EQ(run({at(3, 21, 5), at(1, 21, 5), at(0, 21, 5)}).streakDays, 2);
  EXPECT_EQ(run({at(4, 21, 5), at(3, 21, 5), at(2, 21, 5)}).streakDays, 0);
}

TEST(ReadingFacts, LongStreakStopsAtTheWindow) {
  std::vector<Session> sessions;
  for (int day = 99; day >= 0; --day) sessions.push_back(at(day, 21, 5));
  EXPECT_EQ(run(sessions).streakDays, 64);
  EXPECT_TRUE(run(sessions).streakMayBeLonger);
}

TEST(ReadingFacts, IncompleteHistoryIsNotPresentedAsComplete) {
  std::vector<Session> sessions;
  for (int day = 10; day >= 0; --day) sessions.push_back(at(day, 21, day < 7 ? 20 : 15));
  const Summary all = run(sessions);
  EXPECT_FALSE(all.streakMayBeLonger);
  EXPECT_TRUE(has(all, Fact::LongestSitting));
  EXPECT_TRUE(has(all, Fact::BetterWeek));

  const Summary part = run(sessions, NOW, false);
  EXPECT_EQ(part.streakDays, 11);
  EXPECT_TRUE(part.streakMayBeLonger);
  EXPECT_FALSE(has(part, Fact::LongestSitting));
  EXPECT_FALSE(has(part, Fact::BetterWeek));
  EXPECT_EQ(part.weekSeconds, 7u * 1200);
  EXPECT_EQ(run({at(3, 21, 20), at(0, 21, 20)}, NOW, false).weekSeconds, 0u);
}

TEST(ReadingFacts, ReadingPastMidnightCountsForBothDays) {
  const Summary s = run({at(2, 23, 120), at(0, 9, 5)});
  EXPECT_EQ(s.streakDays, 3);
  EXPECT_EQ(s.weekSeconds, 125u * 60);
  const std::vector<uint32_t> days(std::begin(s.daySeconds), std::end(s.daySeconds));
  EXPECT_EQ(days, (std::vector<uint32_t>{300, 3600, 3600, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0}));
  EXPECT_EQ(s.hourSeconds[23], 3600u);
  EXPECT_EQ(s.hourSeconds[0], 3600u);
  EXPECT_EQ(s.hourSeconds[9], 300u);
}

TEST(ReadingFacts, StartedBooksGiveFactsWithoutAnyHistory) {
  Summary s = run({});
  s.addBook(-1);
  s.addBook(0);
  s.addBook(100);
  EXPECT_EQ(s.factCount, 0);
  s.addBook(32);
  EXPECT_TRUE(has(s, Fact::Progress));
  EXPECT_FALSE(has(s, Fact::OpenBooks));
  s.addBook(70);
  s.addBook(5);
  EXPECT_EQ(s.factCount, 2);
  EXPECT_EQ(s.bookPercent, 32);
  EXPECT_EQ(s.openBooks, 3);
}

TEST(ReadingFacts, RemoveDropsOneFact) {
  Summary s;
  for (const Fact fact : {Fact::LongestSitting, Fact::TimeLeft, Fact::Streak}) s.facts[s.factCount++] = fact;
  s.remove(Fact::TimeLeft);
  s.remove(Fact::BetterWeek);
  EXPECT_EQ(s.factCount, 2);
  EXPECT_FALSE(has(s, Fact::TimeLeft));
}

TEST(ReadingFacts, DaysFollowLocalTime) {
  // 23:30 UTC is already the next day at UTC+1.
  Session late{MIDNIGHT - 1800, 1, 300, 60, 0, 0};
  const Summary s = run({late});
  EXPECT_EQ(s.streakDays, 1);
  EXPECT_EQ(s.favouriteHour, 0);
}

TEST(ReadingFacts, FavouriteHourCountsTimeNotStarts) {
  std::vector<Session> sessions(7, at(1, 8, 1));
  sessions.push_back(at(0, 21, 100));  // 21:00 to 22:40
  const Summary s = run(sessions);
  EXPECT_EQ(s.favouriteHour, 21);
  EXPECT_TRUE(has(s, Fact::FavouriteHour));
}

TEST(ReadingFacts, TimeLeftUsesOnlyThisBookAndSkipsJumps) {
  const Summary s =
      run({at(3, 20, 600, 0, 9000, 2), at(2, 20, 30, 1000, 1500), at(1, 20, 1, 1500, 6000), at(0, 20, 30, 2000, 2500)});
  EXPECT_EQ(s.secondsLeft, 3600u * 7500 / 1000);
  EXPECT_EQ(s.speedBp, 1000);
  EXPECT_TRUE(has(s, Fact::TimeLeft));
  EXPECT_EQ(run({at(1, 20, 60, 0, 5000), at(0, 20, 60, 5000, 9950)}).secondsLeft, 0u);
  EXPECT_EQ(run({at(0, 20, 60)}).speedBp, 0);
}

TEST(ReadingFacts, BookPaceLeavesOutOtherBooksAndSessionsWithJumps) {
  const auto session = [](const uint32_t book, const uint32_t seconds, const uint16_t from, const uint16_t to) {
    readingFacts::Session s;
    s.book = book;
    s.seconds = seconds;
    s.fromBp = from;
    s.toBp = to;
    return s;
  };
  readingFacts::Session sessions[] = {session(1, 600, 0, 100), session(2, 600, 0, 900),
                                      session(1, 3600, 100, 5600),  // read 5%, jumped 50%
                                      session(1, 1200, 700, 900), session(1, 600, 900, 1000)};
  const auto pace = readingFacts::bookPace(sessions, 5, 1);
  EXPECT_EQ(pace.seconds, 2400u);
  EXPECT_EQ(pace.progressBp, 400u);
  EXPECT_FALSE(readingFacts::bookPace(sessions, 5, 3).known());

  readingFacts::Session single[] = {session(1, 3600, 0, 5500)};
  EXPECT_FALSE(readingFacts::bookPace(single, 1, 1).known());
}

TEST(ReadingFacts, BetterWeekNeedsAnEarlierWeek) {
  EXPECT_FALSE(has(run({at(1, 20, 60)}), Fact::BetterWeek));
  EXPECT_TRUE(has(run({at(8, 20, 30), at(1, 20, 60)}), Fact::BetterWeek));
  EXPECT_FALSE(has(run({at(8, 20, 60), at(1, 20, 30)}), Fact::BetterWeek));
}

TEST(ReadingFacts, PickNeverRepeatsWhenThereIsAChoice) {
  Summary s;
  for (const Fact fact : {Fact::LongestSitting, Fact::TimeLeft, Fact::Streak}) s.facts[s.factCount++] = fact;
  for (uint32_t random = 0; random < 12; ++random) {
    EXPECT_NE(s.pick(random, Fact::TimeLeft), Fact::TimeLeft);
    EXPECT_NE(s.pick(random, Fact::Streak), Fact::Streak);
  }
  s.factCount = 1;
  EXPECT_EQ(s.pick(5, Fact::LongestSitting), Fact::LongestSitting);
}

TEST(ReadingFacts, DaysAddUpByWeek) {
  const std::vector<Session> sessions = {at(15, 20, 10), at(8, 20, 30), at(7, 20, 15), at(6, 23, 120), at(0, 9, 25)};
  const Days d = daysOf(sessions);
  EXPECT_EQ(d.today, 20000);
  EXPECT_EQ(d.weeks, 3);
  EXPECT_EQ(d.minutes(0), 25);
  EXPECT_EQ(d.minutes(5), 60);  // after midnight
  EXPECT_EQ(d.minutes(6), 60);
  EXPECT_EQ(d.weekMinutes(0), 145);
  EXPECT_EQ(d.weekMinutes(1), 45);
  EXPECT_EQ(d.weekMinutes(2), 10);
}

TEST(ReadingFacts, DaysKeepOnlyWholeWeeksOfAnIncompleteLog) {
  const std::vector<Session> sessions = {at(20, 20, 10), at(0, 9, 25)};
  EXPECT_EQ(daysOf(sessions).weeks, 3);
  EXPECT_EQ(daysOf(sessions, NOW, false).weeks, 2);  // day 20 may be partly known
  const std::vector<Session> recent = {at(3, 20, 10), at(0, 9, 25)};
  EXPECT_EQ(daysOf(recent, NOW, false).weeks, 1);
}

TEST(ReadingFacts, DaysIgnoreWhatIsTooOldOrInTheFuture) {
  const std::vector<Session> sessions = {at(Days::COUNT, 20, 10), at(-3, 12, 50), at(1, 9, 25)};
  const Days d = daysOf(sessions);
  EXPECT_EQ(d.weeks, Days::COUNT / 7);
  EXPECT_EQ(d.weekMinutes(0), 25);
  EXPECT_EQ(d.weekMinutes(d.weeks - 1), 0);
  EXPECT_EQ(daysOf(sessions, 0).weeks, 0);  // clock not set
}

TEST(ReadingFacts, BookTotalsCountFromItsFirstPages) {
  const Summary s = run({at(3, 20, 30, 0, 500), at(2, 20, 60, 0, 900, 2), at(1, 20, 30, 500, 1000)});
  EXPECT_EQ(s.bookSeconds, 3600u);
  EXPECT_EQ(s.bookSittings, 2);
  EXPECT_EQ(s.bookStart, at(3, 20, 30).start);
}

TEST(ReadingFacts, BookTotalsNeedTheFirstPagesInTheLog) {
  const Summary s = run({at(3, 20, 30, 2000, 2500), at(1, 20, 30, 0, 3000)});
  EXPECT_EQ(s.bookStart, 0);
  EXPECT_EQ(s.bookSeconds, 0u);
  EXPECT_EQ(s.bookSittings, 0);
}

TEST(ReadingFacts, ReadingABookAgainStartsNewTotals) {
  const Summary s = run({at(9, 20, 60, 0, 5000), at(8, 20, 60, 5000, 10000), at(1, 20, 30, 0, 1000)});
  EXPECT_EQ(s.bookSeconds, 1800u);
  EXPECT_EQ(s.bookSittings, 1);
}

TEST(ReadingFacts, FinishFollowsTheLastSevenDays) {
  // An hour a day at 10% an hour, half way through.
  std::vector<Session> sessions;
  for (int day = 4; day >= 0; --day) sessions.push_back(at(day, 20, 60, (4 - day) * 1000, (5 - day) * 1000));
  EXPECT_EQ(run(sessions).finishDays, 5);
  // Nothing read for more than a week.
  EXPECT_EQ(run(sessions, NOW + 8 * 86400).finishDays, 0);
  // A few minutes a day in a long book.
  EXPECT_EQ(run({at(1, 20, 6, 0, 10), at(0, 20, 6, 10, 20)}).finishDays, 0);
}

TEST(ReadingFacts, PreviousWeekNeedsTwoKnownWeeks) {
  const std::vector<Session> sessions = {at(12, 20, 40), at(8, 20, 20), at(1, 20, 30)};
  EXPECT_EQ(run(sessions).previousWeekSeconds, 3600u);
  EXPECT_EQ(run(sessions, NOW, false).previousWeekSeconds, 0u);
  EXPECT_EQ(run(sessions).twoWeeksSeconds, 5400u);
  EXPECT_EQ(run(sessions, NOW, false).twoWeeksSeconds, 0u);
}

TEST(ReadingFacts, SecondsAreNotShownAsReading) {
  Session brief = at(0, 20, 0, 0, 200);
  brief.seconds = 40;
  const Summary s = run({brief});
  EXPECT_EQ(s.bookSittings, 0);
  EXPECT_EQ(s.bookStart, 0);
  EXPECT_EQ(s.weekSeconds, 0u);
}

TEST(ReadingFacts, NamesTheBookOfTheLastPastSession) {
  // The newest session was logged while the clock ran ahead.
  EXPECT_EQ(run({at(1, 20, 30, 0, 1000, 7), at(-3, 20, 30, 0, 1000, 8)}).book, 7u);
}

TEST(ReadingFacts, ClearBookKeepsTheOtherFacts) {
  std::vector<Session> sessions;
  for (int day = 4; day >= 0; --day) sessions.push_back(at(day, 20, 60, (4 - day) * 1000, (5 - day) * 1000));
  Summary s = run(sessions);
  ASSERT_TRUE(has(s, Fact::TimeLeft));
  s.clearBook();
  EXPECT_FALSE(has(s, Fact::TimeLeft));
  EXPECT_TRUE(has(s, Fact::Streak));
  EXPECT_EQ(s.secondsLeft, 0u);
  EXPECT_EQ(s.speedBp, 0);
  EXPECT_EQ(s.bookSeconds, 0u);
  EXPECT_EQ(s.bookSittings, 0);
  EXPECT_EQ(s.finishDays, 0);
  EXPECT_EQ(s.streakDays, 5);
}

TEST(ReadingFacts, TimeLeftIsRoundedToFiveMinutes) {
  EXPECT_EQ(roundTimeLeft(20), 300u);
  EXPECT_EQ(roundTimeLeft(779), 900u);
  EXPECT_EQ(roundTimeLeft(5400), 5400u);
}
