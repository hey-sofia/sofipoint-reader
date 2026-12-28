#pragma once

#include <Arduino.h>
#include <BatteryMonitor.h>
#include <InputManager.h>
#include <Logging.h>
#include <freertos/semphr.h>

#include <atomic>
#include <cassert>

#include "HalGPIO.h"

class HalPowerManager;
extern HalPowerManager powerManager;  // Singleton

class HalPowerManager {
  int normalFreq = 0;  // MHz
  bool isLowPower = false;

  mutable int _batteryCachedPercent = 0;         // Last read battery percentage (0-100)
  mutable unsigned long _batteryLastPollMs = 0;  // Timestamp of last battery read in milliseconds
  mutable bool _batteryWasCharging = false;      // Charge state the smoothed ADC percentage was built under

  enum LockMode { None, NormalSpeed };
  LockMode currentLockMode = None;
  SemaphoreHandle_t modeMutex = nullptr;  // Protect access to currentLockMode

#if FREEINK_DEVICE_X3
  // Keeps one task's wake sources from being disarmed by the other: the main loop and the render
  // task (in a BUSY wait) both light-sleep.
  SemaphoreHandle_t sleepMutex = nullptr;
  std::atomic<bool> radioActive{false};
  std::atomic<uint32_t> mainLoopIterations{0};
  std::atomic<bool> mainLoopBlocked{false};
  TaskHandle_t mainLoopTask = nullptr;

  bool lightSleepAllowed(const HalGPIO& gpio) const;
  // Sleeps until the timer, the power button, or busyPin (if >= 0) leaving busyLevel.
  // The caller holds sleepMutex.
  bool lightSleepSlice(unsigned long ms, int8_t busyPin, uint8_t busyLevel) const;
#endif

 public:
#if BOARD_HAS_PSRAM
  static constexpr int LOW_POWER_FREQ = 80;  // MHz
#else
  static constexpr int LOW_POWER_FREQ = 10;  // MHz
#endif
  static constexpr unsigned long IDLE_POWER_SAVING_MS = 3000;  // ms
  static constexpr unsigned long BATTERY_POLL_MS = 1500;       // ms
#if FREEINK_DEVICE_X3
  // X3 idle steps: low clock first, then light sleep between input polls.
  static constexpr unsigned long X3_IDLE_DOWNCLOCK_MS = 500;
  static constexpr unsigned long X3_IDLE_LIGHT_SLEEP_MS = 1000;
  static constexpr unsigned long LIGHT_SLEEP_SLICE_MS = 50;
  // Shorter during a refresh, so the main loop still samples the buttons often enough.
  static constexpr unsigned long BUSY_SLEEP_SLICE_MS = 20;
#endif

  void begin();

  // Control CPU frequency for power saving
  void setPowerSaving(bool enabled);

#if FREEINK_DEVICE_X3
  // X3 only. Light-sleeps for one LIGHT_SLEEP_SLICE_MS between input polls. Returns false without
  // sleeping while a Lock is held, a radio is on or USB is in use; the caller then delays instead.
  bool lightSleep(const HalGPIO& gpio) const;
  // X3 only. EpdBus slice hook: sleeps through part of a panel refresh.
  bool busyWaitSlice(int8_t busyPin, uint8_t busyLevel) const;
  // Bluetooth is starting, running or stopping: light sleep would cut it off.
  void setRadioActive(bool active) { radioActive.store(active); }
  // The main loop finished a pass. busyWaitSlice() waits for one, so buttons are read mid-refresh.
  void noteMainLoopIteration() { mainLoopIterations.fetch_add(1); }
  // The main loop is waiting for a render, so busyWaitSlice() must not wait for the loop.
  void setMainLoopBlocked(bool blocked) {
    if (xTaskGetCurrentTaskHandle() == mainLoopTask) mainLoopBlocked.store(blocked);
  }
#endif

  // Setup wake up GPIO and enter deep sleep
  // Should be called inside main loop() to handle the currentLockMode
  // wakeOnHeldButton: arm the wake without waiting for the power button's
  // release, so a press that is still down wakes the device straight back up
  // through the normal power-button wake path.
  void startDeepSleep(HalGPIO& gpio, bool wakeOnHeldButton = false) const;

#if FREEINK_DEVICE_METALIO_EINK4_PLUS
  // Metalio Plus fallback for when the power switch did not cut power: deep
  // sleep woken by the expander's INT (any key), or, if INT is held low, stay
  // awake at the low-power clock until the power key. setup() calls it again
  // straight away after a wake that was not the power key.
  [[noreturn]] void sleepOnExpanderKey() const;
#endif

#if FREEINK_DEVICE_PICCO
  // While USB powers the device, light-sleep instead of deep sleep (deep sleep
  // cannot observe the charger), calling onStatus whenever the charging state
  // or percentage changes. Returns true when the power button ended the hold,
  // false when USB went away or was never present.
  bool holdWhileUsbPowered(HalGPIO& gpio, void (*onStatus)(bool charging, uint16_t percent)) const;
#endif

  // Get battery percentage (range 0-100)
  uint16_t getBatteryPercentage() const;

  // One fresh reading. False when the battery cannot be read, which
  // getBatteryPercentage() reports as its last value or 0.
  bool readBatteryPercentage(uint16_t& percent) const;

  // RAII helper class to manage power saving locks
  // Usage: create an instance of Lock in a scope to disable power saving, for example when running a task that needs
  // full performance. When the Lock instance is destroyed (goes out of scope), power saving will be re-enabled.
  class Lock {
    friend class HalPowerManager;
    bool valid = false;

   public:
    explicit Lock();
    ~Lock();

    // Non-copyable and non-movable
    Lock(const Lock&) = delete;
    Lock& operator=(const Lock&) = delete;
    Lock(Lock&&) = delete;
    Lock& operator=(Lock&&) = delete;
  };
};
