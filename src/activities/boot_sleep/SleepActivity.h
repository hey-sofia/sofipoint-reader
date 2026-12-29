#pragma once
#include <string>

#include "activities/Activity.h"

class Bitmap;
class HalFile;

class SleepActivity final : public Activity {
 public:
  // Runs its own grayscale passes over a full-screen image.
  bool wantsGrayFrame() const override { return false; }
  explicit SleepActivity(GfxRenderer& renderer, MappedInputManager& mappedInput, bool fromTimeout = false)
      : Activity("Sleep", renderer, mappedInput), fromTimeout(fromTimeout) {}
  void onEnter() override;
  mutable bool drewGray16Image = false;

 private:
  void renderDefaultSleepScreen() const;
  void renderCustomSleepScreen() const;
  bool renderCustomSleepBmp(const std::string& path) const;
  void renderCoverSleepScreen() const;
  void renderBitmapSleepScreen(const Bitmap& bitmap, bool preserveBackground = false) const;
  bool renderSleepOverlayFile(HalFile& file, const char* pathForLog) const;
  bool renderTransparentOverlayPng(const std::string& path) const;
  bool renderSleepOverlayPath(const std::string& path) const;
  void renderLastScreenSleepScreen() const;
  void renderTransparentCustomSleepScreen() const;
  void renderBlankSleepScreen() const;
  void renderChattyDogSleepScreen(bool frameWasInverted) const;
  // Clears to white so the previous page does not ghost through the sleep image.
  void clearBeforeSleepImage() const;
  // Draws a grayscale image with almost no blank screen in between: one gray plane is read before
  // the clear and one during it. False if it could not; the bitmap is then back at its first row.
  bool renderGraySleepImageQuickly(const Bitmap& bitmap, int x, int y, float cropX, float cropY) const;

  bool fromTimeout = false;
  // Cover + Transparent: the cover under the overlay, and the same cover while its gray planes are redrawn.
  mutable const Bitmap* overlayCover = nullptr;
  mutable const Bitmap* overlayGrayCover = nullptr;
};
