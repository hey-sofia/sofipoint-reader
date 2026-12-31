# Bootloader without the firmware check at power-on (X3)

`bootloader.bin` is the ESP-IDF bootloader that the C3 builds already used, with one option changed: `CONFIG_BOOTLOADER_SKIP_VALIDATE_ON_POWER_ON=y`.

An X3 on battery cuts its own power to sleep, so every wake is a power-on. The standard bootloader then checks all of the firmware, and `setup()` starts after 0.94 s. With this one it starts after 0.07 s.

- Restarts after an update or a crash still check the firmware.
- Damaged firmware is no longer noticed at power-on, only at the next restart.
- Only a USB upload installs the bootloader. SD card and online updates keep the one that is on the device.

`[env:default]` and the `x3-gh_release` builds in `platformio.ini` select the file. If it is missing, the build silently uses the standard bootloader. The release workflow checks for that.

A release has two files. Only the full X3 image (`-x3-usb.bin`) contains this bootloader. The update file (`-x3-x4.bin`) is the app alone, because X4s use it as well. The `default` build also runs on the X4, where this is untested: the faster start probably shortens the hold that wakes it.

## Build it again

Needed after a change of the platform version. Use the same version in this folder's `platformio.ini`.

1. Build the firmware once: `pio run -e default`. This writes `sdkconfig.default` to the project folder.
2. Copy that file here as `sdkconfig.boot`, and set the option above to `y`.
3. Run `pio run -d boards/bootloader_c3_fast_power_on`, and copy `.pio/build/boot/bootloader.bin` from this folder over `bootloader.bin`.
4. Test wakes on battery. A restart over USB does not use the changed path.
