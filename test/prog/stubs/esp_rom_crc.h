#pragma once
#include <zlib.h>
#define esp_rom_crc32_le(a, b, c) (uint32_t)crc32(a, b, c)
