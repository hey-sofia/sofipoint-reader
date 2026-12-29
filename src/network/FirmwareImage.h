#pragma once

#include <cstdint>

// Finds where an ESP32-C3 firmware image in a flash slot ends. FirmwareFlasher's validateImageFile()
// checks a file instead, and needs its exact size.
namespace firmware_image {

constexpr uint32_t HASH_BYTES = 32;

// The number of bytes covered by the SHA-256 that follows them, or 0 if this is not a whole image.
// `read(at, into, size)` returns false on failure.
template <typename Read>
uint32_t hashedLength(const Read& read, const uint32_t limit) {
  constexpr uint32_t HEADER = 24;
  constexpr uint8_t MAGIC = 0xE9;
  constexpr uint8_t CHIP_C3 = 5;
  constexpr uint8_t MOST_SEGMENTS = 16;
  uint8_t header[HEADER];
  if (limit < HEADER + HASH_BYTES || !read(0, header, HEADER)) return 0;
  const uint8_t segments = header[1];
  const bool hashed = header[23] == 1;
  if (header[0] != MAGIC || segments == 0 || segments > MOST_SEGMENTS || !hashed) return 0;
  if (header[12] != CHIP_C3 || header[13] != 0) return 0;

  uint32_t at = HEADER;
  for (uint8_t i = 0; i < segments; ++i) {
    uint8_t segment[8];  // address, then size
    if (limit - at < sizeof(segment) || !read(at, segment, sizeof(segment))) return 0;
    at += sizeof(segment);
    const uint32_t size = segment[4] | segment[5] << 8 | segment[6] << 16 | static_cast<uint32_t>(segment[7]) << 24;
    if (size > limit - at) return 0;
    at += size;
  }
  at = (at + 16) & ~15u;  // one checksum byte, at the end of a 16-byte row
  return at <= limit - HASH_BYTES ? at : 0;
}

}  // namespace firmware_image
