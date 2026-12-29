#include "ReadingStatsActivity.h"

#include <FontCacheManager.h>
#include <GfxRenderer.h>
#include <I18n.h>
#include <Logging.h>
#include <Memory.h>

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <string>
#include <utility>

#include "MappedInputManager.h"
#include "components/UITheme.h"
#include "fontIds.h"
#include "sync/ReadingSessionLog.h"
#include "util/BookProgress.h"
#include "util/FactText.h"

namespace {
constexpr int BAR_WIDTH = 42;
constexpr int BARS_MAX_HEIGHT = 246;
constexpr int BARS_MIN_HEIGHT = 120;
constexpr int FULL_BAR_MIN_MINUTES = 30;  // so that a few minutes do not look like a lot
constexpr int ROW_PADDING = 13;
constexpr int MAX_ROWS = 4;

void formatDay(char* const out, const size_t size, const int64_t day) {
  const auto time = static_cast<time_t>(day * 86400);
  struct tm date;
  gmtime_r(&time, &date);
  char month[16];
  factText::nthWord(month, sizeof(month), tr(STR_STATS_MONTHS), date.tm_mon);
  snprintf(out, size, tr(STR_STATS_DATE), date.tm_mday, month);
}
}  // namespace

void ReadingStatsActivity::onEnter() {
  Activity::onEnter();

  [[maybe_unused]] const unsigned long started = millis();
  constexpr size_t MAX_SESSIONS = 256;  // 6 KB, freed before anything is drawn
  const auto sessions = makeUniqueNoThrow<readingFacts::Session[]>(MAX_SESSIONS);
  if (sessions) {
    const int64_t now = readingSessionLog::clockNow();
    const auto recent = readingSessionLog::readRecent(sessions.get(), MAX_SESSIONS);
    readingFacts::countDays(days, sessions.get(), recent.count, now, recent.complete);
    facts = readingFacts::summarize(sessions.get(), recent.count, now, recent.complete);
    // Marking a book as finished moves the position without a reading session.
    if (facts.has(readingFacts::Fact::TimeLeft)) {
      const int progress = loadBookProgress(recent.lastPath);
      if (progress < 0 || progress == 100) facts.remove(readingFacts::Fact::TimeLeft);
    }
    LOG_DBG("STAT", "%u sessions in %lu ms", static_cast<unsigned>(recent.count), millis() - started);
  } else {
    LOG_ERR("STAT", "OOM: reading sessions");
  }
  loaded = true;
  requestUpdate();
}

void ReadingStatsActivity::onExit() {
  Activity::onExit();
  // The large font leaves about 12 KB unpacked, which Home needs for its cover.
  if (auto* fontCache = renderer.getFontCacheManager()) fontCache->releaseSdFontCaches();
}

void ReadingStatsActivity::showWeek(const int newWeek) {
  if (newWeek < 0 || newWeek >= days.weeks) return;
  week = newWeek;
  requestUpdate();
}

void ReadingStatsActivity::loop() {
  if (mappedInput.wasReleased(MappedInputManager::Button::Back)) {
    onGoHome();
    return;
  }
  const auto swipe = mappedInput.wasSwipe();
  if (swipe == MappedInputManager::SwipeDir::Right) {
    showWeek(week + 1);
  } else if (swipe == MappedInputManager::SwipeDir::Left) {
    showWeek(week - 1);
  }
  buttonNavigator.onPrevious([this] { showWeek(week + 1); });
  buttonNavigator.onNext([this] { showWeek(week - 1); });
}

