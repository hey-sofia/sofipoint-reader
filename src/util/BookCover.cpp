#include "BookCover.h"

#include <Arduino.h>
#include <Bitmap.h>
#include <Epub.h>
#include <FsHelpers.h>
#include <GfxRenderer.h>
#include <HalStorage.h>
#include <Logging.h>
#include <Memory.h>
#include <Txt.h>
#include <Xtc.h>

#include "components/UITheme.h"
#include "components/themes/BaseTheme.h"

namespace {
// An empty image marks a book without a usable cover.
bool isImage(const std::string& path) {
  HalFile file;
  return Storage.openFileForRead("CVR", path, file) && file.size() > 0;
}

// What unpacking and decoding a cover need, so that a shortage is not taken for a bad cover.
constexpr uint32_t MIN_FREE_HEAP = 60 * 1024;
constexpr uint32_t MIN_FREE_BLOCK = 40 * 1024;

constexpr size_t MAX_TRIES = 3;

// Runs make() until it succeeds, at most MAX_TRIES times per book: a cover may be unusable, or may
// only have met a shortage. The marker holds a byte for each try, resets on the way included.
template <typename Book, typename Make>
void tryToMake(const Book& book, const std::string& image, const std::function<void()>& beforeMaking, Make make) {
  if (Storage.exists(image.c_str())) return;
  LOG_DBG("CVR", "Making a cover: %u free, %u in one block", ESP.getFreeHeap(), ESP.getMaxAllocHeap());
  if (ESP.getFreeHeap() < MIN_FREE_HEAP || ESP.getMaxAllocHeap() < MIN_FREE_BLOCK) {
    LOG_ERR("CVR", "Too little memory for a cover");
    return;
  }
  book.setupCacheDir();
  const std::string marker = image + ".tries";
  {
    HalFile file = Storage.open(marker.c_str(), O_RDWR | O_CREAT | O_APPEND);
    if (file && file.size() >= MAX_TRIES) return;
    if (file) file.write("x", 1);
  }
  beforeMaking();
  if (make()) Storage.remove(marker.c_str());
}
}  // namespace

std::string bookCover::prepare(const std::string& bookPath, const int height,
                               const std::function<void()>& beforeMaking) {
  const int pixels = UITheme::coverThumbPixels(height);
  std::string image;
  if (FsHelpers::hasReflowableBookExtension(bookPath)) {
    // Looked for each time, so that a picture added later is found.
    if (Txt::isTxtOrMd(bookPath) && Txt::findCompanionCoverImage(bookPath).empty()) return {};
    const auto epub = makeUniqueNoThrow<Epub>(bookPath, "/.crosspoint");
    if (!epub) {
      LOG_ERR("CVR", "OOM: book for cover");
      return {};
    }
    image = epub->getThumbBmpPath(pixels);
    tryToMake(*epub, image, beforeMaking, [&] { return epub->generateThumbBmpFromSource(pixels); });
  } else if (FsHelpers::hasXtcExtension(bookPath)) {
    const auto xtc = makeUniqueNoThrow<Xtc>(bookPath, "/.crosspoint");
    if (!xtc) {
      LOG_ERR("CVR", "OOM: book for cover");
      return {};
    }
    image = xtc->getThumbBmpPath(pixels);
    tryToMake(*xtc, image, beforeMaking, [&] { return xtc->load() && xtc->generateThumbBmp(pixels); });
  }
  if (image.empty() || !isImage(image)) return {};
  return image;
}

bool bookCover::draw(const GfxRenderer& renderer, const std::string& imagePath, const int x, const int y,
                     const int width, const int height) {
  HalFile file;
  if (imagePath.empty() || !Storage.openFileForRead("CVR", imagePath, file)) return false;
  Bitmap bitmap(file);
  if (bitmap.parseHeaders() != BmpReaderError::Ok) return false;
  // Covers made here fit the slot one way. A BMP beside a text book is copied at its own size.
  if (renderer.bitmapWidth(bitmap) > width && renderer.bitmapHeight(bitmap) > height) return false;
  return BaseTheme::drawCoverThumbFill(renderer, bitmap, Rect{x, y, width, height});
}
