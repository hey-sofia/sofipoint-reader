#pragma once

#include <BoardConfig.h>

#include <cstdint>

class GfxRenderer;

// X3 (UC8253): a small picture near the top of the screen that follows the power button. A moon
// fills up while the button is held to sleep; on wake, a moon turns into a sun.
namespace powerHint {
#if FREEINK_DEVICE_X3
constexpr int SLEEP_PHASES = 3;  // crescent, half, full

inline bool supported() { return BoardConfig::ACTIVE.board == BoardConfig::Board::XteinkX3; }

// True while the panel shows a picture that the framebuffer may not hold.
bool onScreen();
void setOnScreen(bool shown);

// Draws over the current screen and leaves the framebuffer as it was. Needs the RenderLock.
void drawSleepPhase(const GfxRenderer& renderer, int phase);
// Turns the full moon into a book, for a wait while its cover is made. Same rules as above.
void drawCoverWait(const GfxRenderer& renderer);

// Call right after display.begin(true). Shows the moon and waits: true, with a sun, once the
// button was held long enough; false if it was released first. Draws nothing after an early release.
bool holdToWake(GfxRenderer& renderer);
// Adds the picture on the panel to the framebuffer, to make that a true copy of the panel.
void addToFrame(const GfxRenderer& renderer);

// The sleep screen, so that the moon can be drawn over it and taken away. Only for screens whose
// framebuffer matches the panel, so not for greys.
void saveSleepScreen(const GfxRenderer& renderer);
void forgetSleepScreen();
// Takes the picture away. False if no sleep screen was saved: all of it must be drawn again.
bool restoreSleepScreen(GfxRenderer& renderer);
#else
constexpr bool onScreen() { return false; }
inline void drawCoverWait(const GfxRenderer&) {}
inline void saveSleepScreen(const GfxRenderer&) {}
inline void forgetSleepScreen() {}
#endif
}  // namespace powerHint
