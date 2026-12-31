---
name: flash-x3
description: Build and flash the current branch to a USB-connected Xteink X3, confirm it started, and optionally record its serial log. Use only when the user asks to flash, or to record from, their X3.
---

# Flash an X3

Flashing replaces the firmware on the user's own device. Do it only when the
user asks in this conversation. Finishing a change is not a request to flash.

Run every command from the repository root with the project's Python.

## 1. Check

```sh
.venv/bin/python scripts/flash_x3.py check
```

This changes nothing. Tell the user the branch and commit. If it prints `STOP`,
report the reason and do not work around it. The check cannot tell an X3 from
another ESP32 device, so make sure that only the X3 is connected.

## 2. Get permission

A request to flash this branch is permission for its current commit. Ask first if:

- the branch or commit is not the one the user meant
- there are uncommitted changes (`--allow-uncommitted` needs a clear yes)
- the commit changed after the user agreed

## 3. Flash

```sh
.venv/bin/python scripts/flash_x3.py flash --commit <sha>
```

Add `--release` to flash the build that a release publishes. It shows less in
the log and ignores the serial test commands. `OK` then confirms the release
version, not the commit.

Run it in the background and allow about 10 minutes, so that a command time
limit cannot stop it during the upload. The first build is the slowest. The
script stops before the upload if the build fails. `OK` means the X3 restarted and reported this
commit. Never report success without that line. After a failed upload, do not
retry until the user has looked at the device.

## 4. Record (only if asked)

```sh
.venv/bin/python scripts/flash_x3.py record <new file> --seconds 600
```

Warn the user first: this restarts the X3. Run it in the background, save the
file outside the repository, and say when to start testing. The log can contain
book titles and search text, so do not publish it.

## 5. Hand over

List what to check by hand on the device. A successful start does not prove that
a feature works. While a computer is connected, light sleep is off and auto-sleep
waits for up to an hour, so test both unplugged.
