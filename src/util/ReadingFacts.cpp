#include "ReadingFacts.h"

#include <algorithm>

namespace {
constexpr int64_t DAY = 86400;
constexpr int64_t MAX_FUTURE_SECONDS = 300;
constexpr int DAYS = 64;  // longest streak counted
constexpr uint32_t MIN_DAY_SECONDS = 60;
constexpr uint32_t MIN_NOTABLE_SECONDS = 600;

int64_t localDay(const int64_t time, const int tzMinutes) { return (time + tzMinutes * 60) / DAY; }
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

bool Summary::has(const Fact fact) const { return std::find(facts, facts + factCount, fact) != facts + factCount; }

Fact Summary::pick(const uint32_t random, const Fact last) const {
  if (factCount == 0) return Fact::None;
  const Fact* const end = facts + factCount;
  const Fact* const previous = std::find(facts, end, last);
  if (previous == end) return facts[random % factCount];
  if (factCount == 1) return facts[0];
  return facts[(previous - facts + 1 + random % (factCount - 1)) % factCount];
}

Summary summarize(const Session* sessions, const size_t count, const int64_t now, const bool complete) {
  Summary out;
  const auto valid = [now](const Session& s) {
    return s.start > 0 && s.start + static_cast<int64_t>(s.seconds) <= now + MAX_FUTURE_SECONDS;
  };
  const Session* last = nullptr;
  for (size_t i = 0; i < count; ++i) {
    if (valid(sessions[i])) last = &sessions[i];
  }
  if (!last) return out;

  const int64_t today = localDay(now, last->tzMinutes);
  uint32_t daySeconds[DAYS] = {};
  uint32_t hourSeconds[24] = {};
  uint32_t total = 0;
  size_t used = 0;
  size_t recent = 0;
  uint32_t bookSeconds = 0;
  uint32_t bookProgress = 0;
  int64_t oldestAge = 0;

  for (size_t i = 0; i < count; ++i) {
    const Session& s = sessions[i];
    if (!valid(s)) continue;
    ++used;
    total += s.seconds;

    const int64_t age = std::max<int64_t>(0, today - localDay(s.start, s.tzMinutes));
    oldestAge = std::max(oldestAge, age);
    if (age < 30) {
      ++recent;
      out.longestSeconds = std::max(out.longestSeconds, s.seconds);
    }

    int64_t at = s.start + s.tzMinutes * 60;
    for (uint32_t left = s.seconds; left > 0;) {
      const uint32_t part = std::min(left, static_cast<uint32_t>(3600 - at % 3600));
      hourSeconds[(at / 3600) % 24] += part;
      const int64_t partAge = std::max<int64_t>(0, today - at / DAY);
      if (partAge < DAYS) daySeconds[partAge] += part;
      at += part;
      left -= part;
    }

    // Over 1% in 20 seconds is a jump through the book, not reading.
    if (s.book == last->book && s.toBp > s.fromBp && s.toBp - s.fromBp <= s.seconds * 5) {
      bookSeconds += s.seconds;
      bookProgress += s.toBp - s.fromBp;
    }
  }

  uint32_t previousWeek = 0;
  for (int day = 0; day < 7; ++day) {
    out.daySeconds[day] = daySeconds[day];
    out.weekSeconds += daySeconds[day];
    previousWeek += daySeconds[day + 7];
  }
  int day = daySeconds[0] >= MIN_DAY_SECONDS ? 0 : 1;
  for (; day < DAYS && daySeconds[day] >= MIN_DAY_SECONDS; ++day) ++out.streakDays;
  // The oldest day may be only partly read.
  const int64_t knownDays = complete ? INT64_MAX : oldestAge;
  out.streakMayBeLonger = out.streakDays > 0 && (day == DAYS || day >= knownDays);
  if (knownDays < 7) out.weekSeconds = 0;
  out.favouriteHour = static_cast<uint8_t>(std::max_element(hourSeconds, hourSeconds + 24) - hourSeconds);
  if (bookProgress >= 300 && bookSeconds >= 1200 && last->toBp < 9900) {
    out.secondsLeft = static_cast<uint32_t>(static_cast<uint64_t>(bookSeconds) * (10000 - last->toBp) / bookProgress);
    out.speedBp = static_cast<uint16_t>(static_cast<uint64_t>(bookProgress) * 3600 / bookSeconds);
  }

  const auto add = [&out](const Fact fact) { out.facts[out.factCount++] = fact; };
  if (knownDays >= 30 && recent >= 5 && out.longestSeconds >= MIN_NOTABLE_SECONDS) add(Fact::LongestSitting);
  if (used >= 8 && total >= 3600) add(Fact::FavouriteHour);
  if (out.secondsLeft >= MIN_NOTABLE_SECONDS) add(Fact::TimeLeft);
  if (knownDays >= 14 && previousWeek >= MIN_NOTABLE_SECONDS && out.weekSeconds > previousWeek) add(Fact::BetterWeek);
  if (out.streakDays >= 3) add(Fact::Streak);
  return out;
}

}  // namespace readingFacts
