#pragma once
#include <cstdint>
#include <string>
namespace neo {
// Writes an uncompressed RGB PNG. Used for screenshots only. rows run top to bottom.
bool writePng(const std::string& path, int w, int h, const uint8_t* rgb);
}
