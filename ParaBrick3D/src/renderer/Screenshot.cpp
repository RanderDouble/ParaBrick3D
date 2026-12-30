#include "renderer/Screenshot.hpp"

#include <algorithm>
#include <array>
#include <fstream>
#include <stdexcept>
#include <vector>

namespace parabrick {
namespace {

using Bytes = std::vector<std::uint8_t>;

void bigEndian(Bytes& bytes, std::uint32_t n) {
    for (int shift : {24, 16, 8, 0}) bytes.push_back(n >> shift);
}

std::uint32_t crc32(const Bytes& bytes, std::size_t first) {
    static const auto table = [] {
        std::array<std::uint32_t, 256> values{};
        for (std::uint32_t i = 0; i < values.size(); ++i) {
            auto crc = i;
            for (int bit = 0; bit < 8; ++bit) crc = (crc >> 1) ^ ((crc & 1) ? 0xedb88320U : 0U);
            values[i] = crc;
        }
        return values;
    }();
    std::uint32_t crc = 0xffffffffU;
    for (auto i = first; i < bytes.size(); ++i) crc = (crc >> 8) ^ table[(crc ^ bytes[i]) & 255];
    return ~crc;
}

}

bool saveRgbaPng(const std::filesystem::path& path, int width, int height, const std::uint8_t* rgbaTopDown) {
    if (!rgbaTopDown || width <= 0 || height <= 0) throw std::invalid_argument("invalid RGBA image");
    const auto stride = static_cast<std::uint64_t>(width) * 4 + 1;
    const auto size = stride * height;
    if (size > 0x7ff00000U) throw std::length_error("PNG image too large");
    const auto blocks = (size + 65534) / 65535;
    Bytes png{137, 80, 78, 71, 13, 10, 26, 10};
    png.reserve(63 + size + blocks * 5);
    bigEndian(png, 13);
    png.insert(png.end(), {'I', 'H', 'D', 'R'});
    bigEndian(png, width);
    bigEndian(png, height);
    png.insert(png.end(), {8, 6, 0, 0, 0});
    bigEndian(png, crc32(png, 12));

    bigEndian(png, 2 + size + blocks * 5 + 4);
    const auto start = png.size();
    png.insert(png.end(), {'I', 'D', 'A', 'T', 0x78, 0x01});
    std::uint32_t a = 1, b = 0;
    std::uint64_t column = 0;
    for (std::uint64_t offset = 0; offset < size; offset += 65535) {
        const auto count = std::min<std::uint64_t>(65535, size - offset);
        png.push_back(offset + count == size);
        for (auto length : {count, ~count}) {
            png.push_back(length);
            png.push_back(length >> 8);
        }
        for (std::uint64_t i = 0; i < count; ++i) {
            // 每行第一个字节是滤波方式 0，跨块时继续同一行。
            const auto value = column ? *rgbaTopDown++ : 0;
            if (++column == stride) column = 0;
            png.push_back(value);
            a = (a + value) % 65521;
            b = (b + a) % 65521;
        }
    }
    bigEndian(png, (b << 16) | a);
    bigEndian(png, crc32(png, start));
    bigEndian(png, 0);
    png.insert(png.end(), {'I', 'E', 'N', 'D'});
    bigEndian(png, crc32(png, png.size() - 4));

    if (!path.parent_path().empty()) std::filesystem::create_directories(path.parent_path());
    std::ofstream output(path, std::ios::binary);
    output.exceptions(std::ios::badbit | std::ios::failbit);
    output.write(reinterpret_cast<const char*>(png.data()), png.size());
    output.close();
    return true;
}

}
