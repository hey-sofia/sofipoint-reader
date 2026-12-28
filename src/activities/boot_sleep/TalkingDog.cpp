#include "TalkingDog.h"

#include <Arduino.h>
#include <GfxRenderer.h>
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

#include "CrossPointSettings.h"
#include "CrossPointState.h"
#include "RecentBooksStore.h"
#include "fontIds.h"
#include "images/ChattyDogArt.h"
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
  snprintf(headline, size, "%s", tr(STR_SLEEP_FACT_NONE_TITLE));
  return tr(STR_SLEEP_FACT_NONE);
}

using readingFacts::Fact;
using talkingDog::Scene;
using talkingDog::Story;

#if FREEINK_DEVICE_METALIO_EINK4_PLUS
// The dog's fonts would come out small on this scaled screen.
constexpr int TITLE_FONT = UI_12_FONT_ID;
constexpr int TEXT_FONT = UI_12_FONT_ID;
constexpr int LABEL_FONT = UI_10_FONT_ID;
void addFonts(GfxRenderer&) {}
#else
constexpr int TITLE_FONT = 0x0d060001;
constexpr int TEXT_FONT = 0x0d060002;
constexpr int LABEL_FONT = 0x0d060003;
const EpdFont titleFont(&dog_title_19);
const EpdFont textFont(&dog_text_11);
const EpdFont labelFont(&dog_label_9);

// Only here, so that no memory goes to them while reading.
void addFonts(GfxRenderer& renderer) {
  renderer.insertFont(TITLE_FONT, EpdFontFamily(19, &titleFont));
  renderer.insertFont(TEXT_FONT, EpdFontFamily(11, &textFont));
  renderer.insertFont(LABEL_FONT, EpdFontFamily(9, &labelFont));
  for (const int font : {TITLE_FONT, TEXT_FONT, LABEL_FONT}) renderer.setGlyphFallbackFont(font, UI_12_FONT_ID);
}
#endif

// Both scenes are laid out on the X3's 528x792 screen. On others they keep their size and are
// centered. The outer 24 pixels left and right stay empty, so they also fit the X4's 480 pixels.
constexpr int CANVAS_WIDTH = 528;
constexpr int CANVAS_HEIGHT = 792;
constexpr int CENTER = CANVAS_WIDTH / 2;
constexpr int ART_X = 24;
constexpr int LEFT = 32;
constexpr int RIGHT = CANVAS_WIDTH - LEFT;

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

  void pill(const int x, const int y, const int width, const int height) const {
    renderer.fillRoundedRect(left + x, top + y, width, height, height / 2, Color::Black);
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
    int xs[MAX_POINTS];
    int ys[MAX_POINTS];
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

  // All text is placed by the middle of its line.
  void text(const int font, const int x, const int middleY, const char* text, const int8_t tracking = 0,
            const bool black = true) const {
    renderer.drawText(font, left + x, top + middleY - renderer.getLineHeight(font) / 2, text, black,
                      EpdFontFamily::REGULAR, BidiUtils::BidiBaseDir::AUTO, tracking);
  }

  void centered(const int font, const int centerX, const int middleY, const char* line, const int8_t tracking = 0,
                const bool black = true) const {
    text(font, centerX - textWidth(font, line, tracking) / 2, middleY, line, tracking, black);
  }

  // Wraps to at most two lines around middleY.
  void sentence(const int middleY, const char* sentence) const {
    constexpr int LINE = 27;
    constexpr int EVEN_WIDTH = 380;
    auto lines = renderer.wrappedText(TEXT_FONT, sentence, RIGHT - LEFT, 2);
    if (lines.size() == 2) {
      // Narrower, so that the second line gets more than a word, unless that takes a third.
      auto even = renderer.wrappedText(TEXT_FONT, sentence, EVEN_WIDTH, 3);
      if (even.size() == 2) lines = std::move(even);
    }
    int y = middleY - LINE * (static_cast<int>(lines.size()) - 1) / 2;
    for (const std::string& line : lines) {
      centered(TEXT_FONT, CENTER, y, line.c_str());
      y += LINE;
    }
  }

 private:
  const GfxRenderer& renderer;
  const int left;
  const int top;
};

// Copies the n-th of the words in a translated list such as "JAN FEB MAR".
void copyWord(char* out, const size_t size, const char* words, int n) {
  while (n > 0 && *words) {
    if (*words++ == ' ') --n;
  }
  const size_t length = std::min(strcspn(words, " "), size - 1);
  memcpy(out, words, length);
  out[length] = '\0';
}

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

