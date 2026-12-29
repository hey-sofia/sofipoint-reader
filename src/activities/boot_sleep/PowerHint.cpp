#include "PowerHint.h"

#if FREEINK_DEVICE_X3
#include <GfxRenderer.h>
#include <HalDisplay.h>
#include <HalGPIO.h>
#include <HalStorage.h>
#include <Logging.h>
#include <Memory.h>

#include <atomic>
#include <cmath>
#include <memory>

#include "util/PowerButtonInput.h"

namespace {
constexpr char SLEEP_SCREEN_FILE[] = "/.crosspoint/sleep_screen.bin";
constexpr int BOX = 96;

enum class Picture : uint8_t { Crescent, HalfMoon, FullMoon, Book, Sun };

std::atomic<bool> shown{false};
Picture wakePicture = Picture::Crescent;
auto moonOrientation = GfxRenderer::Orientation::Portrait;  // of the screen under the moon
std::unique_ptr<uint8_t[]> boxBackground;                   // the sleep screen behind the wake picture

int boxX(const GfxRenderer& renderer) { return (renderer.getScreenWidth() - BOX) / 2; }
int boxY(const GfxRenderer& renderer) { return renderer.getScreenHeight() / 8; }

// Fills the disc from litFrom (-1: left edge, 0: middle, 1: right edge) to its right edge.
void fillDisc(const GfxRenderer& renderer, const int cx, const int cy, const int radius, const float litFrom,
              const bool ink) {
  for (int dy = -radius; dy <= radius; ++dy) {
    const float half = std::sqrt(static_cast<float>(radius * radius - dy * dy));
    const int left = static_cast<int>(std::lround(half * litFrom));
    const int right = static_cast<int>(std::lround(half));
    renderer.fillRect(cx + left, cy + dy, right - left + 1, 1, ink);
  }
}

// inverse swaps black and white inside the box.
void drawBox(const GfxRenderer& renderer, const Picture picture, const bool inverse = false) {
  constexpr int BORDER = 4;
  constexpr int LINE = 3;
  constexpr int CORNER = 16;
  const Color black = inverse ? Color::White : Color::Black;
  const Color white = inverse ? Color::Black : Color::White;
  const int x = boxX(renderer);
  const int y = boxY(renderer);
  renderer.fillRoundedRect(x, y, BOX, BOX, CORNER, black);
  renderer.fillRoundedRect(x + BORDER, y + BORDER, BOX - 2 * BORDER, BOX - 2 * BORDER, CORNER - BORDER, white);

  const int cx = x + BOX / 2;
  const int cy = y + BOX / 2;
  const bool ink = !inverse;
  if (picture == Picture::Book) {
    constexpr int WIDTH = 46;
    constexpr int HEIGHT = 60;
    const int left = cx - WIDTH / 2;
    const int top = cy - HEIGHT / 2;
    renderer.fillRoundedRect(left, top, WIDTH, HEIGHT, 6, black);
    renderer.fillRoundedRect(left + LINE, top + LINE, WIDTH - 2 * LINE, HEIGHT - 2 * LINE, 3, white);
    renderer.fillRect(left + 9, top, 2, HEIGHT, ink);  // the spine
    // A small crescent on the cover.
    constexpr int MOON = 12;
    const int moonX = left + (WIDTH + 8) / 2;
    fillDisc(renderer, moonX, cy, MOON, -1, ink);
    fillDisc(renderer, moonX, cy, MOON - 2, -1, !ink);
    fillDisc(renderer, moonX, cy, MOON, 0.3f, ink);
    return;
  }
  const int radius = picture == Picture::Sun ? 15 : 28;
  fillDisc(renderer, cx, cy, radius, -1, ink);
  if (picture == Picture::FullMoon) return;
  fillDisc(renderer, cx, cy, radius - LINE, -1, !ink);
  if (picture == Picture::Sun) {
    constexpr float DIAGONAL = 0.7071f;
    constexpr float RAYS[][2] = {{1, 0},  {DIAGONAL, DIAGONAL},   {0, 1},  {-DIAGONAL, DIAGONAL},
                                 {-1, 0}, {-DIAGONAL, -DIAGONAL}, {0, -1}, {DIAGONAL, -DIAGONAL}};
    for (const float* ray : RAYS) {
      for (int r = 22; r <= 31; ++r) {
        renderer.fillRect(cx + static_cast<int>(std::lround(r * ray[0])) - LINE / 2,
                          cy + static_cast<int>(std::lround(r * ray[1])) - LINE / 2, LINE, LINE, ink);
      }
    }
    return;
  }
  fillDisc(renderer, cx, cy, radius, picture == Picture::Crescent ? 0.4f : 0.0f, ink);
}

std::unique_ptr<uint8_t[]> copyBox(const GfxRenderer& renderer) {
  const int x = boxX(renderer);
  const int y = boxY(renderer);
  const size_t bytes = renderer.getRegionByteSize(x, y, BOX, BOX);
  auto copy = makeUniqueNoThrow<uint8_t[]>(bytes);
  if (copy && !renderer.copyRegionToBuffer(x, y, BOX, BOX, copy.get(), bytes)) copy.reset();
  return copy;
}

void restoreBox(const GfxRenderer& renderer, const uint8_t* copy) {
  const int x = boxX(renderer);
  const int y = boxY(renderer);
  renderer.copyBufferToRegion(x, y, BOX, BOX, copy, renderer.getRegionByteSize(x, y, BOX, BOX));
}

// Into the framebuffer. False if none was saved.
bool loadSleepScreen(const GfxRenderer& renderer) {
  HalFile file;
  if (!Storage.exists(SLEEP_SCREEN_FILE) || !Storage.openFileForRead("PWR", SLEEP_SCREEN_FILE, file)) return false;
  const size_t bytes = renderer.getBufferSize();
  const bool read = file.read(renderer.getFrameBuffer(), bytes) == static_cast<int>(bytes);
  file.close();
  return read;
}

// The sleep and wake screens are not turned with the reader.
class PortraitScope {
 public:
  explicit PortraitScope(GfxRenderer& renderer) : renderer(renderer), before(renderer.getOrientation()) {
    renderer.setOrientation(GfxRenderer::Orientation::Portrait);
  }
  ~PortraitScope() { renderer.setOrientation(before); }
  PortraitScope(const PortraitScope&) = delete;
  PortraitScope& operator=(const PortraitScope&) = delete;

