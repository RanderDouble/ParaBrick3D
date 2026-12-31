#include "renderer/Renderer.hpp"

#include <algorithm>
#include <cmath>

namespace parabrick {
namespace {

struct Color { float r, g, b, a{1}; };
constexpr Color panel{0.085F, 0.13F, 0.20F, 0.91F};
constexpr Color white{0.94F, 0.97F, 1};
constexpr Color mint{0.31F, 0.96F, 0.80F};
constexpr Color muted{0.75F, 0.83F, 0.94F};

struct Hud {
    const HudFont& font;
    std::vector<float> vertices;

    // 纯色矩形的四个顶点都采样图集左上角的白块。
    void rect(float x, float y, float w, float h, Color color,
              float u0 = 0, float v0 = 0, float u1 = 0, float v1 = 0) {
        for (const int corner : {0, 1, 3, 0, 3, 2}) {
            vertices.insert(vertices.end(), {
                corner & 1 ? x + w : x, corner & 2 ? y + h : y,
                color.r, color.g, color.b, color.a,
                corner & 1 ? u1 : u0, corner & 2 ? v1 : v0
            });
        }
    }

    void text(int x, int centerY, std::string_view value, int size, Color color) {
        const float scale = static_cast<float>(size) / font.pixelSize;
        const float baseline = centerY + std::round((font.ascent - font.lineHeight * 0.5F) * scale);
        const float width = font.width;
        const float height = font.height;
        float pen = 0;
        while (!value.empty()) {
            const auto& g = font.glyph(nextCodepoint(value));
            if (g.height) {
                rect(x + std::round((pen + g.bearingX) * scale), baseline - std::round(g.bearingY * scale),
                     std::round(g.width * scale), std::round(g.height * scale), color,
                     g.x / width, g.y / height, (g.x + g.width) / width, (g.y + g.height) / height);
            }
            pen += g.advance;
        }
    }

    void centered(std::string_view value, int centerY, int height, int size, Color bg, Color fg) {
        const int width = font.measure(value, size);
        const int left = (1024 - width) / 2;
        rect(left - 20, centerY - height / 2, width + 40, height, bg);
        text(left, centerY, value, size, fg);
    }
};

}

void Renderer::drawHud(const HudText& text, const Workshop& workshop, int width, int height) const {
    Hud hud{font_, {}};
    hud.vertices.reserve(128 * 6 * 8);
    const auto flush = [&] {
        glUseProgram(hudProgram_);
        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, hudTexture_);
        glBindVertexArray(hudArray_);
        glBindBuffer(GL_ARRAY_BUFFER, hudBuffer_);
        const auto bytes = static_cast<GLsizeiptr>(hud.vertices.size() * sizeof(float));
        glBufferData(GL_ARRAY_BUFFER, bytes, hud.vertices.data(), GL_STREAM_DRAW);
        glDisable(GL_DEPTH_TEST);
        glDisable(GL_CULL_FACE);
        glEnable(GL_BLEND);
        glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
        glDrawArrays(GL_TRIANGLES, 0, static_cast<GLsizei>(bytes / hudStride));
        hud.vertices.clear();
    };

    using Layout = PreviewLayout;
    const bool files = workshop.active && workshop.tool == Tool::File;
    const auto count = files ? fileActions.size() : workshop.previewCount();
    const auto selected = files ? static_cast<std::size_t>(workshop.fileAction) : workshop.previewIndex();
    if (count) {
        const int half = Layout::halfRow(count);
        hud.rect(Layout::left, Layout::top, Layout::width, Layout::bottom(count) - Layout::top, panel);
        for (std::size_t row = 0; row < count; ++row) {
            const bool active = row == selected;
            const auto y = Layout::centerY(row, count);
            hud.rect(Layout::left + 6, y - half, Layout::width - 12, 2 * half,
                     active ? mint : Color{0.25F, 0.35F, 0.46F, 0.52F});
            const int border = active ? 2 : 1;
            hud.rect(Layout::left + 6 + border, y - half + border, Layout::width - 12 - 2 * border,
                     2 * (half - border), active ? Color{0.07F, 0.27F, 0.30F} : Color{0.10F, 0.16F, 0.24F});
        }
        flush();
        if (!files) drawPreviews(workshop, width, height);
        hud.text(Layout::left + 16, Layout::top + 21, Layout::title(workshop.tool), Layout::fontSize, mint);
        for (std::size_t row = 0; row < count; ++row) {
            const auto label = Layout::label(workshop.tool, row);
            const int x = files ? Layout::left + (Layout::width - font_.measure(label, Layout::fontSize)) / 2
                                : Layout::labelX;
            hud.text(x, Layout::centerY(row, count), label, Layout::fontSize, row == selected ? white : muted);
        }
    }

    const int titleX = text.progress.empty() ? 46 : 46 + font_.measure(text.progress, 26) + 18;
    hud.rect(26, 24, titleX + font_.measure(text.title, 26) + 20 - 26, 56, panel);
    hud.rect(26, 24, 5, 56, mint);
    hud.text(46, 52, text.progress, 26, mint);
    hud.text(titleX, 52, text.title, 26, white);

    const int roomX = 980 - font_.measure(text.room, 22);
    const int modeX = roomX - 20 - font_.measure(text.mode, 22);
    const int detailX = 980 - font_.measure(text.detail, 20);
    const int left = std::min(modeX, detailX) - 18;
    hud.rect(left, 24, 998 - left, 72, panel);
    hud.text(modeX, 46, text.mode, 22, mint);
    hud.text(roomX, 46, text.room, 22, white);
    hud.text(detailX, 74, text.detail, 20, muted);

    if (!text.banner.empty()) hud.centered(text.banner, 52, 56, 26, mint, panel);
    if (!text.toast.empty()) {
        std::string_view message = text.toast;
        // 给左侧最长的建模栏留出空间，长文件名保留结尾。
        while (font_.measure(message, 20) > 592) nextCodepoint(message);
        const int half = font_.measure(message, 20) / 2 + 19;
        const int y = text.shortcuts.empty() ? 669 : 652;
        hud.rect(512 - half, y - 20, half * 2, 40, mint);
        hud.rect(514 - half, y - 18, half * 2 - 4, 36, panel);
        hud.text(531 - half, y, message, 20, white);
    }
    if (text.shortcuts.empty()) {
        hud.centered(text.help, 721, 48, 22, panel, muted);
    } else {
        const int helpWidth = font_.measure(text.help, 20);
        const int keysWidth = font_.measure(text.shortcuts, 18);
        const int width = std::max(helpWidth, keysWidth) + 40;
        hud.rect((1024 - width) / 2, 680, width, 70, panel);
        hud.text((1024 - helpWidth) / 2, 701, text.help, 20, white);
        hud.text((1024 - keysWidth) / 2, 730, text.shortcuts, 18, mint);
    }

    flush();
}

}