void drawBroadcast(const Canvas& canvas, const Story& story) {
  const auto& facts = story.facts;
  canvas.art(ChattyTv, ART_X, 14);

  // The channel is the hour read the most.
  char channel[4] = "--";
  if (facts.has(Fact::FavouriteHour)) snprintf(channel, sizeof(channel), "%02d", facts.favouriteHour);
  constexpr int CHANNEL_HEIGHT = 27;
  drawDigits(canvas, channel, 431 - digitsWidth(channel, CHANNEL_HEIGHT) / 2, 149, CHANNEL_HEIGHT);

  const bool onAir = story.fact != Fact::None;
  const char* sign = onAir ? tr(STR_SLEEP_ON_AIR) : tr(STR_SLEEP_OFF_AIR);
  const int signWidth = canvas.textWidth(LABEL_FONT, sign, 1);
  const int pillWidth = signWidth + 50;
  const int pillLeft = CENTER - pillWidth / 2;
  constexpr int PILL_Y = 512;
  canvas.pill(pillLeft, PILL_Y - 16, pillWidth, 32);
  canvas.disc({pillLeft + 18.0f, PILL_Y - 0.5f}, 5, false);
  if (!onAir) canvas.disc({pillLeft + 18.0f, PILL_Y - 0.5f}, 3);
  canvas.text(LABEL_FONT, pillLeft + 32, PILL_Y, sign, 1, false);
  if (onAir) {
    for (const int side : {-1, 1}) {
      for (const auto& [distance, reach] : {Point{19, 10}, Point{33, 16}}) {
        const float x = CENTER + side * (pillWidth / 2.0f + distance);
        Point last{x, PILL_Y - reach};
        for (int i = 1; i <= 8; ++i) {
          const float t = i / 4.0f - 1;
          const Point next{x + side * 5 * (1 - t * t), PILL_Y + reach * t};
          canvas.line(last, next, 4);
          last = next;
        }
      }
    }
  }

  char headline[64];
  const char* text = describeFact(story.fact, facts, headline, sizeof(headline));
  canvas.centered(TITLE_FONT, CENTER, 556, headline);
  canvas.sentence(604, text);

  constexpr int LABEL_Y = 650;
  const char* label = tr(STR_SLEEP_SIGNAL);
  const int labelWidth = canvas.textWidth(LABEL_FONT, label, 2);
  canvas.text(LABEL_FONT, CENTER - labelWidth / 2, LABEL_Y, label, 2);
  const int lineWidth = (RIGHT - LEFT - labelWidth) / 2 - 20;
  if (lineWidth > 0) {
    canvas.rect(LEFT, LABEL_Y - 1, lineWidth, 3);
    canvas.rect(RIGHT - lineWidth, LABEL_Y - 1, lineWidth, 3);
  }

  // One column for each day, today last. The best day fills it, unless that was a very short one.
  constexpr int LEVELS = 7;
  constexpr uint32_t MIN_FULL_SECONDS = LEVELS * 300;
  const uint32_t full = std::max(MIN_FULL_SECONDS, *std::max_element(facts.daySeconds, std::end(facts.daySeconds)));
  for (int day = 0; day < 7; ++day) {
    const int x = 52 + day * 62;
    const int level = static_cast<int>((facts.daySeconds[6 - day] * LEVELS + full - 1) / full);
    for (int i = 0; i < LEVELS; ++i) {
      const int y = 741 - i * 11;
      if (i < level) {
        canvas.rect(x, y, 52, 7);
      } else {
        canvas.frame(x, y, 52, 7, 1, 2);
      }
    }
    if (story.weekday >= 0) {
      char name[12];
      copyWord(name, sizeof(name), tr(STR_SLEEP_WEEKDAYS), (story.weekday + 1 + day) % 7);
      canvas.centered(LABEL_FONT, x + 26, 767, name);
    }
  }
}

// The way from the first page to the last; t runs from 0 to 1.
Point flightPath(const float t) {
  const float u = 1 - t;
  return {u * u * 70 + 2 * u * t * 236 + t * t * 448, u * u * 582 + 2 * u * t * 432 + t * t * 520};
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
    const Point fin[] = {turned(-20, side * 6), turned(-36, side * 19), turned(-12, side * 13)};
    canvas.polygon(fin, 3, true);
    canvas.line(turned(-28, side * 5), turned(-38, side * 7), 3);
  }
  canvas.line(turned(-28, 0), turned(-46, 0), 3);

  constexpr int STEPS = 10;
  Point body[2 * STEPS + 2];
  for (int i = 0; i <= STEPS; ++i) {
    const float t = static_cast<float>(i) / STEPS;
    const float x = 28 - 50 * t;
    const float y = 13 * std::sqrt(t) * (1 - 0.35f * t * t);
    body[i] = turned(x, -y);
    body[2 * STEPS + 1 - i] = turned(x, y);
  }
  canvas.polygon(body, std::size(body), false);
  for (size_t i = 0; i < std::size(body); ++i) canvas.line(body[i], body[(i + 1) % std::size(body)], 4);
  canvas.disc(turned(4, 0), 6);
  canvas.disc(turned(4, 0), 3, false);
}

