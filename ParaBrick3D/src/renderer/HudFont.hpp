#pragma once

#include <cstdint>
#include <filesystem>
#include <string_view>
#include <vector>

namespace parabrick {

char32_t nextCodepoint(std::string_view& text);

struct HudFont {
    struct Glyph {
        char32_t codepoint;
        int x, y, width, height, bearingX, bearingY, advance;
    };

    explicit HudFont(const std::filesystem::path& assets);
    const Glyph& glyph(char32_t codepoint) const;
    int measure(std::string_view text, int size) const;

    int width, height, pixelSize, lineHeight, ascent;
    std::vector<std::uint8_t> pixels;

private:
    std::vector<Glyph> glyphs_;
    std::size_t fallback_{};
};

}
