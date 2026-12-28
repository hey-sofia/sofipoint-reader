#pragma once

#include "util/ReadingFacts.h"

class GfxRenderer;

// The Chatty dog sleep screen: the SofiPoint dog tells a fact about recent reading.
namespace talkingDog {

// The order they take turns in.
enum class Scene : uint8_t {
  Broadcast,  // on TV, telling a fact
  Mission,    // in a space helmet, with the progress through the book; needs a started book
  Count
};

struct Story {
  Scene scene = Scene::Broadcast;
  readingFacts::Summary facts;
  readingFacts::Fact fact = readingFacts::Fact::None;  // told in the broadcast
  bool speedKnown = false;                             // speed and time left are of the book shown
  int8_t weekday = -1;                                 // 0 is Sunday, -1 while the clock is not set
  int8_t month = 0;                                    // 0 is January
  int8_t monthDay = 0;
};

// Reads the log, picks the next scene and another fact than last time, and saves which.
Story prepare();
// Draws in black on the cleared framebuffer. Adds its fonts to the renderer.
void draw(GfxRenderer& renderer, const Story& story);

}  // namespace talkingDog
