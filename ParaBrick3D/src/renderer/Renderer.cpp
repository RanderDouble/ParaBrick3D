#include "renderer/Renderer.hpp"

#include <stdexcept>
#include <string>

namespace parabrick {
namespace {

constexpr char vertexShader[] = R"(#version 300 es
layout(location = 0) in vec3 aPosition;
layout(location = 1) in vec3 aNormal;
uniform mat4 uViewProjection;
uniform mat4 uModel;
uniform mat3 uNormalMatrix;
out vec3 vPosition;
out vec3 vNormal;

void main() {
    vec4 world = uModel * vec4(aPosition, 1.0);
    vPosition = world.xyz;
    vNormal = uNormalMatrix * aNormal;
    gl_Position = uViewProjection * world;
}
)";

constexpr char fragmentShader[] = R"(#version 300 es
precision highp float;
in vec3 vPosition;
in vec3 vNormal;
uniform vec3 uEye;
uniform vec3 uColor;
uniform float uShininess;
uniform float uEmission;
uniform vec3 uDirection;
uniform vec3 uDirectionalColor;
uniform vec3 uPointPosition;
uniform vec3 uPointColor;
out vec4 fragColor;

vec3 illuminate(vec3 light, vec3 intensity, vec3 normal, vec3 view) {
    float diffuse = max(dot(normal, light), 0.0);
    vec3 halfway = normalize(light + view);
    float specular = diffuse > 0.0 ? pow(max(dot(normal, halfway), 0.0), uShininess) : 0.0;
    return intensity * (uColor * diffuse + vec3(0.22) * specular);
}

void main() {
    vec3 normal = normalize(vNormal);
    vec3 view = normalize(uEye - vPosition);
    vec3 displacement = uPointPosition - vPosition;
    float attenuation = 1.0 / (1.0 + 0.16 * dot(displacement, displacement));
    vec3 color = uColor * (0.24 + uEmission);
    color += illuminate(normalize(uDirection), uDirectionalColor, normal, view);
    color += illuminate(normalize(displacement), uPointColor * attenuation, normal, view);
    fragColor = vec4(pow(clamp(color, 0.0, 1.0), vec3(1.0 / 2.2)), 1.0);
}
)";

GLuint compileShader(GLenum type, const char* source) {
    const GLuint shader = glCreateShader(type);
    glShaderSource(shader, 1, &source, nullptr);
    glCompileShader(shader);
    GLint status = GL_FALSE;
    glGetShaderiv(shader, GL_COMPILE_STATUS, &status);
    if (status != GL_TRUE) {
        GLint length = 0;
        glGetShaderiv(shader, GL_INFO_LOG_LENGTH, &length);
        std::string log(static_cast<std::size_t>(length), '\0');
        glGetShaderInfoLog(shader, length, nullptr, log.data());
        throw std::runtime_error("GLES shader compilation failed: " + log);
    }
    return shader;
}

GLuint linkProgram() {
    const GLuint vertex = compileShader(GL_VERTEX_SHADER, vertexShader);
    const GLuint fragment = compileShader(GL_FRAGMENT_SHADER, fragmentShader);
    const GLuint program = glCreateProgram();
    glAttachShader(program, vertex);
    glAttachShader(program, fragment);
    glLinkProgram(program);
    glDeleteShader(vertex);
    glDeleteShader(fragment);
    GLint status = GL_FALSE;
    glGetProgramiv(program, GL_LINK_STATUS, &status);
    if (status != GL_TRUE) {
        GLint length = 0;
        glGetProgramiv(program, GL_INFO_LOG_LENGTH, &length);
        std::string log(static_cast<std::size_t>(length), '\0');
        glGetProgramInfoLog(program, length, nullptr, log.data());
        throw std::runtime_error("GLES program linking failed: " + log);
    }
    return program;
}

void appendQuad(std::vector<float>& vertices, Vec3 center, Vec3 tangent, Vec3 normal) {
    const Vec3 across = tangent * 0.5F;
    const Vec3 along = cross(normal, tangent) * 0.5F;
    const std::array<Vec3, 4> corners{
        center - across - along, center + across - along,
        center + across + along, center - across + along
    };
    for (const int index : {0, 1, 2, 0, 2, 3}) {
        const auto position = corners[index];
        vertices.insert(vertices.end(), {position.x, position.y, position.z, normal.x, normal.y, normal.z});
    }
}

