<p align="center">
  <img src="./docs/images/doggo/panting.svg" width="180" alt="The SofiPoint dog, panting happily">
</p>

# SofiPoint Reader

SofiPoint Reader is a personal fork of [CrossPoint Reader](https://github.com/crosspoint-reader/crosspoint-reader), developed and tested on the Xteink X3. It is not an official CrossPoint or Xteink release.

## What SofiPoint adds

### Reading time and progress

- **Reading Stats**: a screen on the Home menu with your reading time for the last 7 days, day by day, and for earlier weeks. It also shows how many days in a row you have read, your longest sitting in the last 30 days, when you usually read and the time left in your last book.

  <details>
  <summary>Screenshots</summary>

  <table>
    <tr>
      <td width="286" valign="top"><img src="./docs/images/sofipoint/reading-stats.png" width="260" alt="A bar chart of reading time for the last 7 days, with a summary below"><br>The last 7 days.</td>
      <td width="286" valign="top"><img src="./docs/images/sofipoint/reading-stats-earlier.png" width="260" alt="A bar chart of reading time for an earlier week"><br>An earlier week.</td>
    </tr>
  </table>

  </details>

- **A sleep screen that talks**: the Chatty dog sleep screen shows the SofiPoint dog with your current book, its cover and facts about your reading. There are five screens, which take turns: on TV, in space, on the front page of a newspaper, on a clock of the hours you read, and over a city that grows with your reading. The dog also replaces the logo on the start-up screen.

  <details>
  <summary>Screenshots</summary>

  Shown with an example book and reading history.

  <table>
    <tr>
      <td width="33%" valign="top"><img src="./docs/images/sleep-screens/chatty-dog-tv.png" width="260" alt="The dog on an old television, next to a book cover"><br><b>On TV</b>: your book, how far you are through it, and the last 7 days of reading.</td>
      <td width="33%" valign="top"><img src="./docs/images/sleep-screens/chatty-dog-space.png" width="260" alt="The dog in a space helmet, above a rocket flying between two planets"><br><b>In space</b>: the rocket shows how far you are through your book.</td>
      <td width="33%" valign="top"><img src="./docs/images/sleep-screens/chatty-dog-newspaper.png" width="260" alt="A newspaper front page called The Daily Dog"><br><b>In the newspaper</b>: a short report on your reading.</td>
    </tr>
    <tr>
      <td width="33%" valign="top"><img src="./docs/images/sleep-screens/chatty-dog-clock.png" width="260" alt="The dog in the middle of a 24-hour dial"><br><b>On the clock</b>: the hours of the day when you read most.</td>
      <td width="33%" valign="top"><img src="./docs/images/sleep-screens/chatty-dog-city.png" width="260" alt="The dog in a flying saucer over a city at night"><br><b>Over the city</b>: a building for each of the last 14 days, with more windows filled in the more you read.</td>
    </tr>
  </table>

  </details>

- **Time left in the chapter**: the status bar can show how long the rest of the chapter takes at your own speed in that EPUB, in place of the page count. Small marks can also show where chapters start on the book progress bar. Turn them on in **Settings > Reader > Customise Status Bar**.

  <details>
  <summary>Screenshot</summary>

  <table>
    <tr>
      <td width="286" valign="top"><img src="./docs/images/sofipoint/time-left.png" width="260" alt="A book page with a status bar at the bottom"><br>The status bar at the bottom of the page, with 10 minutes left in the chapter and marks where chapters start.</td>
    </tr>
  </table>

  </details>

### Inside a book

- **Find in Book**: a reader menu item that searches the open EPUB for a word or phrase and jumps to a match.

  <details>
  <summary>Screenshots</summary>

  <table>
    <tr>
      <td width="286" valign="top"><img src="./docs/images/sofipoint/find-in-book-search.png" width="260" alt="An on-screen keyboard with the word cat typed in"><br>Type a word or phrase to look for.</td>
      <td width="286" valign="top"><img src="./docs/images/sofipoint/find-in-book.png" width="260" alt="A list of search results for the word cat"><br>Each match is listed with its chapter and the words around it.</td>
    </tr>
  </table>

  </details>

- **Back takes you back**: in an EPUB, after jumping to a chapter, percentage, search result, bookmark or clipping, hold Back to return to the page you were on. A normal press closes the book and keeps your new place. Leaving a book, Back returns to where you opened it: Home, the Library or its folder.
- **Shorter reader menu**: the list menu keeps bookmarks, display options and the less used items in three groups, so there is less to scroll past.

  <details>
  <summary>Screenshot</summary>

  <table>
    <tr>
      <td width="286" valign="top"><img src="./docs/images/sofipoint/reader-menu.png" width="260" alt="A short menu with the book title at the top"><br>The reader menu. Items with an arrow open a group.</td>
    </tr>
  </table>

  </details>

### <img src="./docs/images/doggo/sleeping.svg" width="80" align="center" alt="">&nbsp;&nbsp; Sleep, speed and battery

- **Quicker, clearer power button (X3)**: a moon fills up while you hold Power to sleep, and turns into a sun when the X3 wakes. Let go early to cancel. Waking no longer waits for a full firmware check; that part needs the USB install below. X3s with the UC8279 screen do not show the pictures.

  <details>
  <summary>Screenshots</summary>

  <table>
    <tr>
      <td width="33%" valign="top"><img src="./docs/images/sofipoint/moon-filling.png" width="260" alt="A small crescent moon icon at the top of a book page"><br>Holding Power fills up a moon.</td>
      <td width="33%" valign="top"><img src="./docs/images/sofipoint/moon-full.png" width="260" alt="A small full moon icon at the top of a book page"><br>When the moon is full, the X3 goes to sleep.</td>
      <td width="33%" valign="top"><img src="./docs/images/sofipoint/sun.png" width="260" alt="A small sun icon at the top of the sleep screen"><br>A sun means the X3 is waking up.</td>
    </tr>
  </table>

  </details>

- **Faster sleep screen (X3)**: the sleep image or book cover appears without a blank white screen first. Going to sleep from a book takes about 3 seconds instead of 6. X3s with the UC8279 screen keep CrossPoint's timing.
- **Less waiting for the screen (X3)**: turning several EPUB pages quickly skips the text smoothing on the pages you pass, and still smooths the page you stop on. The moon also appears sooner if you hold Power while the screen is refreshing. If you let go early, the X3 finishes the refresh. X3s with the UC8279 screen keep CrossPoint's timing.
- **Lower power use while reading (X3)**: the processor light-sleeps while a page is on screen and while the screen refreshes. It stays awake when WiFi, Bluetooth or USB is in use.

### <img src="./docs/images/doggo/magnifying-glass.svg" width="80" align="center" alt="">&nbsp;&nbsp; Smaller changes

- **Shorter Home menu**: the Library and Reading Stats come first. Browse Files and file transfer share one Files screen.

  <details>
  <summary>Screenshots</summary>

  <table>
    <tr>
      <td width="286" valign="top"><img src="./docs/images/sofipoint/home.png" width="260" alt="The current book at the top, with a menu of five items below"><br>The Home menu, with the current book at the top.</td>
      <td width="286" valign="top"><img src="./docs/images/sofipoint/files.png" width="260" alt="A list of ways to browse and transfer files"><br>The Files screen.</td>
    </tr>
  </table>

  </details>

- **Longer chapter titles**: in the chapter list, long titles wrap over up to four lines instead of being cut off after one. The toolbar menu's Contents panel still shows one line.

  <details>
  <summary>Screenshot</summary>

  <table>
    <tr>
      <td width="286" valign="top"><img src="./docs/images/sofipoint/chapter-titles.png" width="260" alt="A chapter list with titles that run over several lines"><br>The chapter list in <i>Don Quixote</i>.</td>
    </tr>
  </table>

  </details>

- **Mark as Finished**: a reader menu item that marks an EPUB as finished without paging to the end.
- **Stays awake on a computer (X3)**: auto-sleep waits for up to an hour without use while the X3 is connected to a computer that is on. It still sleeps as usual on a charger.
- **Room for sofi-zendo (X3)**: if sofi-zendo, a small desk companion with its own firmware, is also on the device, the Home menu can open it. A firmware update from the SD card or over WiFi warns you first, because it would replace sofi-zendo.
- **Its own updates**: the on-device update check looks for SofiPoint releases, so it won't replace SofiPoint with CrossPoint.

## <img src="./docs/images/doggo/hard-hat.svg" width="80" align="center" alt="">&nbsp;&nbsp; Install SofiPoint

Download the files from the [latest release](https://github.com/hey-sofia/sofipoint-reader/releases/latest). SofiPoint is tested on the X3. The same firmware runs on the X4, but it hasn't been tested there.

**If your X3 or X4 already runs CrossPoint**, use the SD card:

1. Copy `sofipoint-<version>-x3-x4.bin` to the SD card.
2. On the device, open **Settings → System → SD Card Firmware Update** and choose the file.

Your books, reading progress and settings stay on the card.

**Some devices are locked against USB installs.** If yours is, read [CrossPoint's warning about locked devices](https://github.com/crosspoint-reader/crosspoint-reader#usb-locked-devices-xteink-unlocker) first. Installing SofiPoint on one could leave it unusable.

**On an X3, you can also install over USB.** This includes the quicker start when you wake it. Install [esptool](https://docs.espressif.com/projects/esptool/en/latest/esp32c3/installation.html), connect and wake the X3, then run:

```bash
esptool --chip esp32c3 write-flash 0x0 sofipoint-<version>-x3-usb.bin
```

Use the `x3-usb` file only for the first install, and never on an X4. It clears a few things kept on the device itself, so protected books may need unlocking again. Your settings and books stay on the SD card.

After that, **Settings → System → Check for Updates** finds new SofiPoint releases.

CrossPoint's web installer and release downloads install CrossPoint, not SofiPoint.

To build it yourself, set up the tools as described in [Getting Started](./docs/contributing/getting-started.md), then connect your device and run:

```bash
git clone --recursive https://github.com/hey-sofia/sofipoint-reader
cd sofipoint-reader
pio run -e default --target upload
```

## More about CrossPoint

Everything else comes from CrossPoint. See [CrossPoint's README](https://github.com/crosspoint-reader/crosspoint-reader#readme) for its features, supported devices and how to contribute. The [User Guide](./USER_GUIDE.md) covers how to use the reader, including what SofiPoint adds.
