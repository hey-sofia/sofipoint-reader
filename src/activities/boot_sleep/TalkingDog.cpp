#include "TalkingDog.h"

#include <Arduino.h>
#include <GfxRenderer.h>
#include <I18n.h>
#include <Logging.h>
#include <Memory.h>
#include <Utf8.h>
#include <esp_random.h>

#include <algorithm>
#include <cstdio>
#include <string>

#include "CrossPointSettings.h"
#include "CrossPointState.h"
#include "RecentBooksStore.h"
#include "fontIds.h"
#include "images/DogLogo304.h"
#include "sync/ReadingSessionLog.h"
#include "util/BookProgress.h"

namespace {
void formatDuration(char* out, const size_t size, const uint32_t seconds) {
  const int minutes = static_cast<int>(seconds / 60);
  if (minutes < 60) {
    snprintf(out, size, tr(STR_DURATION_MINUTES), minutes);
  } else {
    snprintf(out, size, tr(STR_DURATION_HOURS_MINUTES), minutes / 60, minutes % 60);
  }
}

void formatStreak(char* out, const size_t size, const readingFacts::Summary& facts) {
  snprintf(out, size, facts.streakMayBeLonger ? tr(STR_SLEEP_DAYS_IN_A_ROW_OR_MORE) : tr(STR_SLEEP_DAYS_IN_A_ROW),
           facts.streakDays);
}

// Writes the headline and returns the sentence under it.
const char* describeFact(const readingFacts::Fact fact, const readingFacts::Summary& facts, char* headline,
                         const size_t size) {
  switch (fact) {
    case readingFacts::Fact::LongestSitting:
      formatDuration(headline, size, facts.longestSeconds);
      return tr(STR_SLEEP_FACT_LONGEST);
    case readingFacts::Fact::FavouriteHour:
      if (SETTINGS.clockFormat == 1) {
        snprintf(headline, size, "%d %s", (facts.favouriteHour + 11) % 12 + 1, facts.favouriteHour < 12 ? "AM" : "PM");
      } else {
        snprintf(headline, size, "%02d:00", facts.favouriteHour);
      }
      return tr(STR_SLEEP_FACT_HOUR);
    case readingFacts::Fact::TimeLeft: {
      const int minutes = static_cast<int>(facts.secondsLeft / 60);
      if (minutes >= 90) {
        snprintf(headline, size, tr(STR_SLEEP_FACT_LEFT_HOURS), (minutes + 30) / 60);
      } else {
        snprintf(headline, size, tr(STR_SLEEP_FACT_LEFT_MINUTES), (minutes + 2) / 5 * 5);
      }
      return tr(STR_SLEEP_FACT_LEFT);
    }
    case readingFacts::Fact::BetterWeek:
      formatDuration(headline, size, facts.weekSeconds);
      return tr(STR_SLEEP_FACT_WEEK);
    case readingFacts::Fact::Streak:
      formatStreak(headline, size, facts);
      return tr(STR_SLEEP_FACT_STREAK);
    case readingFacts::Fact::Progress:
      snprintf(headline, size, "%d%%", facts.bookPercent);
      return tr(STR_SLEEP_FACT_PROGRESS);
    case readingFacts::Fact::OpenBooks:
      snprintf(headline, size, tr(STR_SLEEP_FACT_BOOKS_TITLE), facts.openBooks);
      return tr(STR_SLEEP_FACT_BOOKS);
    case readingFacts::Fact::None:
      break;
  }
  snprintf(headline, size, "%s", tr(STR_SLEEP_FACT_NONE_TITLE));
  return tr(STR_SLEEP_FACT_NONE);
}

// Centers one line at up to 1.5 times the largest UI font, smaller if it would not fit. The font is
// scaled as it is drawn, so no larger one has to be stored.
void drawHeadline(const GfxRenderer& renderer, const char* text, const int centerX, const int baselineY,
                  const int maxWidth) {
  const auto forEachCodepoint = [text](const auto& visit) {
    const auto* cursor = reinterpret_cast<const unsigned char*>(text);
    while (const uint32_t cp = utf8NextCodepoint(&cursor)) visit(cp);
  };
  int width = 0;
  forEachCodepoint([&](const uint32_t cp) {
    int32_t advance = 0;
    int top = 0;
    if (renderer.getCodepointMetrics(UI_12_FONT_ID, cp, EpdFontFamily::BOLD, advance, top)) width += advance;
  });
  width /= 16;  // 12.4 fixed point
  if (width <= 0) return;
  const int scale = std::min(384, maxWidth * 256 / width);
  int x = centerX - width * scale / 512;
  forEachCodepoint([&](const uint32_t cp) {
    x += renderer.drawScaledCodepoint(UI_12_FONT_ID, cp, EpdFontFamily::BOLD, x, baselineY, scale);
  });
}

// Saved, so that the dog does not say the same thing twice in a row.
readingFacts::Fact nextFact(const readingFacts::Summary& facts) {
  const auto fact = facts.pick(esp_random(), static_cast<readingFacts::Fact>(APP_STATE.lastSleepFact));
  if (static_cast<uint8_t>(fact) != APP_STATE.lastSleepFact) {
    APP_STATE.lastSleepFact = static_cast<uint8_t>(fact);
    APP_STATE.saveToFile();
  }
  return fact;
}
}  // namespace

