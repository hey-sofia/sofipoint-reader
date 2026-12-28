#pragma once

#include "util/ReadingFacts.h"

class GfxRenderer;

// The Dark and Light sleep screens: the SofiPoint dog tells a fact about recent reading.
namespace talkingDog {

struct Story {
  readingFacts::Summary facts;
  readingFacts::Fact fact = readingFacts::Fact::None;  // told in the speech bubble
};

// Reads the log, picks another fact than last time and saves which.
Story prepare();
// Draws in black on the cleared framebuffer.
void draw(const GfxRenderer& renderer, const Story& story);

}  // namespace talkingDog
