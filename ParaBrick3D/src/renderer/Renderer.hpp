#pragma once

#include "renderer/HudFont.hpp"
#include "renderer/HudText.hpp"
#include "renderer/Primitives.hpp"
#include "scene/Particles.hpp"
#include "scene/Workshop.hpp"

#include <GLES3/gl3.h>

#include <array>
#include <vector>

namespace parabrick {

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

class Renderer {
public:
    explicit Renderer(const std::filesystem::path& assets);
    ~Renderer();

    Renderer(const Renderer&) = delete;
    Renderer& operator=(const Renderer&) = delete;

    void render(const Level& level, const Animation& animation, const Particles& particles,
                const OrbitCamera& camera, const HudText& hud, const Workshop& workshop,
                int width, int height);

private:
    static constexpr int maxDepth = 3;
    static constexpr int textureSize = 512;
    static constexpr GLsizei hudStride = 8 * sizeof(float);

    struct Portal {
        GLuint framebuffer{}, color{}, depth{};
    };

    struct Frame {
        const Level& level;
        const Animation& animation;
        const Particles& particles;
        const Workshop& workshop;
        bool outgoing;
    };

    struct View {
        int room, depth;
        const OrbitCamera* camera;
        int width, height;
        bool mirrored{};
        float screenRatio{};
    };

    struct Mesh {
        GLuint vertexArray{};
        GLuint vertexBuffer{};
        GLsizei vertexCount{};
    };

    struct Uniforms {
        GLint viewProjection, model, normalMatrix, eye;
        GLint color, shininess, emission;
        GLint direction, directionalColor, pointPosition, pointColor;
        GLint textured, mirror, background, preview, player, opacity, board, particles;
        GLint wall, ghost, sharedFaces, surface;
    };

    HudFont font_;
    GLuint program_{};
    Uniforms uniforms_{};
    std::array<std::array<GLuint, 2>, static_cast<std::size_t>(TextureKind::BrushedMetal)> textures_{};
    mutable TextureKind boundTexture_{};
    std::array<Mesh, static_cast<std::size_t>(MeshKind::Door)> meshes_{};
    GLuint particleBuffer_{};
    std::array<Portal, maxDepth> portals_{};
    GLuint transition_{};
    int transitionWidth_{}, transitionHeight_{};
    GLuint hudProgram_{}, hudArray_{}, hudBuffer_{}, hudTexture_{};

    static Mesh uploadMesh(const std::vector<Vertex>& vertices);
    void drawScreen() const;
    void draw(const Entity& entity, const Mat4& parent = Mat4::identity()) const;
    void drawDoor(const Mat4& model, Material material) const;
    void drawWindow(const Mat4& model, Material material) const;
    void drawWall(const Mat4& model, Material material) const;
    void drawWorkshop(const Level& level, const Room& room, const Workshop& workshop) const;
    void drawAxes(Vec3 origin) const;
    void bindView(const Room& room, const View& view) const;
    void renderRoom(const Frame& frame, const View& view) const;
    std::vector<Entity> drawBoard(const Frame& frame, const View& view) const;
    void drawGhosts(const std::vector<Entity>& ghosts, const parabox::Room& grid) const;
    void drawLamp(Vec3 center, const Room& room, Material trim) const;
    void drawGoal(Vec3 center, bool player, Vec3 base, float win, bool miniature) const;
    void drawPlayer(const Mat4& model) const;
    void drawCrate(const Mat4& model) const;
    void drawPortalBody(const Mat4& model, RoomColors colors, const parabox::Room* grid = nullptr,
                        bool flip = false) const;
    void drawPortal(const Frame& frame, const View& view, int index, const Mat4& model) const;
    void drawParticles(const Particles& particles, int room) const;
    void drawPreviews(const Workshop& workshop, int width, int height) const;
    void drawHud(const HudText& text, const Workshop& workshop, int width, int height) const;
};

}
