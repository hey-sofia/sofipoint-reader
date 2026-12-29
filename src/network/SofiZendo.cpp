#include "SofiZendo.h"

#if FREEINK_DEVICE_X3

#include <Arduino.h>
#include <HalGPIO.h>
#include <I18n.h>
#include <Logging.h>
#include <Memory.h>
#include <esp_ota_ops.h>
#include <esp_partition.h>
#if __has_include(<mbedtls/sha256.h>)
#include <mbedtls/sha256.h>
#else
// mbedTLS 4 (ESP-IDF 6) moved the one-shot SHA-256 API behind this opt-in.
#define MBEDTLS_DECLARE_PRIVATE_IDENTIFIERS
#include <mbedtls/private/sha256.h>
#endif

#include <algorithm>
#include <cstdint>
#include <cstring>

#include "FirmwareImage.h"
#include "OtaBootSwitch.h"

namespace {

// sofi-zendo keeps this right after the standard app description.
constexpr uint32_t NAME_OFFSET = 0x120;
constexpr char NAME[16] = "SOFI-ZENDO";
constexpr uint32_t CHUNK = 4096;

const esp_partition_t* otherSlot() { return esp_ota_get_next_update_partition(nullptr); }

// The bootloader may start an image without checking it, so a half-written one could hang.
bool complete(const esp_partition_t* slot) {
  const auto read = [slot](const uint32_t at, uint8_t* into, const uint32_t size) {
    return esp_partition_read(slot, at, into, size) == ESP_OK;
  };
  const uint32_t length = firmware_image::hashedLength(read, slot->size);
  if (length == 0) return false;
  const auto chunk = makeUniqueNoThrow<uint8_t[]>(CHUNK);  // too large for the stack
  if (!chunk) {
    LOG_ERR("ZENDO", "OOM: image check");
    return false;
  }

  mbedtls_sha256_context sha;
  mbedtls_sha256_init(&sha);
  bool ok = mbedtls_sha256_starts(&sha, 0) == 0;
  for (uint32_t at = 0; ok && at < length; at += CHUNK) {
    const uint32_t size = std::min(length - at, CHUNK);
    ok = read(at, chunk.get(), size) && mbedtls_sha256_update(&sha, chunk.get(), size) == 0;
  }
  uint8_t found[firmware_image::HASH_BYTES];
  uint8_t expected[firmware_image::HASH_BYTES];
  ok = ok && mbedtls_sha256_finish(&sha, found) == 0 && read(length, expected, sizeof(expected)) &&
       memcmp(found, expected, sizeof(found)) == 0;
  mbedtls_sha256_free(&sha);
  return ok;
}

}  // namespace

bool sofi_zendo::installed() {
  if (!gpio.deviceIsX3()) return false;  // this build also runs on the X4
  const esp_partition_t* slot = otherSlot();
  char name[sizeof(NAME)];
  return slot && esp_partition_read(slot, NAME_OFFSET, name, sizeof(name)) == ESP_OK &&
         memcmp(name, NAME, sizeof(name)) == 0;
}

bool sofi_zendo::startNext() {
  if (!installed()) return false;
  const esp_partition_t* slot = otherSlot();
  const unsigned long start = millis();
  const bool ok = complete(slot);
  LOG_INF("ZENDO", "Image %s, checked in %lu ms", ok ? "complete" : "damaged or unreadable", millis() - start);
  return ok && ota_boot::switchTo(slot);
}

const char* sofi_zendo::updateQuestion(const char* usual) {
  return installed() ? tr(STR_UPDATE_REPLACES_ZENDO) : usual;
}

#endif
