"""Compile the production end-of-book transitions with reader stubs."""

from pathlib import Path
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[1]
source = (ROOT / "src/activities/reader/EpubReaderActivity.cpp").read_text()


def between(start, end):
    return start + source.split(start, 1)[1].split(end, 1)[0]


page_turn = between("bool EpubReaderActivity::pageTurn(bool", "bool EpubReaderActivity::skipPages(")
end_of_book = between("bool EpubReaderActivity::isAtEndOfBook()", "void EpubReaderActivity::onEndOfBookReplaced()")
clear_jumps = between("void EpubReaderActivity::clearPendingJumps()", "bool EpubReaderActivity::saveProgress(int")
toolbar = between("bool EpubReaderActivity::usesToolbarMenu()", "std::string EpubReaderActivity::currentChapterTitle()")
jumps = between("void EpubReaderActivity::pushSavedPosition(", "void EpubReaderActivity::saveLinkStack()") + between(
    "void EpubReaderActivity::restoreSavedPosition()", "void EpubReaderActivity::prepareForSleep()")
header = (ROOT / "src/activities/reader/EpubReaderActivity.h").read_text()
jump_state = "  struct SavedPosition {" + header.split("  struct SavedPosition {", 1)[1].split("  void noteTurnAfterJump();", 1)[0]
mark_case = source.split("case EpubReaderMenuActivity::MenuAction::MARK_FINISHED: {", 1)[1]
mark = "        {\n          RenderLock lock;" + mark_case.split("        {\n          RenderLock lock;", 1)[1].split(
    "        requestUpdate();\n      });", 1
)[0]
place = between("    if (pendingPageJump.has_value()) {", "    if (offsetJump.has_value()) {")

