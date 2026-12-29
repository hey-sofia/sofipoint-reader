#pragma once

// sofi-zendo is a separate firmware that can share an X3 with the reader: each has one of the two
// firmware slots. An update from the reader writes to the other slot, so it replaces sofi-zendo.
namespace sofi_zendo {

#if FREEINK_DEVICE_X3
// True on an X3 with sofi-zendo's name in the other slot. Does not check that it is complete.
bool installed();

// Checks the whole image, then makes the next restart open it. Returns false, with the reader still
// selected, if it is damaged or cannot be selected. Holds the caller while it reads the image.
bool startNext();

// What to ask before a firmware update: the usual question, unless it would replace sofi-zendo.
const char* updateQuestion(const char* usual);
#else
constexpr bool installed() { return false; }
constexpr const char* updateQuestion(const char* usual) { return usual; }
#endif

}  // namespace sofi_zendo
