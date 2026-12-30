#pragma once

#include <cstdint>
#include <filesystem>

namespace parabrick {

bool saveRgbaPng(const std::filesystem::path& path, int width, int height, const std::uint8_t* rgbaTopDown);

}