void uniformVec3(GLint location, Vec3 value) {
    glUniform3f(location, value.x, value.y, value.z);
}

}

Renderer::Renderer() : program_(linkProgram()) {
    uniforms_ = {
        glGetUniformLocation(program_, "uViewProjection"), glGetUniformLocation(program_, "uModel"),
        glGetUniformLocation(program_, "uNormalMatrix"), glGetUniformLocation(program_, "uEye"),
        glGetUniformLocation(program_, "uColor"), glGetUniformLocation(program_, "uShininess"),
        glGetUniformLocation(program_, "uEmission"), glGetUniformLocation(program_, "uDirection"),
        glGetUniformLocation(program_, "uDirectionalColor"), glGetUniformLocation(program_, "uPointPosition"),
        glGetUniformLocation(program_, "uPointColor")
    };

    std::vector<float> cubeVertices;
    for (const Vec3 normal : {Vec3{1, 0, 0}, Vec3{-1, 0, 0}, Vec3{0, 1, 0}, Vec3{0, -1, 0},
                              Vec3{0, 0, 1}, Vec3{0, 0, -1}}) {
        const Vec3 tangent = normal.x == 0.0F ? Vec3{1, 0, 0} : Vec3{0, 0, 1};
        appendQuad(cubeVertices, normal * 0.5F, tangent, normal);
    }
    std::vector<float> floorVertices;
    appendQuad(floorVertices, {}, {1, 0, 0}, {0, 1, 0});
    cube_ = uploadMesh(cubeVertices);
    floor_ = uploadMesh(floorVertices);

    glEnable(GL_DEPTH_TEST);
    glEnable(GL_CULL_FACE);
    glClearColor(0.06F, 0.075F, 0.11F, 1.0F);
}

Renderer::~Renderer() {
    for (const Mesh& mesh : {cube_, floor_}) {
        glDeleteBuffers(1, &mesh.vertexBuffer);
        glDeleteVertexArrays(1, &mesh.vertexArray);
    }
    glDeleteProgram(program_);
}

Renderer::Mesh Renderer::uploadMesh(const std::vector<float>& vertices) {
    Mesh mesh;
    mesh.vertexCount = static_cast<GLsizei>(vertices.size() / 6);
    glGenVertexArrays(1, &mesh.vertexArray);
    glBindVertexArray(mesh.vertexArray);
    glGenBuffers(1, &mesh.vertexBuffer);
    glBindBuffer(GL_ARRAY_BUFFER, mesh.vertexBuffer);
    glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(vertices.size() * sizeof(float)),
                 vertices.data(), GL_STATIC_DRAW);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 6 * sizeof(float), nullptr);
    glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, 6 * sizeof(float),
                          reinterpret_cast<const void*>(3 * sizeof(float)));
    glEnableVertexAttribArray(0);
    glEnableVertexAttribArray(1);
    glBindVertexArray(0);
    return mesh;
}

void Renderer::draw(const Entity& entity) const {
    const Mat4 model = entity.transform.matrix();
    const auto normalMatrix = model.normalMatrix();
    glUniformMatrix4fv(uniforms_.model, 1, GL_FALSE, model.values.data());
    glUniformMatrix3fv(uniforms_.normalMatrix, 1, GL_FALSE, normalMatrix.data());
    uniformVec3(uniforms_.color, entity.material.color);
    glUniform1f(uniforms_.shininess, entity.material.shininess);
    glUniform1f(uniforms_.emission, entity.material.emission);
    const Mesh& mesh = entity.mesh == MeshKind::Cube ? cube_ : floor_;
    glBindVertexArray(mesh.vertexArray);
    glDrawArrays(GL_TRIANGLES, 0, mesh.vertexCount);
}

