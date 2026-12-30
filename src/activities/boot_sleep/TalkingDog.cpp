#include "TalkingDog.h"

#include <Arduino.h>
#include <GfxRenderer.h>
#include <HalPowerManager.h>
#include <I18n.h>
#include <Logging.h>
#include <Memory.h>
#ifdef CROSSPOINT_PACKED_BUILTIN_FONTS
#include <BuiltinFontsShared.generated.h>
#else
#include <builtinFonts/all.h>
#endif
#include <esp_random.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <iterator>
#include <string>
#include <utility>
#include <vector>

#include "CrossPointState.h"
#include "RecentBooksStore.h"
#include "fontIds.h"
#include "images/ChattyDogArt.h"
#include "sync/ReadingSessionLog.h"
#include "util/BookCover.h"
#include "util/BookProgress.h"
#include "util/FactText.h"
#include "util/MoonPhase.h"

namespace {
// "About 4 h 15 min"
void formatTimeLeft(char* const out, const size_t size, const uint32_t seconds) {
  char duration[32];
  factText::duration(duration, sizeof(duration), readingFacts::roundTimeLeft(seconds));
  snprintf(out, size, tr(STR_SLEEP_ABOUT_TIME), duration);
}

// Writes the headline and returns the sentence under it.
const char* describeFact(const readingFacts::Fact fact, const readingFacts::Summary& facts, char* headline,
                         const size_t size) {
  switch (fact) {
    case readingFacts::Fact::LongestSitting:
      factText::duration(headline, size, facts.longestSeconds);
      return tr(STR_SLEEP_FACT_LONGEST);
    case readingFacts::Fact::FavouriteHour:
      factText::hour(headline, size, facts.favouriteHour);
      return tr(STR_SLEEP_FACT_HOUR);
    case readingFacts::Fact::TimeLeft:
      formatTimeLeft(headline, size, facts.secondsLeft);
      return tr(STR_SLEEP_FACT_LEFT);
    case readingFacts::Fact::BetterWeek:
      factText::duration(headline, size, facts.weekSeconds);
      return tr(STR_SLEEP_FACT_WEEK);
    case readingFacts::Fact::Streak:
      snprintf(headline, size,
               facts.streakMayBeLonger ? tr(STR_SLEEP_DAYS_IN_A_ROW_OR_MORE) : tr(STR_SLEEP_DAYS_IN_A_ROW),
               facts.streakDays);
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
  if (facts.weekSeconds > 0) {
    factText::duration(headline, size, facts.weekSeconds);
    return tr(STR_SLEEP_FACT_WEEK_TOTAL);
  }
  snprintf(headline, size, "%s", tr(STR_STATS_EMPTY_TITLE));
  return tr(STR_STATS_EMPTY);
}

using readingFacts::Fact;
using talkingDog::Scene;
using talkingDog::Story;

#if FREEINK_DEVICE_METALIO_EINK4_PLUS
// The dog's fonts would come out small on this scaled screen.
constexpr int BIG_FONT = UI_12_FONT_ID;
constexpr int TITLE_FONT = UI_12_FONT_ID;
constexpr int TEXT_FONT = UI_10_FONT_ID;
constexpr int BOLD_FONT = UI_10_FONT_ID;
constexpr int LABEL_FONT = SMALL_FONT_ID;
void addFonts(GfxRenderer&) {}
#else
constexpr int BIG_FONT = 0x0d060001;
constexpr int TITLE_FONT = 0x0d060002;
constexpr int TEXT_FONT = 0x0d060003;
constexpr int BOLD_FONT = 0x0d060004;
constexpr int LABEL_FONT = 0x0d060005;
const EpdFont bigFont(&dog_title_17);
const EpdFont titleFont(&dog_title_12);
const EpdFont textFont(&dog_text_9);
const EpdFont boldFont(&dog_bold_9);
const EpdFont labelFont(&dog_label_8);

// Only here, so that no memory goes to them while reading.
void addFonts(GfxRenderer& renderer) {
  renderer.insertFont(BIG_FONT, EpdFontFamily(17, &bigFont));
  renderer.insertFont(TITLE_FONT, EpdFontFamily(12, &titleFont));
  renderer.insertFont(TEXT_FONT, EpdFontFamily(9, &textFont));
  renderer.insertFont(BOLD_FONT, EpdFontFamily(9, &boldFont));
  renderer.insertFont(LABEL_FONT, EpdFontFamily(8, &labelFont));
  for (const int font : {BIG_FONT, TITLE_FONT}) renderer.setGlyphFallbackFont(font, UI_12_FONT_ID);
  for (const int font : {TEXT_FONT, BOLD_FONT, LABEL_FONT}) renderer.setGlyphFallbackFont(font, UI_10_FONT_ID);
}
#endif

// All scenes are laid out on the X3's 528x792 screen. On others they keep their size and are
// centered. The outer 24 pixels left and right stay empty, so they also fit the X4's 480 pixels.
constexpr int CANVAS_WIDTH = 528;
constexpr int CANVAS_HEIGHT = 792;
constexpr int CENTER = CANVAS_WIDTH / 2;
constexpr int ART_X = 24;
constexpr int LEFT = 28;
constexpr int RIGHT = CANVAS_WIDTH - LEFT;
constexpr int COVER_WIDTH = 120;  // Home's shape for covers
constexpr int COVER_HEIGHT = 200;

struct Point {
  float x;
  float y;
};

// Not std::hypot(), which nothing else in the firmware uses.
float distance(const Point a, const Point b) {
  const float dx = b.x - a.x;
  const float dy = b.y - a.y;
  return std::sqrt(dx * dx + dy * dy);
}

class Canvas {
 public:
  explicit Canvas(const GfxRenderer& renderer)
      : renderer(renderer),
        left((renderer.getScreenWidth() - CANVAS_WIDTH) / 2),
        top((renderer.getScreenHeight() - CANVAS_HEIGHT) / 2) {}

  void rect(const int x, const int y, const int width, const int height, const bool black = true) const {
    renderer.fillRect(left + x, top + y, width, height, black);
  }

  void frame(const int x, const int y, const int width, const int height, const int line, const int radius) const {
    renderer.drawRoundedRect(left + x, top + y, width, height, line, radius, true);
  }

  void art(const LineArt& art, const int x, const int y) const {
    const uint8_t* data = art.runs;
    for (int row = 0; row < art.height; ++row) {
      int column = x;
      for (int runs = *data++; runs > 0; --runs) {
        column += *data++;
        const int length = *data++;
        if (length > 0) rect(column, y + row, length, 1);
        column += length;
      }
    }
  }

  void disc(const Point center, const float radius, const bool black = true) const {
    for (int y = static_cast<int>(std::ceil(center.y - radius)); y <= center.y + radius; ++y) {
      const float half = std::sqrt(radius * radius - (y - center.y) * (y - center.y));
      const int from = static_cast<int>(std::ceil(center.x - half));
      const int to = static_cast<int>(std::floor(center.x + half));
      if (to >= from) rect(from, y, to - from + 1, 1, black);
    }
  }

  void line(const Point from, const Point to, const float width) const {
    const float length = distance(from, to);
    const int steps = std::max(1, static_cast<int>(std::ceil(length)));
    for (int i = 0; i <= steps; ++i) {
      const float t = static_cast<float>(i) / steps;
      disc({from.x + (to.x - from.x) * t, from.y + (to.y - from.y) * t}, width / 2);
    }
  }

  void polygon(const Point* points, const int count, const bool black) const {
    constexpr int MAX_POINTS = 24;
    int xs[MAX_POINTS] = {};
    int ys[MAX_POINTS] = {};
    if (count > MAX_POINTS) return;
    for (int i = 0; i < count; ++i) {
      xs[i] = left + static_cast<int>(std::lround(points[i].x));
      ys[i] = top + static_cast<int>(std::lround(points[i].y));
    }
    renderer.fillPolygon(xs, ys, count, black);
  }

  int textWidth(const int font, const char* text, const int8_t tracking = 0) const {
    return renderer.getTextAdvanceX(font, text, EpdFontFamily::REGULAR, tracking, BidiUtils::BidiBaseDir::AUTO,
                                    GfxRenderer::TextMeasureMode::Rendered);
  }

  // All text is placed by its baseline.
  void text(const int font, const int x, const int baseline, const char* text, const int8_t tracking = 0) const {
    renderer.drawText(font, left + x, top + baseline - renderer.getFontAscenderSize(font), text, true,
                      EpdFontFamily::REGULAR, BidiUtils::BidiBaseDir::AUTO, tracking);
  }

  void centered(const int font, const int centerX, const int baseline, const char* line,
                const int8_t tracking = 0) const {
    text(font, centerX - textWidth(font, line, tracking) / 2, baseline, line, tracking);
  }

  // Ends at `right`. Returns where it starts.
  int ending(const int font, const int right, const int baseline, const char* line, const int8_t tracking = 0) const {
    const int x = right - textWidth(font, line, tracking);
    text(font, x, baseline, line, tracking);
    return x;
  }

  std::string cut(const int font, const std::string& text, const int width) const {
    return renderer.truncatedText(font, text.c_str(), width);
  }

  std::vector<std::string> wrap(const int font, const char* text, const int width, const int lines) const {
    return renderer.wrappedText(font, text, width, lines);
  }

  // Every fifth pixel of a line.
  void dots(const int x, const int y, const int width) const {
    for (int i = 0; i < width; i += 5) rect(x + i, y, 1, 1);
  }

  void thinLine(const Point from, const Point to) const {
    renderer.drawLine(left + static_cast<int>(std::lround(from.x)), top + static_cast<int>(std::lround(from.y)),
                      left + static_cast<int>(std::lround(to.x)), top + static_cast<int>(std::lround(to.y)));
  }

  // A book without a picture gets its title on a plain cover.
  void cover(const Story& story, const int x, const int y) const {
    if (!bookCover::draw(renderer, story.cover, left + x, top + y, COVER_WIDTH, COVER_HEIGHT)) {
      rect(x, y, COVER_WIDTH, COVER_HEIGHT, false);  // a damaged image may be partly drawn
      frame(x + 7, y + 7, COVER_WIDTH - 14, COVER_HEIGHT - 14, 1, 0);
      int baseline = y + 45;
      for (const std::string& words : wrap(BOLD_FONT, story.title.c_str(), COVER_WIDTH - 28, 6)) {
        centered(BOLD_FONT, x + COVER_WIDTH / 2, baseline, words.c_str());
        baseline += 23;
      }
    }
    frame(x, y, COVER_WIDTH, COVER_HEIGHT, 2, 0);
  }

 private:
  const GfxRenderer& renderer;
  const int left;
  const int top;
};

constexpr int digitWidth(const int height) { return height * 27 / 50; }
constexpr int digitAdvance(const int height) { return digitWidth(height) + height / 4; }
int digitsWidth(const char* digits, const int height) {
  const int count = static_cast<int>(strlen(digits));
  return count == 0 ? 0 : count * digitAdvance(height) - height / 4 + height / 8;
}

// Seven-segment digits, or '-'. x and y are the outer top left corner.
void drawDigits(const Canvas& canvas, const char* digits, int x, const int y, const int height) {
  // Bits: top, top right, bottom right, bottom, bottom left, top left, middle.
  static constexpr uint8_t SEGMENTS[] = {0x3f, 0x06, 0x5b, 0x4f, 0x66, 0x6d, 0x7d, 0x07, 0x7f, 0x6f};
  const int half = std::max(1, height / 16);  // of a segment's thickness
  const int width = digitWidth(height);
  const int middle = height / 2;
  const auto horizontal = [&](const int left, const int centerY) {
    for (int i = -half; i <= half; ++i) {
      canvas.rect(left + 2 + std::abs(i), centerY + i, width - 3 - 2 * std::abs(i), 1);
    }
  };
  const auto vertical = [&](const int centerX, const int top) {
    for (int i = -half; i <= half; ++i) {
      canvas.rect(centerX + i, top + 2 + std::abs(i), 1, middle - 3 - 2 * std::abs(i));
    }
  };
  x += half;
  const int top = y + half;
  for (; *digits; ++digits, x += digitAdvance(height)) {
    const uint8_t on = *digits >= '0' && *digits <= '9' ? SEGMENTS[*digits - '0'] : 0x40;
    if (on & 0x01) horizontal(x, top);
    if (on & 0x02) vertical(x + width, top);
    if (on & 0x04) vertical(x + width, top + middle);
    if (on & 0x08) horizontal(x, top + 2 * middle);
    if (on & 0x10) vertical(x, top + middle);
    if (on & 0x20) vertical(x, top);
    if (on & 0x40) horizontal(x, top + middle);
  }
}

// "TUE 29 DEC", or "Tuesday 29 December" from the lists of full names.
void formatDate(char* const out, const size_t size, const Story& story, const char* weekdays, const char* months) {
  char weekday[32];
  char month[32];
  factText::nthWord(weekday, sizeof(weekday), weekdays, story.weekday);
  factText::nthWord(month, sizeof(month), months, story.today.month);
  snprintf(out, size, "%s %d %s", weekday, story.today.day, month);
}

// "6 January"
void formatDay(char* const out, const size_t size, const talkingDog::Date& date) {
  char month[32];
  factText::nthWord(month, sizeof(month), tr(STR_SLEEP_MONTHS), date.month);
  snprintf(out, size, tr(STR_STATS_DATE), date.day, month);
}

// "5", or "41+" when it may be longer.
void formatStreak(char* const out, const size_t size, const readingFacts::Summary& facts) {
  snprintf(out, size, facts.streakMayBeLonger ? "%d+" : "%d", facts.streakDays);
}

// "3 h 55 min, up 20 min"
void formatWeek(char* const out, const size_t size, const readingFacts::Summary& facts) {
  char week[32];
  factText::duration(week, sizeof(week), facts.weekSeconds);
  const int64_t change = static_cast<int64_t>(facts.weekSeconds) - facts.previousWeekSeconds;
  if (facts.previousWeekSeconds == 0 || std::abs(change) < 60) {
    snprintf(out, size, "%s", week);
    return;
  }
  char difference[32];
  factText::duration(difference, sizeof(difference), static_cast<uint32_t>(std::abs(change)));
  snprintf(out, size, change > 0 ? tr(STR_SLEEP_WEEK_UP) : tr(STR_SLEEP_WEEK_DOWN), week, difference);
}

struct Title {
  int font;
  std::vector<std::string> lines;
};

// In the large font if all of it fits, else in the small one, which cuts what is still too long.
Title fitTitle(const Canvas& canvas, const std::string& title, const int width, const int largeFont,
               const int largeLines, const int smallFont, const int smallLines) {
  Title out{largeFont, canvas.wrap(largeFont, title.c_str(), width, largeLines + 1)};
  if (static_cast<int>(out.lines.size()) > largeLines) {
    out = {smallFont, canvas.wrap(smallFont, title.c_str(), width, smallLines)};
  }
  return out;
}

void drawHeader(const Canvas& canvas, const Story& story, const char* title) {
  constexpr int BASELINE = 34;
  canvas.text(LABEL_FONT, LEFT, BASELINE, title, 1);
  if (story.today.day > 0) {
    char date[64];
    formatDate(date, sizeof(date), story, tr(STR_SLEEP_DATE_WEEKDAYS), tr(STR_SLEEP_DATE_MONTHS));
    const int time = canvas.ending(LABEL_FONT, RIGHT, BASELINE, story.time, 1);
    canvas.ending(LABEL_FONT, time - 14, BASELINE, date, 1);
  }
  canvas.rect(LEFT, 45, RIGHT - LEFT, 2);
}

void weekdayName(char* const out, const size_t size, const Story& story, const int column) {
  factText::nthWord(out, size, tr(STR_SLEEP_WEEKDAYS), (story.weekday + 1 + column) % 7);
}

// The lines of the picture on the TV, kept clear of the dog, and of the cover when there is one.
void drawScreenLines(const Canvas& canvas, const float dogCenter, const bool cover) {
  constexpr int TOP = 128;
  constexpr int BOTTOM = 338;
  constexpr int CORNER = 34;
  constexpr int COVER_FROM = 268;
  constexpr int COVER_TO = 404;
  const auto line = [&canvas](const int from, const int to, const int y) {
    if (to > from) canvas.rect(from, y, to - from, 1);
  };
  for (int y = TOP; y < BOTTOM; y += 5) {
    const float above = std::max(0, TOP + 26 - y);
    const int inset = CORNER - static_cast<int>(std::sqrt(CORNER * CORNER - above * above));
    const int left = 54 + inset;
    const int right = 404 - inset;
    const float up = (y - 240) / 100.0f;
    const float clear = up * up < 1 ? 112 * std::sqrt(1 - up * up) : 0;
    const bool beside = cover && y > 130 && y < 338;
    line(left, static_cast<int>(dogCenter - clear), y);
    line(static_cast<int>(dogCenter + clear), beside ? COVER_FROM : right, y);
    if (beside) line(COVER_TO, right, y);
  }
}

void drawTv(const Canvas& canvas, const Story& story) {
  const auto& facts = story.facts;
  const bool book = !story.title.empty();

  // The channel is the hour read the most.
  char channel[4] = "--";
  char header[32];
  if (facts.has(Fact::FavouriteHour)) snprintf(channel, sizeof(channel), "%02d", facts.favouriteHour);
  snprintf(header, sizeof(header), tr(STR_SLEEP_CHANNEL), channel);
  drawHeader(canvas, story, header);
  canvas.art(ChattyTv, ART_X, 50);
  constexpr int CHANNEL_HEIGHT = 24;
  drawDigits(canvas, channel, 455 - digitsWidth(channel, CHANNEL_HEIGHT) / 2, 132, CHANNEL_HEIGHT);

  const int dogCenter = book ? 158 : 229;
  drawScreenLines(canvas, static_cast<float>(dogCenter), book);
  canvas.art(ChattyDog, dogCenter - ChattyDog.width / 2, 240 - ChattyDog.height / 2);
  if (book) {
    canvas.cover(story, 276, 134);
    char read[32];
    snprintf(read, sizeof(read), tr(STR_SLEEP_PERCENT_READ), facts.bookPercent);
    const Title title = fitTitle(canvas, story.title, 330, TITLE_FONT, 1, BOLD_FONT, 2);
    int baseline = title.lines.size() > 1 ? 364 : 374;
    for (const std::string& line : title.lines) {
      canvas.text(title.font, 66, baseline, line.c_str());
      baseline += 22;
    }
    const int end = canvas.ending(BOLD_FONT, 396, 409, read);
    canvas.text(TEXT_FONT, 66, 409, canvas.cut(TEXT_FONT, story.author, end - 66 - 14).c_str());
  }

  char headline[64];
  const char* text = describeFact(story.fact, facts, headline, sizeof(headline));
  canvas.centered(BIG_FONT, CENTER, 501, headline);
  int y = 530;
  for (const std::string& line : canvas.wrap(TEXT_FONT, text, RIGHT - LEFT, 2)) {
    canvas.centered(TEXT_FONT, CENTER, y, line.c_str());
    y += 24;
  }
  if (story.fact == Fact::None && facts.weekSeconds == 0) return;

  // Up to three rows with a label and one or two facts.
  constexpr int ROWS_Y = 569;
  y = ROWS_Y;
  const auto row = [&](const char* label, const char* first, const char* second) {
    if (!*first && !*second) return;
    if (y == ROWS_Y) canvas.rect(LEFT, y - 21, RIGHT - LEFT, 2);
    canvas.text(TEXT_FONT, LEFT, y, label);
    canvas.text(BOLD_FONT, 136, y, first);
    canvas.ending(BOLD_FONT, RIGHT, y, second);
    y += 26;
  };
  char first[48] = "";
  char second[48] = "";
  if (facts.bookSeconds > 0) factText::duration(first, sizeof(first), facts.bookSeconds);
  if (facts.bookSittings > 1) {
    snprintf(second, sizeof(second), tr(STR_SLEEP_SITTINGS_COUNT), facts.bookSittings);
  }
  row(tr(STR_SLEEP_SO_FAR), first, second);
  first[0] = second[0] = '\0';
  if (facts.secondsLeft > 0) {
    formatTimeLeft(first, sizeof(first), facts.secondsLeft);
    if (story.bookFinish.day > 0) formatDay(second, sizeof(second), story.bookFinish);
  }
  row(tr(STR_SLEEP_TIME_LEFT), first, second);
  first[0] = second[0] = '\0';
  if (facts.has(Fact::FavouriteHour)) {
    factText::hour(first, sizeof(first), facts.favouriteHour);
    if (facts.streakDays > 1) {
      snprintf(second, sizeof(second),
               facts.streakMayBeLonger ? tr(STR_SLEEP_DAYS_IN_A_ROW_OR_MORE) : tr(STR_SLEEP_DAYS_IN_A_ROW),
               facts.streakDays);
    }
    row(tr(STR_SLEEP_USUAL_TIME), first, second);
  } else if (facts.streakDays > 1) {
    formatStreak(second, sizeof(second), facts);
    row(tr(STR_STATS_DAYS_IN_A_ROW), "", second);
  }

  if (story.today.day == 0) return;
  constexpr int WEEK_Y = 655;
  canvas.rect(LEFT, WEEK_Y - 23, RIGHT - LEFT, 2);
  canvas.text(LABEL_FONT, LEFT, WEEK_Y, tr(STR_SLEEP_LAST_7_DAYS), 1);
  if (facts.weekSeconds > 0) {
    char week[96];
    formatWeek(week, sizeof(week), facts);
    canvas.ending(BOLD_FONT, RIGHT, WEEK_Y, week);
  }
  // One column for each day, today last. Each step is five minutes, or more in a week with long days.
  constexpr int STEPS = 13;
  const uint32_t full = std::max<uint32_t>(STEPS * 300, *std::max_element(facts.daySeconds, facts.daySeconds + 7));
  for (int day = 0; day < 7; ++day) {
    const int x = LEFT + day * 412 / 6;
    const int steps = static_cast<int>((facts.daySeconds[6 - day] * STEPS + full - 1) / full);
    for (int i = 0; i < STEPS; ++i) {
      const int stepY = 744 - i * 6;
      if (i < steps) {
        canvas.rect(x, stepY, 60, 4);
      } else {
        canvas.dots(x + 2, stepY + 2, 58);
      }
    }
    char name[12];
    weekdayName(name, sizeof(name), story, day);
    canvas.centered(LABEL_FONT, x + 30, 769, name, 1);
  }
}

// The way from the first page to the last; t runs from 0 to 1.
Point flightPath(const float t) {
  const float u = 1 - t;
  return {u * u * 62 + 2 * u * t * 230 + t * t * 462, u * u * 536 + 2 * u * t * 352 + t * t * 468};
}

// The point `out` pixels below the way.
Point besideFlightPath(const float t, const float out) {
  const Point at = flightPath(t);
  const Point next = flightPath(t + 0.01f);
  const float length = distance(at, next);
  return {at.x - (next.y - at.y) / length * out, at.y + (next.x - at.x) / length * out};
}

void drawRocket(const Canvas& canvas, const Point at, const Point ahead) {
  const float length = distance(at, ahead);
  const float cosine = (ahead.x - at.x) / length;
  const float sine = (ahead.y - at.y) / length;
  // Drawn pointing right around its middle, then turned.
  const auto turned = [&](const float x, const float y) {
    return Point{at.x + x * cosine - y * sine, at.y + x * sine + y * cosine};
  };
  for (const int side : {-1, 1}) {
    const Point fin[] = {turned(-18, side * 7), turned(-34, side * 17), turned(-10, side * 12)};
    canvas.polygon(fin, 3, true);
    canvas.thinLine(turned(-28, side * 4), turned(-40, side * 4));
  }
  canvas.thinLine(turned(-28, 0), turned(-48, 0));

  constexpr int STEPS = 10;
  Point body[2 * STEPS + 2];
  for (int i = 0; i <= STEPS; ++i) {
    const float t = static_cast<float>(i) / STEPS;
    const float x = 30 - 52 * t;
    const float y = 13 * std::sqrt(t) * (1 - 0.35f * t * t);
    body[i] = turned(x, -y);
    body[2 * STEPS + 1 - i] = turned(x, y);
  }
  canvas.polygon(body, std::size(body), false);
  for (size_t i = 0; i < std::size(body); ++i) canvas.line(body[i], body[(i + 1) % std::size(body)], 2);
  canvas.thinLine(turned(17, -8), turned(17, 8));
  canvas.disc(turned(4, 0), 6);
  canvas.disc(turned(4, 0), 4.5f, false);
  canvas.disc(turned(4, 0), 2);
}

struct Reading {
  char digits[4];
  const char* unit;
};

void drawInstrument(const Canvas& canvas, const int center, const int top, const char* label, const Reading* readings,
                    const int count) {
  constexpr int HEIGHT = 30;
  constexpr int UNIT_GAP = 4;
  constexpr int GAP = 8;
  canvas.centered(LABEL_FONT, center, top + 28, label, 1);
  int width = (count - 1) * GAP;
  for (int i = 0; i < count; ++i) {
    width += digitsWidth(readings[i].digits, HEIGHT) + UNIT_GAP + canvas.textWidth(BOLD_FONT, readings[i].unit);
  }
  int x = center - width / 2;
  for (int i = 0; i < count; ++i) {
    drawDigits(canvas, readings[i].digits, x, top + 40, HEIGHT);
    x += digitsWidth(readings[i].digits, HEIGHT) + UNIT_GAP;
    canvas.text(BOLD_FONT, x, top + 71, readings[i].unit);
    x += canvas.textWidth(BOLD_FONT, readings[i].unit) + GAP;
  }
}

void drawInstrument(const Canvas& canvas, const int center, const int top, const char* label, const int value,
                    const char* unit) {
  Reading reading{"--", ""};
  if (value > 0) {
    snprintf(reading.digits, sizeof(reading.digits), "%d", std::min(999, value));
    reading.unit = unit;
  }
  drawInstrument(canvas, center, top, label, &reading, 1);
}

// Hours and minutes; only hours from ten on, where minutes neither fit nor matter.
void drawDuration(const Canvas& canvas, const int center, const int top, const char* label, const int minutes) {
  const int hours = minutes < 600 ? minutes / 60 : std::min(999, (minutes + 30) / 60);
  if (hours == 0 || hours >= 10) {
    drawInstrument(canvas, center, top, label, hours == 0 ? minutes : hours,
                   hours == 0 ? tr(STR_SLEEP_MINUTES_UNIT) : tr(STR_SLEEP_HOURS_UNIT));
    return;
  }
  Reading readings[] = {{"", tr(STR_SLEEP_HOURS_UNIT)}, {"", tr(STR_SLEEP_MINUTES_UNIT)}};
  snprintf(readings[0].digits, sizeof(readings[0].digits), "%d", hours);
  snprintf(readings[1].digits, sizeof(readings[1].digits), "%02d", minutes % 60);
  drawInstrument(canvas, center, top, label, readings, 2);
}

void drawSpace(const Canvas& canvas, const Story& story) {
  const auto& facts = story.facts;
  drawHeader(canvas, story, tr(STR_SLEEP_MISSION_LOG));
  canvas.art(ChattySpace, ART_X, 46);
  canvas.art(ChattyDog, 174 - ChattyDog.width / 2, 200 - ChattyDog.height / 2);

  constexpr int BOOK_X = 414;
  canvas.centered(LABEL_FONT, BOOK_X, 82, tr(STR_SLEEP_NOW_READING), 1);
  canvas.cover(story, BOOK_X - COVER_WIDTH / 2, 94);
  const Title title = fitTitle(canvas, story.title, 172, TITLE_FONT, 2, BOLD_FONT, 3);
  int baseline = 326;
  for (const std::string& line : title.lines) {
    canvas.centered(title.font, BOOK_X, baseline, line.c_str());
    baseline += 21;
  }
  canvas.centered(TEXT_FONT, BOOK_X, baseline, canvas.cut(TEXT_FONT, story.author, 172).c_str());

  // The rocket stays clear of both planets.
  constexpr float FIRST_PAGE = 0.2f;
  constexpr float LAST_PAGE = 0.78f;
  const float rocket = FIRST_PAGE + (LAST_PAGE - FIRST_PAGE) * facts.bookPercent / 100;
  for (float t = 0.1f; t < rocket - 0.08f; t += 0.003f) {
    canvas.disc(flightPath(t), 1.4f);
    const Point below = besideFlightPath(t, 6);
    canvas.rect(static_cast<int>(below.x), static_cast<int>(below.y), 1, 1);
  }
  for (float t = rocket + 0.09f; t < 0.88f; t += 0.02f) canvas.disc(flightPath(t), 1.6f);
  for (int i = 0; i <= 20; ++i) {
    const float t = FIRST_PAGE + (LAST_PAGE - FIRST_PAGE) * i / 20;
    canvas.thinLine(besideFlightPath(t, 13), besideFlightPath(t, i % 5 == 0 ? 24 : 17));
    if (i == 5 || i == 10 || i == 15) {
      char percent[4];
      snprintf(percent, sizeof(percent), "%d", i * 5);
      const Point at = besideFlightPath(t, 37);
      canvas.centered(TEXT_FONT, static_cast<int>(at.x), static_cast<int>(at.y) + 6, percent);
    }
  }
  canvas.art(ChattyPlanets, ART_X, 440);
  drawRocket(canvas, flightPath(rocket), flightPath(rocket + 0.01f));
  char date[48];
  canvas.text(LABEL_FONT, 88, 556, tr(STR_SLEEP_START), 1);
  if (story.bookStart.day > 0) {
    formatDay(date, sizeof(date), story.bookStart);
    canvas.text(TEXT_FONT, 88, 577, date);
  }
  canvas.ending(LABEL_FONT, RIGHT, 526, tr(STR_SLEEP_FINISH), 1);
  if (story.bookFinish.day > 0) {
    char about[64];
    formatDay(date, sizeof(date), story.bookFinish);
    snprintf(about, sizeof(about), tr(STR_SLEEP_ABOUT), date);
    canvas.ending(TEXT_FONT, RIGHT, 547, about);
  }

  constexpr int TOP = 594;
  constexpr int ROW = 83;
  constexpr int MIDDLE[] = {107, 264, 421};
  canvas.frame(LEFT, TOP, RIGHT - LEFT, 172, 3, 13);
  canvas.frame(LEFT + 5, TOP + 5, RIGHT - LEFT - 10, 162, 1, 8);
  for (const int x : {185, 342}) canvas.rect(x, TOP + 5, 1, 162);
  canvas.rect(LEFT + 5, TOP + 86, RIGHT - LEFT - 10, 1);
  drawInstrument(canvas, MIDDLE[0], TOP, tr(STR_SLEEP_READ), facts.bookPercent, "%");
  drawDuration(canvas, MIDDLE[1], TOP, tr(STR_SLEEP_TIME_LEFT_LABEL),
               facts.secondsLeft > 0 ? static_cast<int>(readingFacts::roundTimeLeft(facts.secondsLeft) / 60) : 0);
  drawInstrument(canvas, MIDDLE[2], TOP, tr(STR_SLEEP_SPEED), std::min(99, (facts.speedBp + 50) / 100),
                 tr(STR_SLEEP_PER_HOUR));
  drawDuration(canvas, MIDDLE[0], TOP + ROW, tr(STR_SLEEP_SO_FAR_LABEL), static_cast<int>(facts.bookSeconds / 60));
  drawInstrument(canvas, MIDDLE[1], TOP + ROW, tr(STR_SLEEP_SITTINGS), facts.bookSittings, "");
  drawInstrument(canvas, MIDDLE[2], TOP + ROW, tr(STR_SLEEP_DAYS_IN_A_ROW_LABEL), facts.streakDays,
                 facts.streakMayBeLonger ? "+" : "");
}

// The dark part is black. The shape is the one seen from the northern half of the world.
void drawMoon(const Canvas& canvas, const Point center, const int radius, const float phase) {
  canvas.disc(center, radius);
  const float edge = std::cos(2 * static_cast<float>(M_PI) * phase);  // of the light, from 1 to -1
  const int inside = radius - 2;                                      // leaves an outline
  for (int y = -inside; y <= inside; ++y) {
    const float half = std::sqrt(static_cast<float>(inside * inside - y * y));
    const float from = phase < 0.5f ? edge * half : -half;
    const float to = phase < 0.5f ? half : -edge * half;
    const int width = static_cast<int>(std::lround(to - from));
    if (width > 0) canvas.rect(static_cast<int>(std::lround(center.x + from)), center.y + y, width, 1, false);
  }
}

const char* moonName(const float phase) {
  constexpr StrId NAMES[] = {StrId::STR_MOON_NEW,           StrId::STR_MOON_WAXING_CRESCENT,
                             StrId::STR_MOON_FIRST_QUARTER, StrId::STR_MOON_WAXING_GIBBOUS,
                             StrId::STR_MOON_FULL,          StrId::STR_MOON_WANING_GIBBOUS,
                             StrId::STR_MOON_LAST_QUARTER,  StrId::STR_MOON_WANING_CRESCENT};
  return I18N.get(NAMES[static_cast<int>(phase * 8 + 0.5f) % 8]);
}

// Label, dots above all but the first, and a value ending at the right edge.
class Rows {
 public:
  Rows(const Canvas& canvas, const int x, const int y, const int step) : canvas(canvas), x(x), y(y), step(step) {}

  void add(const char* label, const char* value) {
    if (any) canvas.dots(x, y - step * 3 / 4, RIGHT - x);
    const int start = canvas.ending(BOLD_FONT, RIGHT, y, value);
    canvas.text(TEXT_FONT, x, y, canvas.cut(TEXT_FONT, label, start - x - 6).c_str());
    y += step;
    any = true;
  }

 private:
  const Canvas& canvas;
  const int x;
  int y;
  const int step;
  bool any = false;
};

void drawNewspaper(const Canvas& canvas, const Story& story) {
  const auto& facts = story.facts;
  const auto rule = [&canvas](const int y, const int thickness) { canvas.rect(LEFT, y, RIGHT - LEFT, thickness); };
  rule(28, 1);
  canvas.art(ChattyMasthead, CENTER - ChattyMasthead.width / 2, 40);
  rule(111, 3);
  rule(117, 1);
  char text[256];
  char part[96];
  formatDate(part, sizeof(part), story, tr(STR_SLEEP_FULL_WEEKDAYS), tr(STR_SLEEP_MONTHS));
  snprintf(text, sizeof(text), "%s %d, %s", part, story.today.year, story.time);
  canvas.centered(TEXT_FONT, CENTER, 137, text);
  rule(147, 1);

  snprintf(text, sizeof(text), tr(STR_SLEEP_PERCENT_THROUGH), facts.bookPercent);
  canvas.text(BIG_FONT, LEFT, 186, text);
  const Title title = fitTitle(canvas, story.title, RIGHT - LEFT, BIG_FONT, 2, TITLE_FONT, 2);
  const int titleLine = title.font == BIG_FONT ? 36 : 27;
  int y = 186;
  for (const std::string& line : title.lines) {
    y += titleLine;
    canvas.text(title.font, LEFT, y, line.c_str());
  }

  const int coverY = y + 20;
  constexpr int STORY_X = LEFT + COVER_WIDTH + 22;
  canvas.cover(story, LEFT, coverY);
  const int authorY = coverY + COVER_HEIGHT + 24;
  canvas.text(TEXT_FONT, LEFT, authorY, canvas.cut(TEXT_FONT, story.author, RIGHT - LEFT).c_str());

  const int storyEnd = authorY - 24;
  y = coverY + 15;
  const auto paragraph = [&](const char* words) {
    constexpr int LINE = 25;
    const auto lines = canvas.wrap(TEXT_FONT, words, RIGHT - STORY_X, 4);
    if (y + LINE * (static_cast<int>(lines.size()) - 1) > storyEnd) return;
    for (const std::string& line : lines) {
      canvas.text(TEXT_FONT, STORY_X, y, line.c_str());
      y += LINE;
    }
    y += 12;
  };
  char duration[32];
  char date[48];
  if (facts.bookSittings > 0) {
    factText::duration(duration, sizeof(duration), facts.bookSeconds);
    formatDay(date, sizeof(date), story.bookStart);
    if (facts.bookSittings == 1) {
      snprintf(text, sizeof(text), tr(STR_SLEEP_NEWS_SO_FAR_ONE), duration, date);
    } else {
      snprintf(text, sizeof(text), tr(STR_SLEEP_NEWS_SO_FAR), duration, facts.bookSittings, date);
    }
    paragraph(text);
  } else if (facts.weekSeconds > 0) {
    factText::duration(duration, sizeof(duration), facts.weekSeconds);
    snprintf(text, sizeof(text), tr(STR_SLEEP_NEWS_WEEK), duration);
    paragraph(text);
  }
  if (facts.secondsLeft > 0) {
    factText::duration(duration, sizeof(duration), readingFacts::roundTimeLeft(facts.secondsLeft));
    const int length = facts.speedBp >= 50 ? snprintf(text, sizeof(text), tr(STR_SLEEP_NEWS_LEFT_AT_SPEED),
                                                      std::min(99, (facts.speedBp + 50) / 100), duration)
                                           : snprintf(text, sizeof(text), tr(STR_SLEEP_NEWS_LEFT), duration);
    if (story.bookFinish.day > 0 && length > 0 && length < static_cast<int>(sizeof(text)) - 1) {
      formatDay(date, sizeof(date), story.bookFinish);
      snprintf(part, sizeof(part), tr(STR_SLEEP_NEWS_FINISH), date);
      snprintf(text + length, sizeof(text) - length, " %s", part);
    }
    paragraph(text);
  }
  if (facts.has(Fact::LongestSitting)) {
    factText::duration(duration, sizeof(duration), facts.longestSeconds);
    snprintf(text, sizeof(text), tr(STR_SLEEP_NEWS_LONGEST), duration);
    paragraph(text);
  }

  constexpr int INSIDE = 532;
  rule(INSIDE - 4, 2);
  rule(INSIDE, 1);
  canvas.text(LABEL_FONT, LEFT, INSIDE + 24, tr(STR_SLEEP_LAST_7_DAYS_MINUTES), 1);
  constexpr int BASELINE = 666;
  constexpr uint32_t HIGHEST = 66;
  const uint32_t most = std::max<uint32_t>(HIGHEST * 60, *std::max_element(facts.daySeconds, facts.daySeconds + 7));
  for (int day = 0; day < 7; ++day) {
    const uint32_t seconds = facts.daySeconds[6 - day];
    const int minutes = static_cast<int>(seconds / 60);
    const int x = LEFT + 1 + day * 40;
    const int height = minutes > 0 ? std::max(3, static_cast<int>(seconds * HIGHEST / most)) : 0;
    if (day == 6) {
      canvas.rect(x, BASELINE - height, 30, height);
    } else if (height > 0) {
      canvas.frame(x, BASELINE - height, 30, height, 2, 0);
      for (int line = BASELINE - 5; line > BASELINE - height + 3; line -= 5) canvas.rect(x + 4, line, 22, 1);
    }
    snprintf(text, sizeof(text), "%d", minutes);
    canvas.centered(TEXT_FONT, x + 15, BASELINE - height - 6, text);
    weekdayName(part, sizeof(part), story, day);
    canvas.centered(LABEL_FONT, x + 15, BASELINE + 20, part);
  }
  canvas.rect(LEFT, BASELINE, 272, 2);
  if (facts.weekSeconds > 0) {
    formatWeek(text, sizeof(text), facts);
    canvas.text(BOLD_FONT, LEFT, BASELINE + 44, canvas.cut(BOLD_FONT, text, 276).c_str());
  }

  constexpr int ALSO_X = 328;
  canvas.rect(314, INSIDE + 12, 1, 170);
  canvas.text(LABEL_FONT, ALSO_X, INSIDE + 24, tr(STR_SLEEP_ALSO), 1);
  Rows rows(canvas, ALSO_X, INSIDE + 50, 26);
  if (facts.streakDays > 1) {
    formatStreak(part, sizeof(part), facts);
    rows.add(tr(STR_STATS_DAYS_IN_A_ROW), part);
  }
  if (facts.has(Fact::FavouriteHour)) {
    factText::hour(part, sizeof(part), facts.favouriteHour);
    rows.add(tr(STR_SLEEP_USUAL_TIME), part);
  }
  if (facts.daySeconds[0] >= 60) {
    factText::duration(part, sizeof(part), facts.daySeconds[0]);
    rows.add(tr(STR_STATS_TODAY), part);
  }
  if (facts.openBooks > 1) {
    snprintf(part, sizeof(part), tr(STR_SLEEP_FACT_BOOKS_TITLE), facts.openBooks);
    rows.add(tr(STR_SLEEP_FACT_BOOKS), part);
  }
  drawMoon(canvas, {340, INSIDE + 167}, 11, story.moon);
  canvas.text(TEXT_FONT, 360, INSIDE + 173, canvas.cut(TEXT_FONT, moonName(story.moon), RIGHT - 360).c_str());

  rule(721, 1);
  canvas.art(ChattyDogSmall, LEFT + 2, 727);
  canvas.text(TITLE_FONT, 112, 764, tr(STR_SLEEP_NEWS_WRITER));
}

void drawProgress(const Canvas& canvas, const int x, const int y, const int width, const int percent) {
  canvas.frame(x, y, width, 8, 1, 4);
  canvas.rect(x + 2, y + 2, (width - 4) * percent / 100, 4);
}

void drawStar(const Canvas& canvas, const int x, const int y, const int radius) {
  for (int dy = -radius; dy <= radius; ++dy) {
    const float side = 1 - std::sqrt(static_cast<float>(std::abs(dy)) / radius);
    const int half = static_cast<int>(side * side * radius);
    canvas.rect(x - half, y + dy, 2 * half + 1, 1);
  }
}

// A round clock for all 24 hours, midnight at the top, with a bar for each hour that has reading.
constexpr Point DIAL{CENTER, 264};
constexpr int DIAL_RADIUS = 186;

Point onDial(const float hour, const float radius) {
  const float angle = hour * static_cast<float>(M_PI) / 12;
  return {DIAL.x + radius * std::sin(angle), DIAL.y - radius * std::cos(angle)};
}

void drawHourBar(const Canvas& canvas, const int hour, const float height, const bool filled) {
  constexpr float INSIDE = 125;
  constexpr int STEPS = 4;
  const float outside = INSIDE + height;
  const auto sector = [&](const float inset, const bool black) {
    const float from = hour + 0.11f + inset / 40;
    const float to = hour + 0.89f - inset / 40;
    Point points[2 * STEPS + 2];
    for (int i = 0; i <= STEPS; ++i) {
      const float at = from + (to - from) * i / STEPS;
      points[i] = onDial(at, INSIDE + inset);
      points[2 * STEPS + 1 - i] = onDial(at, outside - inset);
    }
    canvas.polygon(points, std::size(points), black);
  };
  sector(0, true);
  if (filled) return;
  sector(1.5f, false);
  for (float radius = INSIDE + 5; radius < outside - 3; radius += 5) {
    canvas.thinLine(onDial(hour + 0.19f, radius), onDial(hour + 0.5f, radius));
    canvas.thinLine(onDial(hour + 0.5f, radius), onDial(hour + 0.81f, radius));
  }
}

void drawDial(const Canvas& canvas, const readingFacts::Summary& facts) {
  canvas.disc(DIAL, DIAL_RADIUS);
  canvas.disc(DIAL, DIAL_RADIUS - 2, false);
  for (int i = 0; i < 96; ++i) {
    canvas.thinLine(onDial(i / 4.0f, DIAL_RADIUS), onDial(i / 4.0f, DIAL_RADIUS + (i % 24 == 0  ? 11
                                                                                   : i % 4 == 0 ? 7
                                                                                                : 3)));
  }
  for (const int radius : {144, 164}) {
    for (int i = 0; i < 168; ++i) {
      const Point at = onDial(i / 7.0f, static_cast<float>(radius));
      canvas.rect(static_cast<int>(std::lround(at.x)), static_cast<int>(std::lround(at.y)), 1, 1);
    }
  }
  constexpr uint32_t HIGHEST = 54;
  const uint32_t most = std::max<uint32_t>(60, facts.hourSeconds[facts.favouriteHour]);
  for (int hour = 0; hour < 24; ++hour) {
    const uint32_t seconds = facts.hourSeconds[hour];
    if (seconds < 60) continue;
    const float height = std::max(6.0f, static_cast<float>(seconds) * HIGHEST / most);
    drawHourBar(canvas, hour, height, hour == facts.favouriteHour);
  }
  canvas.disc(DIAL, 119);
  canvas.disc(DIAL, 116.5f, false);
  canvas.art(ChattyDog, CENTER - ChattyDog.width / 2, static_cast<int>(DIAL.y) - ChattyDog.height / 2);
  canvas.centered(BOLD_FONT, CENTER, 70, "0");
  canvas.centered(BOLD_FONT, CENTER, 480, "12");
  canvas.centered(BOLD_FONT, CENTER + 210, static_cast<int>(DIAL.y) + 6, "6");
  canvas.centered(BOLD_FONT, CENTER - 212, static_cast<int>(DIAL.y) + 6, "18");
}

void drawClock(const Canvas& canvas, const Story& story) {
  const auto& facts = story.facts;
  drawHeader(canvas, story, tr(STR_SLEEP_WHEN_YOU_READ));
  drawDial(canvas, facts);

  // One fact in each corner around the dial.
  constexpr int CORNER = 90;
  char text[96];
  drawMoon(canvas, {LEFT + 21, 82}, 20, story.moon);
  int y = 124;
  for (const std::string& line : canvas.wrap(TEXT_FONT, moonName(story.moon), CORNER, 2)) {
    canvas.text(TEXT_FONT, LEFT, y, line.c_str());
    y += 20;
  }
  const auto corner = [&](const int baseline, const bool right, const char* value, const char* label) {
    const std::string name = canvas.cut(TEXT_FONT, label, CORNER);
    if (right) {
      canvas.ending(BOLD_FONT, RIGHT, baseline, value);
      canvas.ending(TEXT_FONT, RIGHT, baseline + 20, name.c_str());
    } else {
      canvas.text(BOLD_FONT, LEFT, baseline, value);
      canvas.text(TEXT_FONT, LEFT, baseline + 20, name.c_str());
    }
  };
  if (story.battery > 0) {
    const int percent = std::min<int>(100, story.battery);
    canvas.frame(RIGHT - 28, 72, 25, 13, 2, 2);
    canvas.rect(RIGHT - 3, 76, 3, 5);
    canvas.rect(RIGHT - 25, 75, std::max(1, 19 * percent / 100), 7);
    snprintf(text, sizeof(text), "%d%%", percent);
    corner(104, true, text, tr(STR_BATTERY));
  }
  if (facts.openBooks > 1) {
    snprintf(text, sizeof(text), tr(STR_SLEEP_FACT_BOOKS_TITLE), facts.openBooks);
    corner(446, false, text, tr(STR_SLEEP_FACT_BOOKS));
  }
  if (facts.has(Fact::LongestSitting)) {
    factText::duration(text, sizeof(text), facts.longestSeconds);
    corner(446, true, text, tr(STR_SLEEP_LONGEST));
  }

  char hour[24];
  factText::hour(hour, sizeof(hour), facts.favouriteHour);
  snprintf(text, sizeof(text), tr(STR_SLEEP_MOSTLY_AROUND), hour);
  const bool fits = canvas.textWidth(BIG_FONT, text) <= RIGHT - LEFT;
  canvas.centered(fits ? BIG_FONT : TITLE_FONT, CENTER, 522, text);

  constexpr int COVER_Y = 558;
  constexpr int BOOK_X = LEFT + COVER_WIDTH + 22;
  canvas.rect(LEFT, 542, RIGHT - LEFT, 2);
  canvas.cover(story, LEFT, COVER_Y);
  snprintf(text, sizeof(text), "%d%%", facts.bookPercent);
  const int titleEnd = canvas.ending(BOLD_FONT, RIGHT, COVER_Y + 19, text) - 14;
  const Title title = fitTitle(canvas, story.title, titleEnd - BOOK_X, TITLE_FONT, 2, BOLD_FONT, 3);
  y = COVER_Y + 19;
  for (const std::string& line : title.lines) {
    canvas.text(title.font, BOOK_X, y, line.c_str());
    y += title.font == TITLE_FONT ? 24 : 21;
  }
  canvas.text(TEXT_FONT, BOOK_X, y, canvas.cut(TEXT_FONT, story.author, RIGHT - BOOK_X).c_str());
  drawProgress(canvas, BOOK_X, y + 11, RIGHT - BOOK_X, facts.bookPercent);

  Rows rows(canvas, BOOK_X, y + 41, 23);
  if (facts.bookSeconds > 0) {
    factText::duration(text, sizeof(text), facts.bookSeconds);
    rows.add(tr(STR_SLEEP_SO_FAR), text);
  }
  if (facts.secondsLeft > 0) {
    formatTimeLeft(text, sizeof(text), facts.secondsLeft);
    rows.add(tr(STR_SLEEP_TIME_LEFT), text);
  }
  if (story.bookFinish.day > 0) {
    char date[48];
    formatDay(date, sizeof(date), story.bookFinish);
    snprintf(text, sizeof(text), tr(STR_SLEEP_ABOUT_TIME), date);
    rows.add(tr(STR_SLEEP_FINISH_DATE), text);
  }
  if (facts.weekSeconds > 0) {
    factText::duration(text, sizeof(text), facts.weekSeconds);
    rows.add(tr(STR_STATS_LAST_7_DAYS), text);
  }
}

constexpr int STREET = 616;
constexpr int BUILDING_WIDTH = 31;
constexpr int MAX_FLOORS = 10;

int buildingX(const int column) { return LEFT + column * 339 / 10; }

// Returns the top of its walls. The roof goes up to 14 pixels higher.
int drawBuilding(const Canvas& canvas, const int column, const int windows) {
  constexpr int FLOOR = 17;
  const int extra = column * 5 % 3 == 0 ? 2 : 1;  // some are a little taller than their windows need
  const int floors = std::clamp((windows + 2) / 3 + extra, 2, MAX_FLOORS);
  const int top = STREET - floors * FLOOR - 8;
  const int x = buildingX(column);
  const int middle = x + BUILDING_WIDTH / 2;
  const int line = column >= 7 ? 2 : 1;  // the last 7 days stand out
  switch (column % 4) {
    case 0:  // antenna
      canvas.rect(middle, top - 13, 1, 13);
      canvas.rect(middle - 1, top - 14, 3, 3);
      break;
    case 1:  // flat
      canvas.rect(x + 7, top - 7, BUILDING_WIDTH - 14, 8, false);
      canvas.frame(x + 7, top - 7, BUILDING_WIDTH - 14, 8, line, 0);
      break;
    case 2:  // gable
      for (int i = 0; i < line; ++i) {
        const Point ridge{static_cast<float>(middle), static_cast<float>(top - 11 + i)};
        canvas.thinLine({static_cast<float>(x + 2), static_cast<float>(top + i)}, ridge);
        canvas.thinLine(ridge, {static_cast<float>(x + BUILDING_WIDTH - 3), static_cast<float>(top + i)});
      }
      break;
    default:  // tower
      canvas.rect(x + 8, top - 8, 10, 9, false);
      canvas.frame(x + 8, top - 8, 10, 9, line, 0);
      canvas.thinLine({static_cast<float>(x + 8), static_cast<float>(top - 8)},
                      {static_cast<float>(x + 13), static_cast<float>(top - 13)});
      canvas.thinLine({static_cast<float>(x + 13), static_cast<float>(top - 13)},
                      {static_cast<float>(x + 17), static_cast<float>(top - 8)});
      break;
  }
  canvas.rect(x, top, BUILDING_WIDTH, STREET - top, false);
  canvas.frame(x, top, BUILDING_WIDTH, STREET - top, line, 0);
  for (int i = 0; i < floors * 3; ++i) {
    const int windowX = x + 5 + i % 3 * 8;
    const int windowY = STREET - 14 - i / 3 * FLOOR;
    if (i < windows) {
      canvas.rect(windowX, windowY, 6, 9);
    } else {
      canvas.frame(windowX, windowY, 6, 9, 1, 0);
    }
  }
  return top;
}

constexpr int BILLBOARD_WIDTH = 156;

// The current book, on legs that end behind the houses.
void drawBillboard(const Canvas& canvas, const Story& story, const int left) {
  constexpr int TOP = 64;
  const int middle = left + BILLBOARD_WIDTH / 2;
  const Title title = fitTitle(canvas, story.title, BILLBOARD_WIDTH - 18, TITLE_FONT, 1, BOLD_FONT, 3);
  const int titleY = 321;
  const int percentY = titleY + 21 * static_cast<int>(title.lines.size());
  const int bottom = percentY + 28;
  for (int y = bottom + 24; y + 50 < STREET - 66; y += 62) {
    for (const int from : {left + 27, left + BILLBOARD_WIDTH - 28}) {
      const int to = 2 * middle - from;
      canvas.thinLine({static_cast<float>(from), static_cast<float>(y)},
                      {static_cast<float>(to), static_cast<float>(y + 50)});
    }
    canvas.rect(left + 27, y + 50, BILLBOARD_WIDTH - 54, 1);
  }
  for (const int x : {left + 26, left + BILLBOARD_WIDTH - 28}) canvas.rect(x, bottom, 2, STREET - bottom);

  canvas.frame(left, TOP, BILLBOARD_WIDTH, bottom - TOP, 2, 4);
  canvas.frame(left + 5, TOP + 5, BILLBOARD_WIDTH - 10, bottom - TOP - 10, 1, 2);
  for (int i = 0; i < 4; ++i) {  // lamps
    const int x = left + 24 + i * 36;
    canvas.rect(x, TOP - 8, 1, 8);
    canvas.rect(x, TOP - 8, 6, 1);
    for (int row = 0; row < 5; ++row) canvas.rect(x + 5 - row / 2, TOP - 8 + row, 8 + row / 2 * 2, 1);
  }
  canvas.centered(LABEL_FONT, middle, TOP + 25, tr(STR_SLEEP_NOW_READING), 1);
  canvas.cover(story, middle - COVER_WIDTH / 2, TOP + 34);
  int y = titleY;
  for (const std::string& line : title.lines) {
    canvas.centered(title.font, middle, y, line.c_str());
    y += 21;
  }
  char read[32];
  snprintf(read, sizeof(read), tr(STR_SLEEP_PERCENT_READ), story.facts.bookPercent);
  canvas.centered(BOLD_FONT, middle, percentY, read);
  drawProgress(canvas, left + 18, percentY + 9, BILLBOARD_WIDTH - 36, story.facts.bookPercent);
}

// A house for each of the last 14 days, today last. The saucer lights up the best one.
void drawCity(const Canvas& canvas, const Story& story) {
  constexpr int DAYS = readingFacts::Summary::DAYS;
  const auto& facts = story.facts;
  drawHeader(canvas, story, tr(STR_SLEEP_LAST_14_DAYS));

  const int bestAge =
      static_cast<int>(std::max_element(facts.daySeconds, std::end(facts.daySeconds)) - facts.daySeconds);
  const uint32_t most = facts.daySeconds[bestAge];
  const int best = DAYS - 1 - bestAge;
  // Five minutes a window, or more when the best day would not fit.
  uint32_t windowMinutes = 5;
  while (most / 60 > windowMinutes * (MAX_FLOORS - 1) * 3) windowMinutes += 5;

  // The billboard stands on the side away from the best day.
  const bool mirrored = best < DAYS / 2;
  const auto side = [mirrored](const int x) { return mirrored ? CANVAS_WIDTH - x : x; };
  constexpr int BILLBOARD_X = 38;
  drawBillboard(canvas, story, mirrored ? CANVAS_WIDTH - BILLBOARD_X - BILLBOARD_WIDTH : BILLBOARD_X);
  constexpr int STARS[][3] = {{250, 82, 7}, {330, 76, 5}, {212, 150, 5}, {498, 180, 5}, {212, 236, 6}};
  for (const auto& star : STARS) drawStar(canvas, side(star[0]), star[1], star[2]);
  constexpr int DOTS[][2] = {{280, 112}, {222, 110}, {300, 92}, {490, 140}, {420, 76}, {208, 340}, {214, 192}};
  for (const auto& dot : DOTS) canvas.rect(side(dot[0]), dot[1], 2, 2);
  drawMoon(canvas, {static_cast<float>(side(470)), 90}, 22, story.moon);

  int bestTop = STREET;
  char text[96];
  for (int column = 0; column < DAYS; ++column) {
    const uint32_t seconds = facts.daySeconds[DAYS - 1 - column];
    const int windows =
        seconds < 60 ? 0 : std::max(1, static_cast<int>((seconds + windowMinutes * 30) / (windowMinutes * 60)));
    const int top = drawBuilding(canvas, column, windows);
    if (column == best) bestTop = top;
    weekdayName(text, sizeof(text), story, column);
    canvas.centered(LABEL_FONT, buildingX(column) + BUILDING_WIDTH / 2, STREET + 20, text);
  }
  canvas.rect(ART_X, STREET - 1, CANVAS_WIDTH - 2 * ART_X, 2);

  const int bestX = buildingX(best) + BUILDING_WIDTH / 2;
  const int saucerX = mirrored ? std::clamp(bestX, 131, 220) : std::clamp(bestX, 308, 397);
  constexpr int SAUCER_Y = 125;
  canvas.art(ChattySaucer, saucerX - ChattySaucer.width / 2, SAUCER_Y);
  for (const int edge : {-1, 1}) {
    const Point from{static_cast<float>(saucerX + edge * 38), 324};
    const Point to{static_cast<float>(bestX + edge * 19), static_cast<float>(bestTop - 4)};
    const float length = distance(from, to);
    for (float at = 0; at < length; at += 12) {
      const float end = std::min(length, at + 7);
      canvas.thinLine({from.x + (to.x - from.x) * at / length, from.y + (to.y - from.y) * at / length},
                      {from.x + (to.x - from.x) * end / length, from.y + (to.y - from.y) * end / length});
    }
  }

  char value[48];
  factText::duration(value, sizeof(value), facts.twoWeeksSeconds);
  const int total = canvas.ending(BOLD_FONT, RIGHT, 664, value);
  snprintf(text, sizeof(text), tr(STR_SLEEP_WINDOW_MINUTES), static_cast<int>(windowMinutes));
  canvas.text(TEXT_FONT, LEFT, 664, canvas.cut(TEXT_FONT, text, total - LEFT - 10).c_str());
  canvas.rect(LEFT, 678, RIGHT - LEFT, 2);

  constexpr int CELL = (RIGHT - LEFT) / 4;
  int cell = LEFT;
  const auto fact = [&](const char* shown, const char* label) {
    if (cell > LEFT) canvas.rect(cell, 698, 1, 52);
    const int middle = cell + CELL / 2;
    canvas.centered(BOLD_FONT, middle, 720, shown);
    canvas.centered(TEXT_FONT, middle, 745, canvas.cut(TEXT_FONT, label, CELL - 8).c_str());
    cell += CELL;
  };
  const auto time = [&](const uint32_t seconds) {
    if (seconds > 0) {
      factText::duration(value, sizeof(value), seconds);
    } else {
      snprintf(value, sizeof(value), "--");
    }
    return value;
  };
  factText::duration(value, sizeof(value), facts.weekSeconds);
  fact(value, tr(STR_STATS_LAST_7_DAYS));
  char weekday[16];
  factText::nthWord(weekday, sizeof(weekday), tr(STR_STATS_WEEKDAYS), (story.weekday + 1 + best) % 7);
  snprintf(text, sizeof(text), tr(STR_SLEEP_BEST_DAY), weekday);
  fact(time(most), text);
  formatStreak(value, sizeof(value), facts);
  fact(value, tr(STR_STATS_DAYS_IN_A_ROW));
  fact(time(facts.secondsLeft > 0 ? readingFacts::roundTimeLeft(facts.secondsLeft) : 0), tr(STR_SLEEP_TIME_LEFT));
}

talkingDog::Date dateOf(const int64_t unixTime, struct tm& local) {
  const auto time = static_cast<time_t>(unixTime);
  localtime_r(&time, &local);
  return {static_cast<int16_t>(local.tm_year + 1900), static_cast<int8_t>(local.tm_mon),
          static_cast<int8_t>(local.tm_mday)};
}

bool canShow(const Scene scene, const Story& story) {
  if (scene == Scene::Tv) return true;
  if (story.title.empty()) return false;
  if (scene == Scene::Space) return true;
  // The pages of the others would be mostly empty.
  const auto& facts = story.facts;
  if (story.today.day == 0) return false;
  if (scene == Scene::Clock) return facts.has(Fact::FavouriteHour);
  if (scene == Scene::City) {
    return facts.twoWeeksSeconds > 0 && std::count_if(facts.daySeconds, std::end(facts.daySeconds),
                                                      [](const uint32_t seconds) { return seconds >= 60; }) >= 3;
  }
  return facts.bookSittings > 0 || facts.secondsLeft > 0 || facts.weekSeconds > 0;
}
}  // namespace

Story talkingDog::prepare(const std::function<void()>& beforeCover) {
  Story story;
  auto& facts = story.facts;
  const int64_t now = readingSessionLog::clockNow();
  struct tm local;
  if (now > 0) {
    story.today = dateOf(now, local);
    story.weekday = static_cast<int8_t>(local.tm_wday);
    factText::time(story.time, sizeof(story.time), local.tm_hour, local.tm_min);
    story.moon = moonPhase(now);
  }

  [[maybe_unused]] const unsigned long started = millis();
  std::string lastPath;
  {
    constexpr size_t MAX_SESSIONS = 256;  // 6 KB, freed before anything is drawn
    const auto sessions = makeUniqueNoThrow<readingFacts::Session[]>(MAX_SESSIONS);
    if (sessions) {
      auto recent = readingSessionLog::readRecent(sessions.get(), MAX_SESSIONS);
      facts = readingFacts::summarize(sessions.get(), recent.count, now, recent.complete);
      // A newest session with a time in the future is not the one summarized.
      if (recent.lastBook == facts.book) lastPath = std::move(recent.lastPath);
    } else {
      LOG_ERR("SLP", "OOM: reading sessions");
    }
  }
  std::string path;
  for (const RecentBook& book : RECENT_BOOKS.getBooks()) {
    facts.addBook(loadBookProgress(book.path));
    // The first one that counts is the book shown.
    if (facts.openBooks != 1 || !path.empty()) continue;
    path = book.path;
    story.title = book.title.empty() ? book.path.substr(book.path.find_last_of('/') + 1) : book.title;
    story.author = book.author;
  }
  // Only facts about the book shown.
  if (path.empty() || path != lastPath) facts.clearBook();
  if (facts.bookStart > 0) story.bookStart = dateOf(facts.bookStart, local);
  if (facts.finishDays > 0) story.bookFinish = dateOf(now + facts.finishDays * 86400LL, local);

  constexpr int SCENES = static_cast<int>(Scene::Count);
  for (int i = 1; i <= SCENES; ++i) {
    story.scene = static_cast<Scene>((APP_STATE.lastSleepScene + i) % SCENES);
    if (canShow(story.scene, story)) break;
  }
  uint16_t battery = 0;
  if (story.scene == Scene::Clock && powerManager.readBatteryPercentage(battery)) {
    story.battery = static_cast<uint8_t>(battery);
  }
  const auto lastFact = static_cast<Fact>(APP_STATE.lastSleepFact);
  story.fact = story.scene == Scene::Tv ? facts.pick(esp_random(), lastFact) : lastFact;
  // Saved, so that neither comes twice in a row.
  if (story.scene != static_cast<Scene>(APP_STATE.lastSleepScene) || story.fact != lastFact) {
    APP_STATE.lastSleepScene = static_cast<uint8_t>(story.scene);
    APP_STATE.lastSleepFact = static_cast<uint8_t>(story.fact);
    APP_STATE.saveToFile();
  }
  LOG_DBG("SLP", "Scene %u, %u facts in %lu ms", static_cast<unsigned>(story.scene),
          static_cast<unsigned>(facts.factCount), millis() - started);
  if (!path.empty()) {
    [[maybe_unused]] const unsigned long coverStarted = millis();
    story.cover = bookCover::prepare(path, COVER_HEIGHT, beforeCover);
    LOG_DBG("SLP", "Cover in %lu ms, %u bytes of stack never used", millis() - coverStarted,
            static_cast<unsigned>(uxTaskGetStackHighWaterMark(nullptr)));
  }
  return story;
}

void talkingDog::draw(GfxRenderer& renderer, const Story& story) {
  addFonts(renderer);
  const Canvas canvas(renderer);
  switch (story.scene) {
    case Scene::Space:
      return drawSpace(canvas, story);
    case Scene::Newspaper:
      return drawNewspaper(canvas, story);
    case Scene::Clock:
      return drawClock(canvas, story);
    case Scene::City:
      return drawCity(canvas, story);
    default:
      return drawTv(canvas, story);
  }
}