talkingDog::Story talkingDog::prepare() {
  constexpr size_t MAX_SESSIONS = 256;  // 6 KB, freed before anything is drawn
  const auto sessions = makeUniqueNoThrow<readingFacts::Session[]>(MAX_SESSIONS);
  if (!sessions) {
    LOG_ERR("SLP", "OOM: reading sessions");
    return {};
  }
  [[maybe_unused]] const unsigned long started = millis();
  const auto recent = readingSessionLog::readRecent(sessions.get(), MAX_SESSIONS);
  auto facts = readingFacts::summarize(sessions.get(), recent.count, readingSessionLog::clockNow(), recent.complete);
  // Marking a book as finished moves the position without a reading session.
  if (facts.secondsLeft > 0) {
    const int progress = loadBookProgress(recent.lastPath);
    if (progress < 0 || progress == 100) facts.remove(readingFacts::Fact::TimeLeft);
  }
  for (const RecentBook& book : RECENT_BOOKS.getBooks()) facts.addBook(loadBookProgress(book.path));
  const auto fact = nextFact(facts);
  LOG_DBG("SLP", "%u facts from %u sessions in %lu ms", static_cast<unsigned>(facts.factCount),
          static_cast<unsigned>(recent.count), millis() - started);
  return {facts, fact};
}

void talkingDog::draw(const GfxRenderer& renderer, const Story& story) {
  const auto& [facts, fact] = story;
  constexpr int DOG_SIZE = 304;
  constexpr int DOG_INK_BOTTOM = 265;
  constexpr int DOG_GAP = 40;
  constexpr int PADDING = 28;
  constexpr int BORDER = 6;
  constexpr int MAX_TEXT_LINES = 4;
  const int pageWidth = renderer.getScreenWidth();
  const int pageHeight = renderer.getScreenHeight();
  const int margin = pageWidth / 12;

  char headline[64];
  const char* text = describeFact(fact, facts, headline, sizeof(headline));

  // Speech bubble, as tall as its text.
  const int bubbleWidth = pageWidth - 2 * margin;
  const int textWidth = bubbleWidth - 2 * PADDING;
  const auto lines = renderer.wrappedText(UI_12_FONT_ID, text, textWidth, MAX_TEXT_LINES);
  const int lineHeight = renderer.getLineHeight(UI_12_FONT_ID);
  const int headlineHeight = lineHeight * 3 / 2;
  const int bubbleHeight = 2 * PADDING + headlineHeight + static_cast<int>(lines.size()) * lineHeight;
  const int footerHeight = renderer.getLineHeight(UI_10_FONT_ID);
  const int footerTop = pageHeight - margin / 2 - 2 * footerHeight;

  // Bubble and dog are centered together above the footer.
  const int bubbleTop = std::max(margin / 2, (footerTop - bubbleHeight - DOG_GAP - DOG_INK_BOTTOM) / 2);
  const int bubbleBottom = bubbleTop + bubbleHeight;
  // First, because the image also paints its white background.
  renderer.drawImage(DogLogo304, (pageWidth - DOG_SIZE) / 2, bubbleBottom + DOG_GAP, DOG_SIZE, DOG_SIZE);

  renderer.drawRoundedRect(margin, bubbleTop, bubbleWidth, bubbleHeight, BORDER, 32, true);
  const int tailX = pageWidth / 2 + 24;  // above the head
  const int outerX[] = {tailX, tailX + 56, tailX - 4};
  const int outerY[] = {bubbleBottom - BORDER, bubbleBottom - BORDER, bubbleBottom + 52};
  renderer.fillPolygon(outerX, outerY, 3, true);
  const int innerX[] = {tailX + BORDER, tailX + 43, tailX + 3};
  const int innerY[] = {bubbleBottom - BORDER - 1, bubbleBottom - BORDER - 1, bubbleBottom + 34};
  renderer.fillPolygon(innerX, innerY, 3, false);

  drawHeadline(renderer, headline, pageWidth / 2, bubbleTop + PADDING + headlineHeight * 3 / 4, textWidth);
  int y = bubbleTop + PADDING + headlineHeight;
  for (const std::string& line : lines) {
    renderer.drawCenteredText(UI_12_FONT_ID, y, line.c_str());
    y += lineHeight;
  }

  // Two smaller facts at the bottom, without the one in the bubble.
  char footer[2][64];
  int footerLines = 0;
  if (facts.streakDays >= 2 && fact != readingFacts::Fact::Streak) {
    formatStreak(footer[footerLines++], sizeof(footer[0]), facts);
  }
  if (facts.weekSeconds >= 60 && fact != readingFacts::Fact::BetterWeek) {
    char duration[32];
    formatDuration(duration, sizeof(duration), facts.weekSeconds);
    snprintf(footer[footerLines++], sizeof(footer[0]), tr(STR_SLEEP_LAST_7_DAYS), duration);
  }
  for (int i = 0; i < footerLines; ++i) {
    renderer.drawCenteredText(UI_10_FONT_ID, footerTop + (2 - footerLines + i) * footerHeight, footer[i], true,
                              EpdFontFamily::BOLD);
  }
}
