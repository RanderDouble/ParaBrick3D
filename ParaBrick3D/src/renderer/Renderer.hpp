#pragma once

#include "renderer/HudFont.hpp"
#include "renderer/HudText.hpp"
#include "scene/ObjIO.hpp"
#include "scene/Workshop.hpp"

#include <GLES3/gl3.h>

#include <array>
#include <map>
#include <vector>

namespace parabrick {

class Renderer : private RoomGeometry {
public:
    explicit Renderer(const std::filesystem::path& assets);
    ~Renderer();

    Renderer(const Renderer&) = delete;
    Renderer& operator=(const Renderer&) = delete;

    void render(const Level& level, const Animation& animation, const Particles& particles,
                const OrbitCamera& camera, const HudText& hud, const Workshop& workshop,
                int width, int height);
    void captureScreenshot(const std::filesystem::path& path, int width, int height) const;

private:
    static constexpr int maxDepth = 3;
    static constexpr int textureSize = 512;
    static constexpr int shadowSize = 1024;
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
        float offsetX{};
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
        GLint textured, mirror, background, preview, player, transition, board, particles;
        GLint wall, ghost, sharedFaces, surface;
        GLint lightViewProjection, useShadow, membrane, phase;
    };

    HudFont font_;
    GLuint program_{};
    Uniforms uniforms_{};
    std::array<std::array<GLuint, 2>, static_cast<std::size_t>(TextureKind::BrushedMetal)> textures_{};
    mutable TextureKind boundTexture_{};
    std::array<Mesh, static_cast<std::size_t>(MeshKind::Door)> meshes_{};
    using MeshKey = std::weak_ptr<const void>;
    mutable std::map<MeshKey, Mesh, std::owner_less<MeshKey>> customMeshes_;
    Mesh stream_{};
    GLuint shadowProgram_{}, shadowFramebuffer_{}, shadowMap_{};
    GLint shadowModel_{}, shadowProjection_{};
    mutable bool shadowPass_{};
    GLuint particleBuffer_{};
    std::array<Portal, maxDepth> portals_{};
    GLuint transition_{};
    int transitionWidth_{}, transitionHeight_{};
    GLuint hudProgram_{}, hudArray_{}, hudBuffer_{}, hudTexture_{};

    static Mesh uploadMesh(const std::vector<Vertex>& vertices);
    void streamVertices(const std::vector<Vertex>& vertices) const;
    void drawScreen() const;
    static void deleteMesh(const Mesh& mesh);
    void drawMesh(const Entity& entity, const Mat4& model, Surface surface,
                  std::size_t first, std::size_t count) const override;
    void drawWorkshop(const Level& level, const Room& room, const Workshop& workshop) const;
    void drawAxes(Vec3 origin, float size = 1) const;
    void drawControlNet(const Entity& object, std::size_t selected) const;
    void drawMembranes(const std::vector<Opening>& openings, float phase) const;
    void bindView(const Room& room, const View& view) const;
    void renderShadow(const Frame& frame, const View& view, const WallProjection& projection) const;
    void drawEntities(const Frame& frame, const View& view, std::vector<Opening>* openings) const;
    void renderRoom(const Frame& frame, const View& view) const;
    void drawGhosts(const std::vector<Entity>& ghosts, const parabox::Room& grid) const;
    void drawPortal(const Frame& frame, const View& view, int index, const Mat4& model,
                    std::vector<Opening>* openings) const;
    void drawParticles(const Particles& particles, int room) const;
    void drawPreviews(const Workshop& workshop, int width, int height) const;
    void drawHud(const HudText& text, const Workshop& workshop, int width, int height) const;
};

}
