#pragma once

#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>
#include <freertos/task.h>

#include <atomic>
#include <cassert>
#include <memory>
#include <string>
#include <vector>

#include "GfxRenderer.h"
#include "MappedInputManager.h"
#include "home/HomeMenu.h"
#include "settings/SettingsSection.h"
#include "util/EdgeLightSlide.h"
#include "util/ScreenshotInfo.h"

class Activity;    // forward declaration
class RenderLock;  // forward declaration

/**
 * ActivityManager
 *
 * This mirrors the same concept of Activity in Android, where an activity represents a single screen of the UI. The
 * manager is responsible for launching activities, and ensuring that only one activity is active at a time.
 *
 * It also provides a stack mechanism to allow activities to launch sub-activities and get back the results when the
 * sub-activity is done. For example, the WebServer activity can launch a WifiSelect activity to let the user choose a
 * wifi network, and get back the selected network when the user is done.
 *
 * Main differences from Android's ActivityManager:
 * - No onPause/onResume, since we don't have a concept of background activities
 * - onActivityResult is implemented via a callback instead of a separate method, for simplicity
 */
class ActivityManager {
  friend class RenderLock;

 protected:
  GfxRenderer& renderer;
  MappedInputManager& mappedInput;
  std::vector<std::unique_ptr<Activity>> stackActivities;
  std::unique_ptr<Activity> currentActivity;
#if FREEINK_CAP_TOUCH && FREEINK_CAP_FRONTLIGHT
  EdgeLightSlide edgeLightSlide;
#endif

  void exitActivity(const RenderLock& lock);

  // Pending activity to be launched on next loop iteration
  std::unique_ptr<Activity> pendingActivity;
  enum class PendingAction { None, Push, Pop, Replace, ReplaceForSleep };
  PendingAction pendingAction = PendingAction::None;

  // Task to render and display the activity
  TaskHandle_t renderTaskHandle = nullptr;
  static void renderTaskTrampoline(void* param);
  [[noreturn]] virtual void renderTaskLoop();

  // Set by requestUpdateAndWait(); read and cleared by the render task after render completes.
  // Note: only one waiting task is supported at a time
  TaskHandle_t waitingTaskHandle = nullptr;

  // Mutex to protect rendering operations from race conditions
  // Must only be used via RenderLock
  SemaphoreHandle_t renderingMutex = nullptr;

  // Whether to trigger a render after the current loop()
  // This variable must only be set by the main loop, to avoid race conditions
  std::atomic<bool> requestedUpdate{false};

#if FREEINK_DEVICE_X3
  // Drawn by the render task, so that the main loop still times the button during the refresh.
  enum class SleepHint : uint8_t { None, Show, Hide };
  std::atomic<SleepHint> requestedSleepHint{SleepHint::None};
  std::atomic<uint32_t> sleepHintRequests{0};
  std::atomic<uint32_t> sleepHintStartMs{0};  // 0 until the first moon is drawn
  std::atomic<bool> sleepHintsEnded{false};
  std::atomic<bool> sleepHintWaits{false};   // asked for before the screen's first paint
  std::atomic<bool> redrawAfterHint{false};  // a paint left out its last steps for the moon
  std::atomic<bool> cleanAfterHint{false};   // one of them was part of a cleaning refresh
  uint32_t sleepHintVisit = 0;               // the screen it was drawn over
  bool animateSleepHint();                   // false if the screen has to be painted first
  void hideSleepHint();
#endif

  // Counts screen changes, so the Bluetooth page turner can tell one visit of a book from the next.
  // Written by the main loop under RenderLock; the render task captures it under that lock.
  uint32_t screenVisit = 0;
  // The screen visit whose frame the render task painted last.
  std::atomic<uint32_t> paintedVisit{0};

 public:
  explicit ActivityManager(GfxRenderer& renderer, MappedInputManager& mappedInput);
  ~ActivityManager();

  void begin();
  void loop();

  // Will replace currentActivity and drop all activities on stack
  void replaceActivity(std::unique_ptr<Activity>&& newActivity);

  // goTo... functions are convenient wrapper for replaceActivity()
  void goToFileTransfer(bool fromOpds = false);  // fromOpds selects the OPDS Browser row
  void goToJoinNetwork();                        // File Transfer straight into Join Network (post heap-defrag reboot)
  void goToUsbDrive();
  // openSection jumps straight into one group (End = the section list).
  void goToSettings(SettingsSection openSection = SettingsSection::End);
  void goToFileBrowser(std::string path = {});
  // restoreView returns to the tab and book last opened from the Library.
  bool goToLibrary(bool restoreView = false);
  void goToBrowser();
  void goToPlugins();
  void goToReadingStats();
  bool goToReader(std::string path, bool allowFastInitialRefresh = false);
  // Leaves a book for the screen it was opened from.
  void goToBookOrigin();
  bool goToSleep(bool fromTimeout = false);
  void goToBoot();
  void goToFullScreenMessage(std::string message, EpdFontFamily::Style style = EpdFontFamily::REGULAR);
  void goToCrashReport();
  // The Home item that leads to this screen, or NONE.
  static HomeMenuItem homeItemFor(const std::string& activityName);
  void goHome(HomeMenuItem initialMenuItem = HomeMenuItem::NONE, bool cleanInitialRefresh = false,
              bool forceDefaultHome = false);

  // This will move current activity to stack instead of deleting it
  void pushActivity(std::unique_ptr<Activity>&& activity);

  // Remove the currentActivity, returning the last one on stack
  // Note: if popActivity() on last activity on the stack, we will goHome()
  void popActivity();

  bool preventAutoSleep() const;
  bool requiresExclusiveStorageLoop() const;
  bool isReaderActivity() const;
  // Bluetooth page turner (lib/BlePageTurner): the book in front, whether it has painted a page, and
  // a page or chapter turn from a remote. False when no book in front took the turn.
  bool isForegroundReader() const;
  bool isRemoteReaderContext() const;
  bool remoteClick(RemoteButton button);
  // Home is in front and has painted a frame of its own (not one left from the screen before).
  bool isForegroundHomeShown() const;
  uint32_t visit() const { return screenVisit; }
  bool remoteTurn(bool forward, bool chapter);
  // A remote button mapped to the reader menu (true) or to a new clipping (false).
  bool remoteShortcut(bool readerMenu);
  bool handleForcedRefresh();
  bool skipLoopDelay() const;
  ScreenshotInfo getScreenshotInfo() const;
  void prepareForSleep();
#if FREEINK_DEVICE_X3
  // Fills up a moon over the current screen while the power button is held, or takes it away again.
  // False if it cannot be shown now.
  bool showSleepHint(bool show);
  // Whether its first moon was drawn since it was last asked for.
  bool sleepHintStarted() const { return sleepHintStartMs != 0; }
  bool sleepHintFull() const;
  // For a paint whose image shows already: true if a moon waits for it to end. The paint must then
  // leave out its last steps; it is done again in full if the button is let go.
  bool skipForSleepHint(bool cleaning = false);
#endif

  // If immediate is true, the update will be triggered immediately.
  // Otherwise, it will be deferred until the end of the current loop iteration.
  void requestUpdate(bool immediate = false);

  // Trigger a render and block until it completes.
  // Must NOT be called from the render task or while holding a RenderLock.
  void requestUpdateAndWait();
};

extern ActivityManager activityManager;  // singleton, to be defined in main.cpp
