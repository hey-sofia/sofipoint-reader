#pragma once
#include "activities/Activity.h"
#include "util/ButtonNavigator.h"
#include "util/ReadingFacts.h"

// Reading time week by week, from the reading session log.
class ReadingStatsActivity final : public Activity {
  ButtonNavigator buttonNavigator;
  readingFacts::Days days;
  readingFacts::Summary facts;
  int week = 0;         // weeks back from the last 7 days
  bool loaded = false;  // set last: the render task may run before the log is read

  void showWeek(int newWeek);
  void drawTotals(int week, int x, int& y, int width) const;
  void drawBars(int week, int x, int y, int width, int height) const;
  void drawFacts(int x, int top, int width, int bottom) const;

 public:
  explicit ReadingStatsActivity(GfxRenderer& renderer, MappedInputManager& mappedInput)
      : Activity("ReadingStats", renderer, mappedInput) {}
  void onEnter() override;
  void onExit() override;
  void loop() override;
  void render(RenderLock&&) override;
};
