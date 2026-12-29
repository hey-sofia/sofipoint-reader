#pragma once

#include <string>

class GfxRenderer;

// A small black-and-white cover of a book.
namespace bookCover {

// Makes the cover at this height, as drawn, unless the book's cache already has it. That can take
// seconds. A cover that could not be made is not tried again.
// Returns the path of the image, empty when the book has none.
std::string prepare(const std::string& bookPath, int height);
// Fills the slot, cutting off what does not fit. Returns false when the image cannot be read
// or was not made for a slot of this size.
bool draw(const GfxRenderer& renderer, const std::string& imagePath, int x, int y, int width, int height);

}  // namespace bookCover
