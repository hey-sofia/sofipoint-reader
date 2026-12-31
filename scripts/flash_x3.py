#!/usr/bin/env python3
"""Check, flash and record an Xteink X3 over USB. Run it with the project's .venv Python.

  check                 show the port and the commit that would be flashed; changes nothing
  flash --commit SHA    build, upload, then confirm that the X3 started that commit
                        (--allow-uncommitted also flashes uncommitted changes)
                        (--release flashes the build that a release publishes; it reports its
                        version but not its commit)
  record FILE           save the serial log to a new file (opening the port restarts the X3)
                        (--seconds N sets how long, 600 by default)

The port check cannot tell an X3 from another ESP32 device. The model is read after the upload.
"""

import argparse
import re
import shutil
import subprocess
import sys
import time
from pathlib import Path

import serial
from serial.tools import list_ports

ROOT = Path(__file__).resolve().parents[1]
ESPRESSIF_USB_VENDOR = 0x303A
BOOT_TIMEOUT_S = 45


def fail(message):
    sys.exit(f"STOP: {message}")


def git(*args):
    return subprocess.run(["git", *args], cwd=ROOT, check=True, capture_output=True, text=True).stdout.strip()


def find_port():
    ports = [p.device for p in list_ports.comports() if p.vid == ESPRESSIF_USB_VENDOR]
    if not ports:
        fail("no X3 found. Connect it by USB and wake it: USB is off while it sleeps.")
    if len(ports) > 1:
        fail(f"more than one ESP32 device is connected: {', '.join(ports)}. Leave only the X3 connected.")
    return ports[0]


def require_free(port):
    users = subprocess.run(["lsof", port], capture_output=True, text=True).stdout.strip()
    if users:
        fail(f"another program is using {port}:\n{users}")


def check():
    port = find_port()
    require_free(port)
    commit = git("rev-parse", "--short", "HEAD")
    changes = git("status", "--porcelain")
    print(f"Port:   {port}")
    print(f"Branch: {git('rev-parse', '--abbrev-ref', 'HEAD')}")
    print(f"Commit: {commit} {git('log', '-1', '--format=%s')}")
    print(f"Uncommitted changes:\n{changes}" if changes else "Uncommitted changes: none")
    return port, commit, bool(changes)


def pio():
    beside_python = Path(sys.executable).parent / "pio"
    found = str(beside_python) if beside_python.exists() else shutil.which("pio")
    return found or fail("PlatformIO not found. Run this script with .venv/bin/python.")


def serial_lines(seconds):
    """Yield (time, line) until the time is up. Reopens the port when the X3 restarts or sleeps."""
    end = time.monotonic() + seconds
    link = None
    while time.monotonic() < end:
        try:
            if link is None:
                ports = [p.device for p in list_ports.comports() if p.vid == ESPRESSIF_USB_VENDOR]
                if not ports:
                    time.sleep(0.2)
                    continue
                link = serial.Serial(baudrate=115200, timeout=0.5)
                link.port = ports[0]
                link.dtr = link.rts = False
                link.open()
            if raw := link.readline():
                yield time.time(), raw.decode("utf-8", "replace").rstrip()
        except (OSError, serial.SerialException):
            if link is not None:
                link.close()
            link = None
            time.sleep(0.2)
    if link is not None:
        link.close()


def release_version():
    return re.search(r"^version = (\S+)", (ROOT / "platformio.ini").read_text(), re.MULTILINE)[1]


def verify_boot(lines, commit, release=None):
    """Return the version once the log shows an X3 that started this commit, or this release version."""
    device = None
    for _, line in lines:
        if match := re.search(r"Hardware detect: (\w+)", line):
            device = match[1]
        if match := re.search(r"Starting CrossPoint version (\S+)", line):
            if device is None and release:
                print("The log missed the device type: release builds do not wait for USB at start-up.")
            elif device != "X3":
                fail(f"the build was uploaded, but the device reports {device or 'no type'}, not X3.")
            if release:
                if match[1] != release:
                    fail(f"the device started {match[1]}, not release {release}.")
            elif not match[1].endswith(f"-{commit}"):
                fail(f"the device started {match[1]}, not commit {commit}.")
            return match[1]
    fail(f"uploaded, but no start-up message within {BOOT_TIMEOUT_S} s. Check the screen.")


def source_state():
    return git("rev-parse", "HEAD"), git("status", "--porcelain"), git("diff", "HEAD")


def flash(expected, allow_uncommitted, release):
    if not re.fullmatch(r"[0-9a-f]{7,40}", expected):
        fail(f"--commit needs the approved commit SHA, not {expected!r}.")
    port, commit, changed = check()
    if git("rev-parse", expected) != git("rev-parse", "HEAD"):
        fail(f"{expected} was approved, but the folder is on {commit}.")
    if changed and not allow_uncommitted:
        fail("there are uncommitted changes. Commit them, or pass --allow-uncommitted.")

    source = source_state()
    build = [pio(), "run", "-e", "x3-gh_release" if release else "default"]
    if subprocess.run(build, cwd=ROOT).returncode:
        fail("the build failed. The X3 was not changed.")
    if source_state() != source:
        fail("the source changed during the build. The X3 was not changed.")
    require_free(port)
    if subprocess.run([*build, "--target", "upload", "--upload-port", port], cwd=ROOT).returncode:
        fail("the upload failed. If the X3 does not respond, hold the power button to restart it.")
    # PlatformIO checks the build again before it uploads, so a late edit could still be included.
    if source_state() != source:
        fail("the source changed during the upload. The X3 may be running a build that was not approved.")
    version = verify_boot(serial_lines(BOOT_TIMEOUT_S), commit, release_version() if release else None)
    print(f"OK: the X3 is running {version}" + (f", built from {commit}" if release else ""))


def record(path, seconds):
    if Path(path).exists():
        fail(f"{path} already exists. Choose a new file.")
    require_free(find_port())
    with open(path, "x", buffering=1) as log:
        print(f"Recording to {path} for {seconds} s", flush=True)
        for when, line in serial_lines(seconds):
            log.write(f"{when:.3f} {line}\n")


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    commands = parser.add_subparsers(dest="command", required=True)
    commands.add_parser("check")
    flash_args = commands.add_parser("flash")
    flash_args.add_argument("--commit", required=True, metavar="SHA", help="the approved commit")
    flash_args.add_argument("--allow-uncommitted", action="store_true", help="also flash uncommitted changes")
    flash_args.add_argument("--release", action="store_true", help="flash the release build")
    record_args = commands.add_parser("record")
    record_args.add_argument("file")
    record_args.add_argument("--seconds", type=int, default=600, help="how long to record (default: 600)")
    args = parser.parse_args()

    if args.command == "check":
        check()
    elif args.command == "flash":
        flash(args.commit, args.allow_uncommitted, args.release)
    else:
        record(args.file, args.seconds)


if __name__ == "__main__":
    main()
