#pragma once

#include "gameplay/LevelLoader.hpp"
#include "renderer/Primitives.hpp"
#include "scene/Particles.hpp"

namespace parabrick {

struct ObjMesh {
    struct Part {
        std::size_t first, count;
        Material material;
    };
    std::vector<Vertex> vertices;
    std::vector<Part> parts;
};

namespace ObjIO {

ObjMesh loadObj(const std::filesystem::path& file);
void exportRoomObj(const Level& level, int roomIndex, const std::filesystem::path& objPath);

}

inline Vec3 linearRgb(Vec3 srgb) {
    return {std::pow(srgb.x, 2.2F), std::pow(srgb.y, 2.2F), std::pow(srgb.z, 2.2F)};
}

struct RoomColors {
    Vec3 floor, wall;
};

inline RoomColors roomColors(Vec3 hsv, float screenRatio, float victory = 0) {
    const float factor = 0.5F - 0.25F * std::log(screenRatio + 0.005F) / std::log(20.0F);
    const float value = hsv.z * factor * (1 + 0.5F * victory);
    const auto shade = [&](float brightness) {
        return linearRgb(hsvToRgb(hsv.x, hsv.y, brightness));
    };
    // 小视窗的墙色会先达到显示上限，给通道留出至少 1.8 倍的明度差。
    const float wall = std::min(value * 2, 1.0F);
    return {shade(std::min(value * 0.9F, wall / 1.8F)), shade(wall)};
}

// 复用房间及组合构件的几何布局，渲染和导出只分别处理最终的三角网格。
class RoomGeometry {
protected:
    ~RoomGeometry() = default;
    enum class Surface { Plain, Wall, Player };
    enum class BoardPass { Main, Miniature, Shadow };
    struct Opening {
        Mat4 model;
        Vec3 color;
    };

    void draw(const Entity& entity, const Mat4& parent = Mat4::identity(), Surface surface = Surface::Plain) const;
    std::vector<Entity> drawBoard(const Level& level, int index, RoomColors colors, float win,
                                  BoardPass pass, const WallProjection* projection,
                                  std::vector<Opening>* openings = nullptr) const;
    void drawDecorations(const Level& level, int index, const WallProjection* projection = nullptr) const;
    void drawGoal(Vec3 center, bool player, Vec3 base, float win, bool miniature) const;
    void drawPlayer(const Mat4& model) const;
    void drawCrate(const Mat4& model) const;
    void drawPortalBody(const Mat4& model, RoomColors colors, const parabox::Room* grid = nullptr,
                        bool flip = false, std::vector<Opening>* openings = nullptr) const;
    void drawPortalTop(const Mat4& model, RoomColors colors) const;

private:
    virtual void drawMesh(const Entity& entity, const Mat4& model, Surface surface,
                          std::size_t first, std::size_t count) const = 0;
    void drawDoor(const Mat4& model, Material material) const;
    void drawWindow(const Mat4& model, Material material) const;
    void drawLamp(Vec3 center, const Room& room, Material trim) const;
};

}
