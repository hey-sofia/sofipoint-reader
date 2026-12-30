#pragma once

#include <cstddef>
#include <cstdint>

#include "ReadingPace.h"

// Facts about recent reading for the sleep screen and the reading stats, worked out from the reading session log.
namespace readingFacts {

struct Session {
  int64_t start = 0;  // Unix time
  uint32_t book = 0;  // hash of the book's document id
  uint32_t seconds = 0;
  int16_t tzMinutes = 0;
  uint16_t fromBp = 0;  // whole-book progress, 0..10000
  uint16_t toBp = 0;
};

enum class Fact : uint8_t { None, LongestSitting, FavouriteHour, TimeLeft, BetterWeek, Streak, Progress, OpenBooks };

struct Summary {
  uint32_t longestSeconds = 0;       // last 30 days
  uint32_t weekSeconds = 0;          // last 7 days, today included
  uint32_t previousWeekSeconds = 0;  // the 7 days before, 0 when not completely known
  uint32_t secondsLeft = 0;          // in the book read last, at its measured speed
  uint16_t streakDays = 0;           // up to today, or yesterday when nothing was read today
  bool streakMayBeLonger = false;
  uint8_t favouriteHour = 0;
  static constexpr int DAYS = 14;
  uint32_t daySeconds[DAYS] = {};  // today first
  uint32_t twoWeeksSeconds = 0;    // the sum of those, 0 when not completely known
  uint32_t hourSeconds[24] = {};   // by hour of the day, over the whole log
  uint16_t speedBp = 0;            // progress per hour in the book read last, 0 when unknown

  uint32_t book = 0;  // Session::book of the book read last
  // That book since its first pages. All 0 when the log does not reach back to them.
  int64_t bookStart = 0;  // Unix time
  uint32_t bookSeconds = 0;
  uint16_t bookSittings = 0;
  // Days until its end, read as much each day as in the last 7 days. 0 when unknown or far away.
  uint8_t finishDays = 0;

  uint8_t bookPercent = 0;  // of the unfinished book opened last
  uint8_t openBooks = 0;    // recent books that are started and not finished

  static constexpr size_t MAX_FACTS = 7;
  Fact facts[MAX_FACTS] = {};  // those with enough history behind them
  uint8_t factCount = 0;

  // Call for each recent book, the last opened first. A negative percentage means unknown.
  void addBook(int percent);
  void remove(Fact fact);
  // Forgets all about the book read last, for when another book is shown.
  void clearBook();
  bool has(Fact fact) const;
  // Any fact but `last`, unless it is the only one. None without facts.
  Fact pick(uint32_t random, Fact last) const;
};

// To 5 minutes, and never to nothing. More would look more exact than it is.
uint32_t roundTimeLeft(uint32_t seconds);

// Sessions in log order. Those dated after `now` came from a wrong clock and are ignored. Without
// the complete history, facts that look back past the oldest session are left out.
Summary summarize(const Session* sessions, size_t count, int64_t now, bool complete = true);

// Reading time by day, for the weeks that the sessions cover from start to end.
struct Days {
  static constexpr int COUNT = 26 * 7;
  uint32_t seconds[COUNT] = {};  // today first
  int64_t today = 0;             // days since 1970, local time
  int weeks = 0;                 // blocks of 7 days with known totals, 0 without sessions

  // Rounded, so that a week adds up to what its days show.
  int minutes(int day) const { return static_cast<int>((seconds[day] + 30) / 60); }
  int weekMinutes(int week) const;
};
// Adds the sessions to `out`, which must be new; too big to return on a task stack. For the rest, see summarize().
void countDays(Days& out, const Session* sessions, size_t count, int64_t now, bool complete = true);

// Speed in one book from its logged sessions; none without at least two. Reorders `sessions`.
readingPace::Pace bookPace(Session* sessions, size_t count, uint32_t book);

}  // namespace readingFacts
