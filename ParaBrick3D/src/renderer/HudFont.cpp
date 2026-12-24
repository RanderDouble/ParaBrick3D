#include "renderer/HudFont.hpp"

#include <algorithm>
#include <cmath>
#include <fstream>
#include <stdexcept>

namespace parabrick {
namespace {

bool validScalar(char32_t codepoint) {
    return codepoint <= 0x10ffff && !(codepoint >= 0xd800 && codepoint <= 0xdfff);
}

}

char32_t nextCodepoint(std::string_view& text) {
    if (text.empty()) return U'?';
    const auto first = static_cast<unsigned char>(text.front());
    text.remove_prefix(1);
    if (first < 0x80) return first;
    if (first < 0xc2 || first > 0xf4) return U'?';

    const int count = first < 0xe0 ? 1 : first < 0xf0 ? 2 : 3;
    char32_t codepoint = first & (0x3f >> count);
    for (int i = 0; i < count; ++i) {
        if (text.empty()) return U'?';
        const auto byte = static_cast<unsigned char>(text.front());
        if ((byte & 0xc0) != 0x80) return U'?';
        text.remove_prefix(1);
        codepoint = (codepoint << 6) | (byte & 0x3f);
    }
    constexpr char32_t minimum[]{0, 0x80, 0x800, 0x10000};
    return codepoint >= minimum[count] && validScalar(codepoint) ? codepoint : U'?';
}

HudFont::HudFont(const std::filesystem::path& assets) {
    const auto path = assets / "fonts/hud_font.bin";
    std::ifstream input(path, std::ios::binary | std::ios::ate);
    if (!input) throw std::runtime_error("无法打开字形图集 " + path.string());
    const auto length = input.tellg();
    input.seekg(0);
    const auto require = [&](bool valid) {
        if (!valid) throw std::runtime_error("字形图集格式错误或数据不完整 " + path.string());
    };
    // 与 bake_hud_font.py 的小端定长格式一致，逐字段读取以避开结构体填充。
    const auto word = [&]() {
        unsigned char bytes[2];
        require(bool(input.read(reinterpret_cast<char*>(bytes), 2)));
        return bytes[0] | (bytes[1] << 8);
    };
    const auto signedWord = [&]() {
        const int value = word();
        return value < 0x8000 ? value : value - 0x10000;
    };
    char magic[4];
    require(input.read(magic, 4) && std::string_view(magic, 4) == "PBHF" && word() == 1);
    width = word();
    height = word();
    pixelSize = word();
    lineHeight = word();
    ascent = word();
    const int count = word();
    require(width >= 2 && width <= 2048 && height >= 2 && height <= 2048
            && pixelSize > 0 && pixelSize <= lineHeight && ascent > 0 && ascent <= lineHeight
            && count > 0 && length == 18 + count * 18 + width * height);
    glyphs_.reserve(count);
    for (int i = 0; i < count; ++i) {
        char32_t codepoint = word();
        codepoint |= static_cast<char32_t>(word()) << 16;
        const Glyph g{codepoint, word(), word(), word(), word(), signedWord(), signedWord(), word()};
        require(validScalar(codepoint) && (glyphs_.empty() || glyphs_.back().codepoint < codepoint)
                && g.x + g.width <= width && g.y + g.height <= height && g.advance > 0
                && (codepoint == U' ' || (g.width > 0 && g.height > 0)));
        if (codepoint == U'?') fallback_ = glyphs_.size();
        glyphs_.push_back(g);
    }
    require(glyphs_[fallback_].codepoint == U'?');
    pixels.resize(width * height);
    require(input.read(reinterpret_cast<char*>(pixels.data()), pixels.size())
            && pixels[0] == 255 && pixels[1] == 255 && pixels[width] == 255 && pixels[width + 1] == 255);
}

const HudFont::Glyph& HudFont::glyph(char32_t codepoint) const {
    const auto it = std::lower_bound(glyphs_.begin(), glyphs_.end(), codepoint,
                                    [](const Glyph& g, char32_t c) { return g.codepoint < c; });
    return it != glyphs_.end() && it->codepoint == codepoint ? *it : glyphs_[fallback_];
}

int HudFont::measure(std::string_view text, int size) const {
    float width = 0;
    while (!text.empty()) width += glyph(nextCodepoint(text)).advance;
    return static_cast<int>(std::round(width * size / pixelSize));
}

}