void ReadingStatsActivity::drawTotals(const int week, const int x, int& y, const int width) const {
  char text[128];
  if (week == 0) {
    snprintf(text, sizeof(text), "%s", tr(STR_STATS_LAST_7_DAYS));
  } else {
    char from[24];
    char to[24];
    formatDay(from, sizeof(from), days.today - week * 7 - 6);
    formatDay(to, sizeof(to), days.today - week * 7);
    snprintf(text, sizeof(text), tr(STR_STATS_DATE_RANGE), from, to);
  }
  renderer.drawText(UI_10_FONT_ID, x, y, text);
  y += renderer.getLineHeight(UI_10_FONT_ID);

  const int minutes = days.weekMinutes(week);
  factText::duration(text, sizeof(text), minutes * 60);
  renderer.drawText(NOTOSANS_18_FONT_ID, x, y, text, true, EpdFontFamily::BOLD);
  y += renderer.getLineHeight(NOTOSANS_18_FONT_ID);

  if (week + 1 < days.weeks) {
    const int more = minutes - days.weekMinutes(week + 1);
    if (more == 0) {
      snprintf(text, sizeof(text), "%s", tr(STR_STATS_SAME_AS_BEFORE));
    } else {
      char difference[24];
      factText::duration(difference, sizeof(difference), std::abs(more) * 60);
      snprintf(text, sizeof(text), more > 0 ? tr(STR_STATS_MORE_THAN_BEFORE) : tr(STR_STATS_LESS_THAN_BEFORE),
               difference);
    }
    renderer.drawText(SMALL_FONT_ID, x, y, renderer.truncatedText(SMALL_FONT_ID, text, width).c_str());
  }
  // Kept without a comparison, so that the bars stay put from week to week.
  y += renderer.getLineHeight(SMALL_FONT_ID);
}

void ReadingStatsActivity::drawBars(const int week, const int x, const int y, const int width, const int height) const {
  const int lineHeight = renderer.getLineHeight(SMALL_FONT_ID);
  const int baseline = y + height - lineHeight - 10;
  const int fullHeight = baseline - y - lineHeight - 2;
  int most = FULL_BAR_MIN_MINUTES;
  for (int day = 0; day < 7; ++day) most = std::max(most, days.minutes(week * 7 + day));

  for (int column = 0; column < 7; ++column) {
    const int day = week * 7 + 6 - column;
    const bool today = day == 0;
    const auto style = today ? EpdFontFamily::BOLD : EpdFontFamily::REGULAR;
    const int center = x + (2 * column + 1) * width / 14;
    char text[24];

    if (const int minutes = days.minutes(day); minutes > 0) {
      const int barHeight = std::max(4, minutes * fullHeight / most);
      const int left = center - BAR_WIDTH / 2;
      if (today) {
        renderer.fillRect(left, baseline - barHeight, BAR_WIDTH, barHeight);
      } else {
        renderer.drawRect(left, baseline - barHeight, BAR_WIDTH, barHeight, 2, true);
      }
      snprintf(text, sizeof(text), "%d", minutes);
      renderer.drawText(SMALL_FONT_ID, center - renderer.getTextWidth(SMALL_FONT_ID, text) / 2,
                        baseline - barHeight - lineHeight - 2, text);
    }

    if (today) {
      snprintf(text, sizeof(text), "%s", tr(STR_STATS_TODAY));
    } else {
      // Day 0 was a Thursday.
      factText::nthWord(text, sizeof(text), tr(STR_STATS_WEEKDAYS), static_cast<int>((days.today - day + 4) % 7));
    }
    renderer.drawText(SMALL_FONT_ID, center - renderer.getTextWidth(SMALL_FONT_ID, text, style) / 2, baseline + 8, text,
                      true, style);
  }
  renderer.fillRect(x, baseline, width, 2);
}