struct Reading {
  char digits[4];
  const char* unit;
};

void drawInstrument(const Canvas& canvas, const int left, const int right, const char* label, const Reading* readings,
                    const int count) {
  constexpr int HEIGHT = 40;
  constexpr int UNIT_GAP = 4;
  constexpr int GAP = 8;
  const int center = (left + right) / 2;
  canvas.centered(LABEL_FONT, center, 668, label);
  int width = (count - 1) * GAP;
  for (int i = 0; i < count; ++i) {
    width += digitsWidth(readings[i].digits, HEIGHT) + UNIT_GAP + canvas.textWidth(LABEL_FONT, readings[i].unit);
  }
  int x = center - width / 2;
  for (int i = 0; i < count; ++i) {
    drawDigits(canvas, readings[i].digits, x, 694, HEIGHT);
    x += digitsWidth(readings[i].digits, HEIGHT) + UNIT_GAP;
    canvas.text(LABEL_FONT, x, 728, readings[i].unit);
    x += canvas.textWidth(LABEL_FONT, readings[i].unit) + GAP;
  }
}

void drawMission(const Canvas& canvas, const Story& story) {
  const auto& facts = story.facts;
  canvas.text(LABEL_FONT, LEFT, 33, tr(STR_SLEEP_MISSION_LOG), 2);
  if (story.weekday >= 0) {
    char weekday[16];
    char month[16];
    char date[40];
    copyWord(weekday, sizeof(weekday), tr(STR_SLEEP_DATE_WEEKDAYS), story.weekday);
    copyWord(month, sizeof(month), tr(STR_SLEEP_DATE_MONTHS), story.month);
    snprintf(date, sizeof(date), "%s %d %s", weekday, story.monthDay, month);
    canvas.text(LABEL_FONT, RIGHT - canvas.textWidth(LABEL_FONT, date, 2), 33, date, 2);
  }
  canvas.art(ChattyHelmet, ART_X, 50);

  const int percent = facts.bookPercent;
  canvas.sentence(420, percent < 10    ? tr(STR_SLEEP_MISSION_START)
                       : percent <= 50 ? tr(STR_SLEEP_MISSION_CRUISE)
                       : percent < 80  ? tr(STR_SLEEP_MISSION_HALFWAY)
                                       : tr(STR_SLEEP_MISSION_NEAR));

  // The rocket stays clear of both planets.
  const float rocket = 0.24f + 0.55f * percent / 100;
  constexpr float PATH_START = 0.13f;
  constexpr float PATH_END = 0.87f;
  for (float t = PATH_START; t < rocket - 0.07f; t += 0.003f) canvas.disc(flightPath(t), 3);
  for (float t = rocket + 0.1f; t < PATH_END; t += 0.032f) canvas.disc(flightPath(t), 2.5f);
  for (int i = 2; i <= 8; ++i) {
    const float t = i / 10.0f;
    if (std::abs(t - rocket) < 0.09f) continue;
    const Point at = flightPath(t);
    const Point next = flightPath(t + 0.01f);
    const float length = distance(at, next);
    const Point down{-(next.y - at.y) / length, (next.x - at.x) / length};
    const float end = i == 5 ? 24 : 17;
    canvas.line({at.x + down.x * 10, at.y + down.y * 10}, {at.x + down.x * end, at.y + down.y * end}, 2);
  }
  canvas.art(ChattyPlanets, ART_X, 484);
  drawRocket(canvas, flightPath(rocket), flightPath(rocket + 0.01f));
  canvas.text(LABEL_FONT, LEFT, 621, tr(STR_SLEEP_PAGE_ONE), 1);
  canvas.centered(LABEL_FONT, 452, 583, tr(STR_SLEEP_THE_END), 1);

  constexpr int PANEL_TOP = 644;
  constexpr int PANEL_HEIGHT = 118;
  constexpr int DIVIDERS[] = {186, 342};
  canvas.frame(LEFT, PANEL_TOP, RIGHT - LEFT, PANEL_HEIGHT, 4, 14);
  for (const int x : DIVIDERS) canvas.rect(x - 1, PANEL_TOP, 3, PANEL_HEIGHT);
  for (const float x : {44.0f, 483.0f}) {
    for (const float y : {656.0f, 749.0f}) canvas.disc({x, y}, 3);
  }

  Reading travelled{"", "%"};
  snprintf(travelled.digits, sizeof(travelled.digits), "%d", percent);
  drawInstrument(canvas, LEFT, DIVIDERS[0], tr(STR_SLEEP_TRAVELLED), &travelled, 1);

  Reading left[] = {{"--", ""}, {"", tr(STR_SLEEP_MINUTES_UNIT)}};
  int first = 0;
  int count = 1;
  if (story.speedKnown) {
    const int minutes = std::max(5, static_cast<int>((facts.secondsLeft + 150) / 300 * 5));
    const int hours = std::min(999, minutes / 60);
    left[0].unit = tr(STR_SLEEP_HOURS_UNIT);
    snprintf(left[0].digits, sizeof(left[0].digits), "%d", hours);
    snprintf(left[1].digits, sizeof(left[1].digits), hours > 0 ? "%02d" : "%d", minutes % 60);
    if (hours == 0) first = 1;
    // Minutes neither fit nor matter for a long way.
    if (hours > 0 && hours < 10) count = 2;
  }
  drawInstrument(canvas, DIVIDERS[0], DIVIDERS[1], tr(STR_SLEEP_TO_LANDING), left + first, count);

  Reading speed{"--", ""};
  if (story.speedKnown && facts.speedBp >= 50) {
    speed.unit = tr(STR_SLEEP_PER_HOUR);
    snprintf(speed.digits, sizeof(speed.digits), "%d", std::min(99, (facts.speedBp + 50) / 100));
  }
  drawInstrument(canvas, DIVIDERS[1], RIGHT, tr(STR_SLEEP_SPEED), &speed, 1);
}
}  // namespace

