#pragma once
#include <stdint.h>
#include <zlib.h>
static inline uint32_t esp_rom_crc32_le(uint32_t c, const uint8_t *b, uint32_t n) { return (uint32_t)crc32(c, b, n); }