void ReadingStatsActivity::drawFacts(const int x, const int top, const int width, const int bottom) const {
  using readingFacts::Fact;
  int y = top;
  const int lineHeight = renderer.getLineHeight(UI_10_FONT_ID);
  const int rowHeight = lineHeight + 2 * ROW_PADDING;
  const auto drawRow = [&](const char* label, const char* value) {
    if (y + rowHeight > bottom) return;
    const int valueWidth = renderer.getTextWidth(UI_10_FONT_ID, value, EpdFontFamily::BOLD);
    renderer.drawText(UI_10_FONT_ID, x, y + ROW_PADDING,
                      renderer.truncatedText(UI_10_FONT_ID, label, width - valueWidth - 10).c_str());
    renderer.drawText(UI_10_FONT_ID, x + width - valueWidth, y + ROW_PADDING, value, true, EpdFontFamily::BOLD);
    renderer.fillRect(x, y + rowHeight - 1, width, 1);
    y += rowHeight;
  };

  char value[24];
  if (facts.streakDays >= 2) {
    snprintf(value, sizeof(value), facts.streakMayBeLonger ? "%d+" : "%d", facts.streakDays);
    drawRow(tr(STR_STATS_DAYS_IN_A_ROW), value);
  }
  if (facts.has(Fact::LongestSitting)) {
    factText::duration(value, sizeof(value), facts.longestSeconds);
    drawRow(tr(STR_STATS_LONGEST_SITTING), value);
  }
  if (facts.has(Fact::FavouriteHour)) {
    factText::hour(value, sizeof(value), facts.favouriteHour);
    drawRow(tr(STR_STATS_USUAL_TIME), value);
  }
  if (facts.has(Fact::TimeLeft)) {
    factText::duration(value, sizeof(value), readingFacts::roundTimeLeft(facts.secondsLeft));
    drawRow(tr(STR_STATS_TIME_LEFT), value);
  }
}

void ReadingStatsActivity::render(RenderLock&&) {
  if (!loaded) return;
  const int shownWeek = week;  // the main loop may change it meanwhile
  renderer.clearScreen();
  const auto& metrics = UITheme::getInstance().getMetrics();
  GUI.drawHeader(renderer, Rect{0, metrics.topPadding, renderer.getScreenWidth(), metrics.headerHeight},
                 tr(STR_READING_STATS));

  const Rect area = UITheme::getInstance().getScreenSafeArea(renderer, true, false);
  const int x = area.x + metrics.contentSidePadding;
  const int width = area.width - 2 * metrics.contentSidePadding;
  const int bottom = area.y + area.height;
  int y = metrics.topPadding + metrics.headerHeight + metrics.verticalSpacing;

  if (days.weeks == 0) {
    const int lineHeight = renderer.getLineHeight(UI_10_FONT_ID);
    const auto lines = renderer.wrappedText(UI_10_FONT_ID, tr(STR_STATS_EMPTY), width, 4);
    y += (bottom - y - renderer.getLineHeight(UI_12_FONT_ID) - 8 - static_cast<int>(lines.size()) * lineHeight) / 2;
    renderer.drawCenteredText(UI_12_FONT_ID, y, tr(STR_STATS_EMPTY_TITLE), true, EpdFontFamily::BOLD);
    y += renderer.getLineHeight(UI_12_FONT_ID) + 8;
    for (const auto& line : lines) {
      renderer.drawCenteredText(UI_10_FONT_ID, y, line.c_str());
      y += lineHeight;
    }
  } else {
    drawTotals(shownWeek, x, y, width);
    y += metrics.verticalSpacing;
    // The same height in every week, whether or not the facts are shown.
    const int factsHeight = MAX_ROWS * (renderer.getLineHeight(UI_10_FONT_ID) + 2 * ROW_PADDING);
    const int barsHeight =
        std::clamp(bottom - y - 2 * metrics.verticalSpacing - factsHeight, BARS_MIN_HEIGHT, BARS_MAX_HEIGHT);
    drawBars(shownWeek, x, y, width, barsHeight);
    // They describe reading up to now, not the week on screen.
    if (shownWeek == 0) drawFacts(x, y + barsHeight + metrics.verticalSpacing, width, bottom);
  }

  const auto labels = mappedInput.mapLabels(tr(STR_BACK), "", shownWeek + 1 < days.weeks ? tr(STR_STATS_EARLIER) : "",
                                            shownWeek > 0 ? tr(STR_STATS_LATER) : "");
  GUI.drawButtonHints(renderer, labels.btn1, labels.btn2, labels.btn3, labels.btn4);
  renderer.displayBuffer();
}
