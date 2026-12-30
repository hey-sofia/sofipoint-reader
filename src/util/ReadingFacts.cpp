#include "ReadingFacts.h"

#include <algorithm>
#include <iterator>

namespace {
constexpr int64_t DAY = 86400;
constexpr int64_t MAX_FUTURE_SECONDS = 300;
constexpr int DAYS = 64;  // longest streak counted
constexpr uint32_t MIN_DAY_SECONDS = 60;
constexpr uint32_t MIN_NOTABLE_SECONDS = 600;
constexpr uint16_t FIRST_PAGES_BP = 300;
constexpr uint16_t FINISHED_BP = 9900;
constexpr uint64_t MAX_FINISH_DAYS = 90;

int64_t localDay(const int64_t time, const int tzMinutes) { return (time + tzMinutes * 60) / DAY; }

// Whether the session can have happened by now; others come from a wrong clock.
bool isPast(const readingFacts::Session& s, const int64_t now) {
  return s.start > 0 && s.start + static_cast<int64_t>(s.seconds) <= now + MAX_FUTURE_SECONDS;
}

const readingFacts::Session* lastPast(const readingFacts::Session* sessions, const size_t count, const int64_t now) {
  const readingFacts::Session* last = nullptr;
  for (size_t i = 0; i < count; ++i) {
    if (isPast(sessions[i], now)) last = &sessions[i];
  }
  return last;
}

// Calls use(local time, seconds) for the part of the session in each clock hour.
template <typename Use>
void forEachHour(const readingFacts::Session& s, Use use) {
  int64_t at = s.start + s.tzMinutes * 60;
  for (uint32_t left = s.seconds; left > 0;) {
    const uint32_t part = std::min(left, static_cast<uint32_t>(3600 - at % 3600));
    use(at, part);
    at += part;
    left -= part;
  }
}
}  // namespace