Story talkingDog::prepare() {
  Story story;
  auto& facts = story.facts;
  const int64_t now = readingSessionLog::clockNow();
  if (now > 0) {
    const auto time = static_cast<time_t>(now);
    struct tm local;
    localtime_r(&time, &local);
    story.weekday = static_cast<int8_t>(local.tm_wday);
    story.month = static_cast<int8_t>(local.tm_mon);
    story.monthDay = static_cast<int8_t>(local.tm_mday);
  }

  [[maybe_unused]] const unsigned long started = millis();
  std::string lastPath;
  {
    constexpr size_t MAX_SESSIONS = 256;  // 6 KB, freed before anything is drawn
    const auto sessions = makeUniqueNoThrow<readingFacts::Session[]>(MAX_SESSIONS);
    if (sessions) {
      auto recent = readingSessionLog::readRecent(sessions.get(), MAX_SESSIONS);
      facts = readingFacts::summarize(sessions.get(), recent.count, now, recent.complete);
      lastPath = std::move(recent.lastPath);
    } else {
      LOG_ERR("SLP", "OOM: reading sessions");
    }
  }
  // Marking a book as finished moves the position without a reading session.
  if (facts.secondsLeft > 0) {
    const int progress = loadBookProgress(lastPath);
    if (progress < 0 || progress == 100) facts.remove(Fact::TimeLeft);
  }
  for (const RecentBook& book : RECENT_BOOKS.getBooks()) {
    const bool first = facts.openBooks == 0;
    facts.addBook(loadBookProgress(book.path));
    // The first one that counts is the book of the mission.
    if (first && facts.openBooks == 1) story.speedKnown = facts.secondsLeft > 0 && book.path == lastPath;
  }

  const auto next = (APP_STATE.lastSleepScene + 1) % static_cast<int>(Scene::Count);
  if (static_cast<Scene>(next) == Scene::Mission && facts.bookPercent > 0) story.scene = Scene::Mission;
  const auto lastFact = static_cast<Fact>(APP_STATE.lastSleepFact);
  story.fact = story.scene == Scene::Broadcast ? facts.pick(esp_random(), lastFact) : lastFact;
  // Saved, so that neither comes twice in a row.
  if (story.scene != static_cast<Scene>(APP_STATE.lastSleepScene) || story.fact != lastFact) {
    APP_STATE.lastSleepScene = static_cast<uint8_t>(story.scene);
    APP_STATE.lastSleepFact = static_cast<uint8_t>(story.fact);
    APP_STATE.saveToFile();
  }
  LOG_DBG("SLP", "Scene %u, %u facts in %lu ms", static_cast<unsigned>(story.scene),
          static_cast<unsigned>(facts.factCount), millis() - started);
  return story;
}

void talkingDog::draw(GfxRenderer& renderer, const Story& story) {
  addFonts(renderer);
  const Canvas canvas(renderer);
  if (story.scene == Scene::Mission) {
    drawMission(canvas, story);
  } else {
    drawBroadcast(canvas, story);
  }
}
