#pragma once

#include <string>

class GfxRenderer;

// A small black-and-white cover of a book.
namespace bookCover {

// Makes the cover at this height, as drawn, unless the book's cache already has it. That can take
// seconds. Gives up on a cover after a few failed tries.
// Returns the path of the image, empty when the book has none.
std::string prepare(const std::string& bookPath, int height);
// Fills the slot, cutting off what does not fit. Returns false when the image cannot be read
// or was not made for a slot of this size.
bool draw(const GfxRenderer& renderer, const std::string& imagePath, int x, int y, int width, int height);

}  // namespace bookCover