harness = r"""
#include <algorithm>
#include <cassert>
#include <cstdint>
#include <limits>
#include <memory>
#include <optional>
#include <string>
// Like the firmware mutex, this lock cannot be taken twice.
struct RenderLock {
  static inline bool held = false;
  RenderLock() {
    assert(!held);
    held = true;
  }
  ~RenderLock() { held = false; }
};
struct CrossPointSettings {
  enum { READER_MENU_LIST, READER_MENU_TOOLBAR };
  int readerMenuStyle = READER_MENU_TOOLBAR;
} SETTINGS;
namespace bleturner {
void acknowledgeLinkNote() {}
}  // namespace bleturner
namespace pluginevents {
bool replacer = false;
bool anyEndOfBookReplacer() { return replacer; }
}  // namespace pluginevents
unsigned long millis() { return 0; }
#define LOG_DBG(...)
struct Epub {
  int getSpineItemsCount() const { return 3; }
};
struct Section {
  int currentPage = 0;
  int pageCount = 10;
  bool isBuilding() const { return false; }
};
struct EpubReaderActivity {
  std::shared_ptr<Epub> epub = std::make_shared<Epub>();
  std::unique_ptr<Section> section;
  int currentSpineIndex = 0;
  int nextPageNumber = 0;
  int8_t pendingTurnDirection = 0;
  unsigned long lastPageTurnTime = 0;
  bool bookFinished = false;
  bool automaticPageTurnActive = false;
  bool pendingSyncSaveError = false;
  bool pendingPercentJump = false;
  std::optional<uint32_t> pendingOffsetJump;
  std::string pendingAnchor;
  std::optional<uint16_t> pendingPageJump;
  bool saveFails = false;
  int savedSpine = -1;
  int lastSavedSpineIndex = -1;
  bool lastSavedAtEnd = false;
""" + jump_state + r"""
  void noteTurnAfterJump();
  void restoreSavedPosition();
  void clearDeferredReposition() {}
  void clearPendingJumps();
  void requestUpdate() {}
  bool saveProgress(int spine, int, int) {
    if (saveFails) return false;
    savedSpine = spine;
    return true;
  }
  // ReaderActivity's handover to a plugin that replaces the End of book screen.
  void handleEndOfBookReached() {
    bookFinished = true;
    onReturnFromEndOfBook();
  }
  bool pageTurn(bool isForwardTurn);
  bool pageTurnLocked(bool isForwardTurn);
  bool isAtEndOfBook() const;
  bool isPositionAtBookEnd() const;
  bool usesToolbarMenu() const;
  void onReturnFromEndOfBook();
  void markFinished() {
""" + mark + r"""
  }
  void paint() {
    if (section) return;
    section = std::make_unique<Section>();
""" + place + r"""
    section->currentPage = std::min(section->currentPage, section->pageCount - 1);
  }
  void openAt(int spine, int page) {
    currentSpineIndex = spine;
    nextPageNumber = page;
    section.reset();
    paint();
  }
  bool at(int spine, int page) const { return currentSpineIndex == spine && section && section->currentPage == page; }
};
""" + page_turn + jumps + end_of_book + clear_jumps + toolbar + r"""
int main() {
  // Turning past the last page and back keeps the page and leaves no jump for the next chapter.
  EpubReaderActivity turned;
  turned.openAt(2, 9);
  assert(turned.usesToolbarMenu());
  assert(turned.pageTurn(true) && turned.isAtEndOfBook());
  assert(turned.section && !turned.usesToolbarMenu());
  turned.onReturnFromEndOfBook();
  turned.paint();
  assert(turned.at(2, 9) && turned.usesToolbarMenu());
  turned.openAt(1, 0);
  assert(turned.at(1, 0));

  // Marking from mid-book saves the end; going back opens the last page, not an older jump.
  EpubReaderActivity marked;
  marked.openAt(0, 4);
  marked.pendingPageJump = 3;
  marked.pendingPercentJump = true;
  marked.pendingOffsetJump = 7;
  marked.pendingAnchor = "note";
  marked.markFinished();
  assert(marked.isAtEndOfBook() && marked.savedSpine == 3 && !marked.usesToolbarMenu());
  marked.onReturnFromEndOfBook();
  marked.paint();
  assert(marked.at(2, 9));
  assert(!marked.pendingPercentJump && !marked.pendingOffsetJump && marked.pendingAnchor.empty());
  marked.openAt(1, 0);
  assert(marked.at(1, 0));

  // A plugin takes over under the held lock. The book counts as finished until a page loads.
  pluginevents::replacer = true;
  EpubReaderActivity replaced;
  replaced.openAt(2, 9);
  assert(!replaced.pageTurn(true) && replaced.at(2, 9));
  replaced.openAt(0, 4);
  replaced.markFinished();
  assert(!replaced.isAtEndOfBook() && replaced.isPositionAtBookEnd() && replaced.savedSpine == 3);
  replaced.paint();
  assert(replaced.at(2, 9) && !replaced.isPositionAtBookEnd());
  // The chapter list releases the section; an earlier page of the last chapter is not the end.
  replaced.openAt(2, 2);
  replaced.section.reset();
  assert(!replaced.isPositionAtBookEnd());

  // A failed save reports the error and leaves the book where it was, with or without a plugin.
  for (const bool replacer : {false, true}) {
    pluginevents::replacer = replacer;
    EpubReaderActivity failed;
    failed.openAt(0, 4);
    failed.lastSavedSpineIndex = 0;
    failed.lastSavedAtEnd = true;
    failed.saveFails = true;
    failed.markFinished();
    assert(failed.lastSavedSpineIndex == -1 && !failed.lastSavedAtEnd);  // the redraw saves this page again
    assert(failed.pendingSyncSaveError && failed.at(0, 4) && !failed.bookFinished && !failed.isPositionAtBookEnd());
    failed.saveFails = false;
    failed.markFinished();
    assert(failed.savedSpine == 3 && failed.isPositionAtBookEnd());
  }

  // Back returns from a jump, also when the target page was still waiting to be found.
  pluginevents::replacer = false;
  EpubReaderActivity jumped;
  jumped.openAt(0, 4);
  jumped.pushSavedPosition(false);
  jumped.openAt(1, 0);
  jumped.pendingPageJump = 3;
  jumped.restoreSavedPosition();
  jumped.paint();
  assert(jumped.at(0, 4) && jumped.footnoteDepth == 0);

  // Marking as finished is final: Back must not reopen the page from before a jump.
  jumped.pushSavedPosition(false);
  jumped.markFinished();
  assert(jumped.isAtEndOfBook() && jumped.footnoteDepth == 0);
  jumped.openAt(0, 4);

  // Going back resumes a book that counted as finished.
  jumped.pushSavedPosition(false);
  jumped.bookFinished = true;
  jumped.restoreSavedPosition();
  jumped.paint();
  assert(jumped.at(0, 4) && !jumped.bookFinished);

  // Reading on settles at the new place and drops the jumps, but never the link below them.
  const auto turnBackAndForth = [&jumped](const int turns) {
    for (int i = 0; i < turns; i++) jumped.pageTurn(i % 2 == 0);
  };
  jumped.pushSavedPosition(true);
  jumped.openAt(1, 0);
  turnBackAndForth(20);
  assert(jumped.footnoteDepth == 1 && jumped.canReturnFromLink());
  jumped.pushSavedPosition(false);
  jumped.pushSavedPosition(false);
  turnBackAndForth(9);
  assert(jumped.footnoteDepth == 3 && !jumped.canReturnFromLink());
  turnBackAndForth(1);
  assert(jumped.footnoteDepth == 1 && jumped.canReturnFromLink());

  // The oldest place makes room, and the finished screen is not a place to return to.
  for (int page = 1; page <= 4; page++) {
    jumped.openAt(1, page);
    jumped.pushSavedPosition(false);
  }
  assert(jumped.footnoteDepth == 3 && jumped.savedPositions[0].pageNumber == 2);
  jumped.currentSpineIndex = 3;
  jumped.pushSavedPosition(false);
  assert(jumped.savedPositions[2].pageNumber == 4);
}
"""

with tempfile.TemporaryDirectory(prefix="epub-end-of-book-") as directory:
    path = Path(directory)
    (path / "test.cpp").write_text(harness)
    subprocess.run(["c++", "-std=c++20", "-Wall", "-Wextra", "-Werror",
                    str(path / "test.cpp"), "-o", str(path / "test")], check=True)
    subprocess.run([str(path / "test")], check=True)
print("EPUB end of book tests passed")