void Renderer::render(const parabox::PushSolver& solver, int roomId, const Room& room,
                      const OrbitCamera& camera, int width, int height) const {
    glViewport(0, 0, width, height);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    glUseProgram(program_);
    const Mat4 viewProjection = camera.projection(static_cast<float>(width) / height) * camera.view();
    glUniformMatrix4fv(uniforms_.viewProjection, 1, GL_FALSE, viewProjection.values.data());
    uniformVec3(uniforms_.eye, camera.position());
    uniformVec3(uniforms_.direction, room.directional.vector);
    uniformVec3(uniforms_.directionalColor, room.directional.color * room.directional.intensity);
    uniformVec3(uniforms_.pointPosition, room.point.vector);
    uniformVec3(uniforms_.pointColor, room.point.color * room.point.intensity);

    const float centerX = (room.width - 1) * 0.5F;
    const float centerZ = (room.height - 1) * 0.5F;
    draw({{{centerX, -0.145F, centerZ}, {static_cast<float>(room.width), 0.24F,
                                        static_cast<float>(room.height)}},
          {{0.046F, 0.067F, 0.098F}, 20.0F}});
    for (int row = 0; row < room.height; ++row) {
        for (int column = 0; column < room.width; ++column) {
            const float x = static_cast<float>(column);
            const float z = static_cast<float>(row);
            const Vec3 floor = (row + column) % 2 == 0 ? Vec3{0.12F, 0.17F, 0.23F}
                                                       : Vec3{0.10F, 0.145F, 0.20F};
            draw({{{x, 0, z}, {0.97F, 1, 0.97F}}, {floor, 16.0F}, MeshKind::Floor});
        }
    }

    const auto& grid = solver.room(roomId);
    for (const auto cell : grid.walls) {
        const float x = static_cast<float>(cell.x);
        const float z = static_cast<float>(cell.y);
        draw({{{x, 0.36F, z}, {0.96F, 0.72F, 0.96F}}, {{0.18F, 0.23F, 0.31F}, 22.0F}});
        draw({{{x, 0.735F, z}, {0.9F, 0.035F, 0.9F}}, {{0.26F, 0.32F, 0.40F}, 36.0F}});
    }

    const auto drawGoal = [this](parabox::Vec cell, Material material, float cutoutSize, float yaw) {
        const Vec3 center{static_cast<float>(cell.x), 0.012F, static_cast<float>(cell.y)};
        draw({{center, {0.91F, 1, 0.91F}}, material, MeshKind::Floor});
        draw({{{center.x, center.y + 0.002F, center.z}, {cutoutSize, 1, cutoutSize}, yaw},
              {{0.06F, 0.09F, 0.13F}}, MeshKind::Floor});
    };
    for (const auto cell : grid.boxGoals) {
        drawGoal(cell, {{0.88F, 0.44F, 0.09F}, 30.0F, 0.16F}, 0.70F, 0.0F);
    }
    for (const auto cell : grid.playerGoals) {
        drawGoal(cell, {{0.12F, 0.72F, 0.48F}, 30.0F, 0.26F}, 0.58F, 0.78539816F);
    }

    const auto& entities = solver.entities();
    for (std::size_t index = 0; index < entities.size(); ++index) {
        const auto& entity = entities[index];
        if (entity.spot.room != roomId) continue;
        const float x = static_cast<float>(entity.spot.cell.x);
        const float z = static_cast<float>(entity.spot.cell.y);
        if (index == parabox::PushSolver::playerId) {
            draw({{{x, 0.31F, z}, {0.62F, 0.62F, 0.62F}}, {{0.88F, 0.93F, 1.0F}, 50.0F}});
            draw({{{x, 0.63F, z}, {0.33F, 0.026F, 0.33F}, 0.78539816F},
                  {{0.055F, 0.38F, 0.56F}, 42.0F, 0.1F}});
        } else if (entity.inside < 0) {
            draw({{{x, 0.25F, z}, {0.73F, 0.50F, 0.73F}}, {{0.75F, 0.33F, 0.075F}, 16.0F}});
            draw({{{x, 0.51F, z}, {0.57F, 0.035F, 0.57F}}, {{0.92F, 0.54F, 0.17F}, 30.0F}});
        } else {
            draw({{{x, 0.09F, z}, {0.85F, 0.18F, 0.85F}}, {{0.025F, 0.12F, 0.20F}, 30.0F}});
            const Material frame{{0.06F, 0.47F, 0.55F}, 36.0F};
            for (const float offset : {-0.35F, 0.35F}) {
                draw({{{x + offset, 0.45F, z + offset}, {0.15F, 0.9F, 0.15F}}, frame});
                draw({{{x + offset, 0.45F, z - offset}, {0.15F, 0.9F, 0.15F}}, frame});
            }
            const Material rim{{0.15F, 0.72F, 0.69F}, 42.0F, 0.18F};
            for (const float offset : {-0.35F, 0.35F}) {
                draw({{{x + offset, 0.9F, z}, {0.15F, 0.09F, 0.55F}}, rim});
                draw({{{x, 0.9F, z + offset}, {0.85F, 0.09F, 0.15F}}, rim});
            }
        }
    }
}

}
