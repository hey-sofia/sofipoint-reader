#include <gtest/gtest.h>

#include <algorithm>
#include <cstring>
#include <vector>

#include "network/FirmwareImage.h"

namespace {

constexpr uint32_t SLOT = 4096;

// An image with these segment sizes, in an erased slot.
std::vector<uint8_t> image(const std::vector<uint32_t>& segments) {
  std::vector<uint8_t> out(24, 0);
  out[0] = 0xE9;
  out[1] = static_cast<uint8_t>(segments.size());
  out[12] = 5;
  out[23] = 1;
  for (const uint32_t size : segments) {
    out.insert(out.end(), 4, 0);
    for (int shift = 0; shift < 32; shift += 8) out.push_back(static_cast<uint8_t>(size >> shift));
    if (size < SLOT) out.insert(out.end(), size, 0x11);
  }
  out.resize(std::max<size_t>(out.size(), SLOT), 0xFF);
  return out;
}

uint32_t length(const std::vector<uint8_t>& bytes, const uint32_t limit = SLOT) {
  return firmware_image::hashedLength(
      [&](const uint32_t at, uint8_t* into, const uint32_t size) {
        if (at > limit || size > limit - at) return false;
        std::memcpy(into, bytes.data() + at, size);
        return true;
      },
      limit);
}

TEST(FirmwareImage, EndsAfterTheChecksumRow) {
  EXPECT_EQ(length(image({100})), 144u);      // 24 + 8 + 100 = 132
  EXPECT_EQ(length(image({100, 60})), 208u);  // 200
  EXPECT_EQ(length(image({96})), 144u);       // 128 is a full row, so the checksum needs another
}

TEST(FirmwareImage, NeedsRoomForTheHash) {
  EXPECT_EQ(length(image({100}), 176), 144u);
  EXPECT_EQ(length(image({100}), 175), 0u);
}

TEST(FirmwareImage, RefusesWhatIsNotAnImage) {
  EXPECT_EQ(length(std::vector<uint8_t>(SLOT, 0xFF)), 0u);
  for (const int at : {0, 1, 12, 13, 23}) {
    auto bytes = image({100});
    bytes[at] = 0x7F;
    EXPECT_EQ(length(bytes), 0u) << "byte " << at;
  }
  EXPECT_EQ(length(image({})), 0u);
}

TEST(FirmwareImage, RefusesSegmentsPastTheEnd) {
  EXPECT_EQ(length(image({SLOT})), 0u);
  EXPECT_EQ(length(image({0xFFFFFFFF})), 0u);
  EXPECT_EQ(length(image({100, 0xFFFFFF80})), 0u);
}

TEST(FirmwareImage, RefusesWhatCannotBeRead) {
  EXPECT_EQ(firmware_image::hashedLength([](uint32_t, uint8_t*, uint32_t) { return false; }, SLOT), 0u);
}

}  // namespace
