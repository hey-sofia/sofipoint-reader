#pragma once

#include <functional>
#include <string>

#include "util/ReadingFacts.h"

class GfxRenderer;

// The Chatty dog sleep screen: the SofiPoint dog with the current book and facts about recent reading.
namespace talkingDog {

// The order they take turns in. All but the first need a started book.
enum class Scene : uint8_t {
  Tv,         // one main fact, and the last 7 days
  Space,      // the way through the book
  Newspaper,  // needs facts about the book as well
  Clock,      // the hours of the day, needs a usual one
  City,       // the last 14 days, needs reading on a few of them
  Count
};

struct Date {
  int16_t year = 0;
  int8_t month = 0;  // 0 is January
  int8_t day = 0;    // 0 while unknown
};

struct Story {
  Scene scene = Scene::Tv;
  readingFacts::Summary facts;
  readingFacts::Fact fact = readingFacts::Fact::None;  // the main one on TV
  // The unfinished book opened last. No title without one.
  std::string title;
  std::string author;
  std::string cover;
  Date today;
  Date bookStart;
  Date bookFinish;
  int8_t weekday = 0;  // 0 is Sunday
  char time[12] = "";
  float moon = 0;       // see moonPhase()
  uint8_t battery = 0;  // percent, 0 when unknown
};

// Reads the log, picks the next scene and another fact than last time, and saves which. The first
// time with a book this also makes its cover, after a call to beforeCover: that can take seconds.
Story prepare(const std::function<void()>& beforeCover);
// Draws in black on the cleared framebuffer. Adds its fonts to the renderer.
void draw(GfxRenderer& renderer, const Story& story);

}  // namespace talkingDog
