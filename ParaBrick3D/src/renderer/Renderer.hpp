#pragma once

#include "gameplay/PushSolver.hpp"
#include "scene/Camera.hpp"
#include "scene/SceneTypes.hpp"

#include <GLES3/gl3.h>

#include <vector>

namespace parabrick {

class Renderer {
public:
    Renderer();
    ~Renderer();

    Renderer(const Renderer&) = delete;
    Renderer& operator=(const Renderer&) = delete;

    void render(const parabox::PushSolver& solver, int roomId, const Room& room,
                const OrbitCamera& camera, int width, int height) const;

private:
    struct Mesh {
        GLuint vertexArray{};
        GLuint vertexBuffer{};
        GLsizei vertexCount{};
    };

    struct Uniforms {
        GLint viewProjection, model, normalMatrix, eye;
        GLint color, shininess, emission;
        GLint direction, directionalColor, pointPosition, pointColor;
    };

    GLuint program_{};
    Uniforms uniforms_{};
    Mesh cube_;
    Mesh floor_;

    static Mesh uploadMesh(const std::vector<float>& vertices);
    void draw(const Entity& entity) const;
};

}