namespace readingFacts {

void Summary::addBook(const int percent) {
  if (percent < 1 || percent > 99) return;
  if (++openBooks == 1) {
    bookPercent = static_cast<uint8_t>(percent);
    facts[factCount++] = Fact::Progress;
  } else if (openBooks == 2) {
    facts[factCount++] = Fact::OpenBooks;
  }
}

void Summary::remove(const Fact fact) {
  factCount = static_cast<uint8_t>(std::remove(facts, facts + factCount, fact) - facts);
}

void Summary::clearBook() {
  remove(Fact::TimeLeft);
  book = 0;
  secondsLeft = 0;
  speedBp = 0;
  bookStart = 0;
  bookSeconds = 0;
  bookSittings = 0;
  finishDays = 0;
}

bool Summary::has(const Fact fact) const { return std::find(facts, facts + factCount, fact) != facts + factCount; }

Fact Summary::pick(const uint32_t random, const Fact last) const {
  if (factCount == 0) return Fact::None;
  const Fact* const end = facts + factCount;
  const Fact* const previous = std::find(facts, end, last);
  if (previous == end) return facts[random % factCount];
  if (factCount == 1) return facts[0];
  return facts[(previous - facts + 1 + random % (factCount - 1)) % factCount];
}

uint32_t roundTimeLeft(const uint32_t seconds) { return std::max<uint32_t>(300, (seconds + 150) / 300 * 300); }

Summary summarize(const Session* sessions, const size_t count, const int64_t now, const bool complete) {
  Summary out;
  const Session* const last = lastPast(sessions, count, now);
  if (!last) return out;

  const int64_t today = localDay(now, last->tzMinutes);
  uint32_t daySeconds[DAYS] = {};
  uint32_t total = 0;
  size_t used = 0;
  size_t recent = 0;
  readingPace::Pace pace;
  int64_t oldestAge = 0;
  int64_t bookAge = 0;  // of its first session in the log
  uint32_t bookWeekSeconds = 0;
  const Session* previousOfBook = nullptr;

  for (size_t i = 0; i < count; ++i) {
    const Session& s = sessions[i];
    if (!isPast(s, now)) continue;
    ++used;
    total += s.seconds;

    const int64_t age = std::max<int64_t>(0, today - localDay(s.start, s.tzMinutes));
    oldestAge = std::max(oldestAge, age);
    if (age < 30) {
      ++recent;
      out.longestSeconds = std::max(out.longestSeconds, s.seconds);
    }

    forEachHour(s, [&](const int64_t at, const uint32_t part) {
      out.hourSeconds[(at / 3600) % 24] += part;
      const int64_t partAge = std::max<int64_t>(0, today - at / DAY);
      if (partAge < DAYS) daySeconds[partAge] += part;
    });

    if (s.book != last->book) continue;
    pace.add(s.seconds, s.fromBp, s.toBp);
    if (!previousOfBook) bookAge = age;
    if (age < 7) bookWeekSeconds += s.seconds;
    if (s.fromBp < FIRST_PAGES_BP && (!previousOfBook || previousOfBook->toBp >= FINISHED_BP)) {
      // The first time, or once more from the start.
      out.bookStart = s.start;
      out.bookSeconds = 0;
      out.bookSittings = 0;
    }
    if (out.bookStart > 0) {
      out.bookSeconds += s.seconds;
      ++out.bookSittings;
    }
    previousOfBook = &s;
  }

  out.book = last->book;
  // Less than a minute would show as nothing.
  if (out.bookSeconds < 60) {
    out.bookStart = 0;
    out.bookSeconds = 0;
    out.bookSittings = 0;
  }

  std::copy(daySeconds, daySeconds + Summary::DAYS, out.daySeconds);
  uint32_t previousWeek = 0;
  for (int day = 0; day < 7; ++day) {
    out.weekSeconds += daySeconds[day];
    previousWeek += daySeconds[day + 7];
  }
  int day = daySeconds[0] >= MIN_DAY_SECONDS ? 0 : 1;
  for (; day < DAYS && daySeconds[day] >= MIN_DAY_SECONDS; ++day) ++out.streakDays;
  // The oldest day may be only partly read.
  const int64_t knownDays = complete ? INT64_MAX : oldestAge;
  out.streakMayBeLonger = out.streakDays > 0 && (day == DAYS || day >= knownDays);
  if (knownDays < 7 || out.weekSeconds < 60) out.weekSeconds = 0;
  if (knownDays >= Summary::DAYS) {
    out.previousWeekSeconds = previousWeek;
    for (const uint32_t seconds : out.daySeconds) out.twoWeeksSeconds += seconds;
  }
  out.favouriteHour =
      static_cast<uint8_t>(std::max_element(out.hourSeconds, std::end(out.hourSeconds)) - out.hourSeconds);
  if (pace.known() && last->toBp < FINISHED_BP) {
    out.secondsLeft =
        static_cast<uint32_t>(static_cast<uint64_t>(pace.seconds) * (10000 - last->toBp) / pace.progressBp);
    out.speedBp = static_cast<uint16_t>(static_cast<uint64_t>(pace.progressBp) * 3600 / pace.seconds);
    if (bookWeekSeconds >= MIN_NOTABLE_SECONDS) {
      const uint64_t days = std::min<int64_t>(7, bookAge + 1);
      const uint64_t finish = (out.secondsLeft * days + bookWeekSeconds - 1) / bookWeekSeconds;
      if (finish <= MAX_FINISH_DAYS) out.finishDays = static_cast<uint8_t>(finish);
    }
  }

  const auto add = [&out](const Fact fact) { out.facts[out.factCount++] = fact; };
  if (knownDays >= 30 && recent >= 5 && out.longestSeconds >= MIN_NOTABLE_SECONDS) add(Fact::LongestSitting);
  if (used >= 8 && total >= 3600) add(Fact::FavouriteHour);
  if (out.secondsLeft >= MIN_NOTABLE_SECONDS) add(Fact::TimeLeft);
  if (knownDays >= 14 && previousWeek >= MIN_NOTABLE_SECONDS && out.weekSeconds > previousWeek) add(Fact::BetterWeek);
  if (out.streakDays >= 3) add(Fact::Streak);
  return out;
}

int Days::weekMinutes(const int week) const {
  int total = 0;
  for (int day = 0; day < 7; ++day) total += minutes(week * 7 + day);
  return total;
}

void countDays(Days& out, const Session* const sessions, const size_t count, const int64_t now, const bool complete) {
  const Session* const last = lastPast(sessions, count, now);
  if (!last) return;
  out.today = localDay(now, last->tzMinutes);
  int64_t oldestAge = 0;
  for (size_t i = 0; i < count; ++i) {
    const Session& s = sessions[i];
    if (!isPast(s, now)) continue;
    oldestAge = std::max(oldestAge, out.today - localDay(s.start, s.tzMinutes));
    forEachHour(s, [&out](const int64_t at, const uint32_t part) {
      const int64_t age = std::max<int64_t>(0, out.today - at / DAY);
      if (age < Days::COUNT) out.seconds[age] += part;
    });
  }
  // Without the complete history, the oldest day may be only partly known.
  const int64_t weeks = complete ? oldestAge / 7 + 1 : std::max<int64_t>(1, oldestAge / 7);
  out.weeks = static_cast<int>(std::min<int64_t>(weeks, Days::COUNT / 7));
}

readingPace::Pace bookPace(Session* const sessions, const size_t count, const uint32_t book) {
  const auto measured = [](const Session& s) {
    readingPace::Pace pace;
    pace.add(s.seconds, s.fromBp, s.toBp);
    return pace;
  };
  // Whether a is more than `times` as fast as b.
  const auto faster = [](const readingPace::Pace& a, const readingPace::Pace& b, const uint32_t times) {
    return static_cast<uint64_t>(a.progressBp) * b.seconds > static_cast<uint64_t>(b.progressBp) * a.seconds * times;
  };
  Session* const end = std::remove_if(sessions, sessions + count,
                                      [&](const Session& s) { return s.book != book || measured(s).progressBp == 0; });
  readingPace::Pace out;
  // One session alone cannot show whether it holds a jump.
  if (end - sessions < 2) return out;
  std::sort(sessions, end, [&](const Session& a, const Session& b) { return faster(measured(b), measured(a), 1); });
  // A session far above the usual speed holds a jump that the log cannot tell from reading.
  const readingPace::Pace usual = measured(sessions[(end - sessions - 1) / 2]);
  for (const Session* s = sessions; s != end && !faster(measured(*s), usual, 2); ++s) out.add(measured(*s));
  // Page turns measured from now on are more exact, so let them take over soon.
  out.limitWeight(3600);
  return out;
}

}  // namespace readingFacts
