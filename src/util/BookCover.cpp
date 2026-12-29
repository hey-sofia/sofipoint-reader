#include "BookCover.h"

#include <Bitmap.h>
#include <Epub.h>
#include <FsHelpers.h>
#include <GfxRenderer.h>
#include <HalStorage.h>
#include <Logging.h>
#include <Memory.h>
#include <Xtc.h>

#include "components/themes/BaseTheme.h"

namespace {
// An empty image marks a book without a usable cover.
bool isImage(const std::string& path) {
  HalFile file;
  return Storage.openFileForRead("CVR", path, file) && file.size() > 0;
}
}  // namespace

std::string bookCover::prepare(const std::string& bookPath, const int height) {
  std::string image;
  if (FsHelpers::hasReflowableBookExtension(bookPath)) {
    const auto epub = makeUniqueNoThrow<Epub>(bookPath, "/.crosspoint");
    if (!epub) {
      LOG_ERR("CVR", "OOM: book for cover");
      return {};
    }
    image = epub->getThumbBmpPath(height);
    if (!Storage.exists(image.c_str())) epub->generateThumbBmpFromSource(height);
  } else if (FsHelpers::hasXtcExtension(bookPath)) {
    const auto xtc = makeUniqueNoThrow<Xtc>(bookPath, "/.crosspoint");
    if (!xtc) {
      LOG_ERR("CVR", "OOM: book for cover");
      return {};
    }
    image = xtc->getThumbBmpPath(height);
    if (!Storage.exists(image.c_str()) && xtc->load()) xtc->generateThumbBmp(height);
  }
  if (image.empty() || !isImage(image)) return {};
  return image;
}

bool bookCover::draw(const GfxRenderer& renderer, const std::string& imagePath, const int x, const int y,
                     const int width, const int height) {
  HalFile file;
  if (imagePath.empty() || !Storage.openFileForRead("CVR", imagePath, file)) return false;
  Bitmap bitmap(file);
  return bitmap.parseHeaders() == BmpReaderError::Ok &&
         BaseTheme::drawCoverThumbFill(renderer, bitmap, Rect{x, y, width, height});
}
