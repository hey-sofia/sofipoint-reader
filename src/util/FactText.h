#pragma once

#include <cstddef>
#include <cstdint>

// Text shared by the screens that show facts about reading.
namespace factText {

// "48 min" or "3 h 55 min".
void duration(char* out, size_t size, uint32_t seconds);
// "21:00" or "9 PM", as set for the clock.
void hour(char* out, size_t size, int hour);
// "21:05" or "9:05 PM", as set for the clock.
void time(char* out, size_t size, int hour, int minute);
// Copies the n-th of the words in a translated list such as "Jan Feb Mar".
void nthWord(char* out, size_t size, const char* words, int n);

}  // namespace factText