 private:
  GfxRenderer& renderer;
  const GfxRenderer::Orientation before;
};

// Without turning the panel off again, the first refresh after a wake becomes a slow one of the
// whole screen.
void refreshOnWake() { display.displayBuffer(HalDisplay::FAST_REFRESH, /*turnOffScreen=*/true); }

void drawOver(const GfxRenderer& renderer, const Picture picture, const bool panelMayBeOff) {
  const auto background = copyBox(renderer);  // about 1.2 KB, freed after the refresh
  if (!background) {
    LOG_ERR("PWR", "No memory for the power button picture");
    return;
  }
  drawBox(renderer, picture);
  if (panelMayBeOff) {
    renderer.displayGrayscaleBase(HalDisplay::FAST_REFRESH);
  } else {
    renderer.displayBuffer(HalDisplay::FAST_REFRESH);  // quicker
  }
  shown = true;
  // Only the panel keeps the picture: the next refresh of any kind takes it away.
  restoreBox(renderer, background.get());
}
}  // namespace

bool powerHint::onScreen() { return shown; }
void powerHint::setOnScreen(const bool value) { shown = value; }

void powerHint::drawSleepPhase(const GfxRenderer& renderer, const int phase) {
  moonOrientation = renderer.getOrientation();
  // At first the panel may be off, and an ordinary refresh would flash the whole screen.
  drawOver(renderer, phase <= 0 ? Picture::Crescent : phase == 1 ? Picture::HalfMoon : Picture::FullMoon, phase <= 0);
}

void powerHint::drawCoverWait(GfxRenderer& renderer) {
  const auto before = renderer.getOrientation();
  renderer.setOrientation(moonOrientation);  // in the place of the moon
  drawOver(renderer, Picture::Book, false);
  renderer.setOrientation(before);
}

bool powerHint::holdToWake(GfxRenderer& renderer) {
  if (!gpio.isPowerButtonPhysicallyPressed()) return false;
  const PortraitScope portrait(renderer);
  // A fast refresh drives pixels that differ from the previous frame, and nudges the others towards
  // the colour they are said to have. So start from the real sleep screen: said to be white, it
  // would fade. Claim that only the box showed the opposite, so that all of it is drawn.
  if (loadSleepScreen(renderer)) {
    boxBackground = copyBox(renderer);
  } else {
    renderer.clearScreen();
  }
  drawBox(renderer, Picture::Crescent, /*inverse=*/true);
  renderer.cleanupGrayscaleWithFrameBuffer();
  drawBox(renderer, Picture::Crescent);
  refreshOnWake();
  shown = true;
  wakePicture = Picture::Crescent;
  if (!gpio.verifyPowerButtonWakeup(PowerButtonInput::HINT_HOLD_MS)) return false;
  boxBackground.reset();
  drawBox(renderer, Picture::Sun);
  refreshOnWake();
  wakePicture = Picture::Sun;
  return true;
}

void powerHint::addToFrame(const GfxRenderer& renderer) { drawBox(renderer, wakePicture); }

void powerHint::saveSleepScreen(const GfxRenderer& renderer) {
  if (!supported()) return;
  HalFile file;
  if (!Storage.openFileForWrite("PWR", SLEEP_SCREEN_FILE, file)) return;
  // As the panel shows it. The framebuffer is too large to copy.
  const bool inverted = display.isInverted();
  if (inverted) renderer.invertScreen();
  const size_t bytes = renderer.getBufferSize();
  const bool written = file.write(renderer.getFrameBuffer(), bytes) == bytes;
  if (inverted) renderer.invertScreen();
  file.close();
  if (!written) forgetSleepScreen();
}

void powerHint::forgetSleepScreen() {
  if (Storage.exists(SLEEP_SCREEN_FILE)) Storage.remove(SLEEP_SCREEN_FILE);
}

bool powerHint::restoreSleepScreen(GfxRenderer& renderer) {
  if (!boxBackground) return false;
  const PortraitScope portrait(renderer);
  restoreBox(renderer, boxBackground.get());
  boxBackground.reset();
  refreshOnWake();
  shown = false;
  return true;
}
#endif
