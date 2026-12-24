#include "renderer/Renderer.hpp"
#include "renderer/Textures.hpp"

#include <algorithm>
#include <cstddef>
#include <stdexcept>
#include <string>

namespace parabrick {
namespace {

struct ParticleInstance {
    Vec3 center;
    float size;
    Vec3 color;
    float opacity;
};

constexpr char vertexShader[] = R"(#version 300 es
layout(location = 0) in vec3 aPosition;
layout(location = 1) in vec3 aNormal;
layout(location = 2) in vec4 aCenterSize;
layout(location = 3) in vec4 aTint;
uniform mat4 uViewProjection;
uniform mat4 uModel;
uniform mat3 uNormalMatrix;
out vec3 vPosition;
out vec3 vNormal;
out vec3 vLocalPosition;
out vec3 vLocalNormal;
out vec2 vUV;
flat out vec4 vTint;
uniform bool uBackground;
uniform bool uParticles;
uniform bool uGhost;
uniform vec4 uSharedFaces;

void main() {
    if (uParticles) {
        gl_Position = uViewProjection * vec4(aCenterSize.xyz + aPosition * aCenterSize.w, 1.0);
        vTint = aTint;
        return;
    }
    if (uGhost) {
        // 相邻墙格的内部面移出裁剪区，保留顶面与外侧的逐格边线。
        vec4 side = vec4(max(aNormal.xz, 0.0), max(-aNormal.xz, 0.0));
        if (dot(side, uSharedFaces) > 0.0) {
            gl_Position = vec4(0.0, 0.0, -2.0, 1.0);
            return;
        }
    }
    vec4 world = uModel * vec4(aPosition, 1.0);
    vPosition = world.xyz;
    vNormal = uNormalMatrix * aNormal;
    vLocalPosition = aPosition;
    vLocalNormal = aNormal;
    vUV = vec2(0.5 + aPosition.x, 0.5 - aPosition.z);
    if (abs(aNormal.y) < 0.9) {
        vUV = vec2(abs(aNormal.x) > abs(aNormal.z) ? aPosition.z : aPosition.x, aPosition.y) + 0.5;
    }
    if (uBackground) {
        gl_Position = vec4(vUV * 2.0 - 1.0, 0.0, 1.0);
        return;
    }
    gl_Position = uViewProjection * world;
}
)";

constexpr char fragmentShader[] = R"(#version 300 es
precision highp float;
in vec3 vPosition;
in vec3 vNormal;
in vec3 vLocalPosition;
in vec3 vLocalNormal;
in vec2 vUV;
flat in vec4 vTint;
uniform sampler2D uInterior;
uniform sampler2D uAlbedoMap;
uniform sampler2D uNormalMap;
uniform mat4 uModel;
uniform int uSurface;
uniform bool uGhost;
uniform bool uTextured;
uniform bool uMirror;
uniform bool uBackground;
uniform bool uPreview;
uniform bool uPlayer;
uniform bool uBoard;
uniform bool uWall;
uniform bool uParticles;
uniform float uOpacity;
uniform vec3 uEye;
uniform vec3 uColor;
uniform float uShininess;
uniform float uEmission;
uniform vec3 uDirection;
uniform vec3 uDirectionalColor;
uniform vec3 uPointPosition;
uniform vec3 uPointColor;
out vec4 fragColor;

// 每个投影平面的 U、V 轴与顶点阶段的面坐标一致。
vec2 slope(vec2 uv) {
    vec3 n = texture(uNormalMap, uv).rgb * 2.0 - 1.0;
    return n.xy / max(n.z, 0.1);
}

void applySurface(inout vec3 albedo, inout vec3 normal) {
    vec3 axis = abs(vLocalNormal);
    vec3 bump;
    if (uSurface == 1) {
        albedo *= texture(uAlbedoMap, vUV).rgb;
        vec2 s = slope(vUV);
        if (axis.y > 0.9) bump = vec3(s.x, 0.0, -s.y);
        else if (axis.x > axis.z) bump = vec3(0.0, s.y, s.x);
        else bump = vec3(s, 0.0);
    } else {
        // 球、柱与锥面采用三平面混合，避开经线接缝和极点奇异性。
        vec3 w = axis * axis;
        w *= w;
        w /= w.x + w.y + w.z;
        vec2 x = vLocalPosition.zy + 0.5;
        vec2 y = vec2(vLocalPosition.x, -vLocalPosition.z) + 0.5;
        vec2 z = vLocalPosition.xy + 0.5;
        albedo *= texture(uAlbedoMap, x).rgb * w.x + texture(uAlbedoMap, y).rgb * w.y
                + texture(uAlbedoMap, z).rgb * w.z;
        vec2 sx = slope(x), sy = slope(y), sz = slope(z);
        bump = vec3(0.0, sx.y, sx.x) * w.x + vec3(sy.x, 0.0, -sy.y) * w.y + vec3(sz, 0.0) * w.z;
    }
    // 移除模型缩放，将两个纹理切向分量投到真实表面的切平面。
    mat3 axes = mat3(normalize(uModel[0].xyz), normalize(uModel[1].xyz), normalize(uModel[2].xyz));
    vec3 offset = axes * bump;
    normal = normalize(normal + offset - normal * dot(normal, offset));
}

vec3 illuminate(vec3 light, vec3 intensity, vec3 normal, vec3 view, vec3 albedo) {
    float diffuse = max(dot(normal, light), 0.0);
    vec3 halfway = (light + view) / max(length(light + view), 0.0001);
    float specular = diffuse > 0.0 ? pow(max(dot(normal, halfway), 0.0), uShininess) : 0.0;
    if (uBoard) {
        // 棋盘靠明暗表现体积，保留工坊模型的彩色灯光和材质反光。
        float lightness = dot(intensity, vec3(0.2126, 0.7152, 0.0722));
        return lightness * (albedo * diffuse + vec3(0.008) * specular);
    }
    return intensity * (albedo * diffuse + vec3(0.10) * specular);
}

void main() {
    if (uParticles) {
        fragColor = vTint;
        return;
    }
    if (uTextured) {
        fragColor = vec4(texture(uInterior, vec2(uMirror ? 1.0 - vUV.x : vUV.x, vUV.y)).rgb, uOpacity);
        return;
    }
    if (uBackground) {
        vec2 p = vUV - vec2(0.5, 0.54);
        float glow = max(0.0, 1.0 - dot(p, p) * 2.6);
        vec3 sky = pow(uColor, vec3(1.0 / 2.2)) * (0.105 + 0.19 * glow * glow);
        fragColor = vec4(sky, 1.0);
        return;
    }
    vec3 albedo = uColor;
    vec2 rim = abs(vUV - 0.5);
    float edge = max(rim.x, rim.y);
    if (uGhost) {
        vec2 border = (0.5 - rim) / max(fwidth(vUV), vec2(0.00001));
        float distancePx = min(border.x, border.y);
        if (uWall) {
            float layer = abs(vPosition.y - clamp(floor(vPosition.y + 0.5), 1.0, 2.0));
            distancePx = min(distancePx, layer / max(fwidth(vPosition.y), 0.00001));
        }
        float line = 1.0 - smoothstep(0.28, 1.18, distancePx);
        vec3 tint = pow(uColor, vec3(1.0 / 2.2));
        fragColor = vec4(mix(tint, vec3(1.0), 0.32 * line), mix(0.115, 0.56, line));
        return;
    }
    if (uPlayer) {
        // 六个面的局部坐标与立方体一起翻滚。
        float frame = length(max(rim - vec2(0.40), 0.0));
        float aa = max(fwidth(frame) * 0.5, 0.002);
        vec3 wine = vec3(0.045, 0.001, 0.013);
        albedo = mix(uColor, wine, smoothstep(0.061-aa, 0.061+aa, frame));
        float eye = length(vec2(rim.x - 0.236, vUV.y - 0.54));
        aa = max(fwidth(eye) * 0.5, 0.002);
        float rimLight = 1.0 - smoothstep(0.098-aa, 0.11+aa, eye);
        albedo = mix(albedo, vec3(0.76, 0.06, 0.32), rimLight * 0.54);
        albedo = mix(wine, albedo, smoothstep(0.092-aa, 0.092+aa, eye));
    }
    if (uPreview) {
        fragColor = vec4(pow(clamp(albedo, 0.0, 1.0), vec3(1.0 / 2.2)), 1.0);
        return;
    }
    vec3 normal = normalize(vNormal);
    if (uSurface != 0) applySurface(albedo, normal);
    vec3 view = normalize(uEye - vPosition);
    vec3 displacement = uPointPosition - vPosition;
    float attenuation = 1.0 / (1.0 + 0.16 * dot(displacement, displacement));
    vec3 color = albedo * (0.24 + uEmission);
    color += illuminate(normalize(uDirection), uDirectionalColor, normal, view, albedo);
    color += illuminate(displacement / max(length(displacement), 0.0001),
                        uPointColor * attenuation, normal, view, albedo);
    if (!uPlayer && normalize(vNormal).y > 0.99) {
        color += smoothstep(0.46, 0.5, edge) * (uBoard ? 0.075 * uColor : 0.25 * uColor + 0.018);
    }
    if (uWall) {
        float seam = max(0.012, fwidth(edge) * 1.15);
        color *= 1.0 - 0.62 * smoothstep(0.5 - seam, 0.5, edge);
    }
    fragColor = vec4(pow(clamp(color, 0.0, 1.0), vec3(1.0 / 2.2)), 1.0);
}
)";

constexpr char hudVertex[] = R"(#version 300 es
layout(location = 0) in vec2 aPosition;
layout(location = 1) in vec4 aColor;
layout(location = 2) in vec2 aUV;
out vec4 vColor;
out vec2 vUV;
void main() {
    gl_Position = vec4(aPosition * vec2(1.0/512.0, -1.0/384.0) + vec2(-1, 1), 0, 1);
    vColor = aColor;
    vUV = aUV;
}
)";

constexpr char hudFragment[] = R"(#version 300 es
precision highp float;
in vec4 vColor;
in vec2 vUV;
uniform sampler2D uFont;
out vec4 fragColor;
void main() {
    fragColor = vec4(vColor.rgb, texture(uFont, vUV).r * vColor.a);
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

GLuint linkProgram(const char* vertexSource, const char* fragmentSource) {
    const GLuint vertex = compileShader(GL_VERTEX_SHADER, vertexSource);
    const GLuint fragment = compileShader(GL_FRAGMENT_SHADER, fragmentSource);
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

void uniformVec3(GLint location, Vec3 value) {
    glUniform3f(location, value.x, value.y, value.z);
}

void createTexture(GLuint& texture) {
    glGenTextures(1, &texture);
    glBindTexture(GL_TEXTURE_2D, texture);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
}

void uploadMap(GLuint texture, const std::vector<std::uint8_t>& pixels) {
    glBindTexture(GL_TEXTURE_2D, texture);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGB8, TextureMaps::size, TextureMaps::size,
                 0, GL_RGB, GL_UNSIGNED_BYTE, pixels.data());
    glGenerateMipmap(GL_TEXTURE_2D);
}

// 视窗、转场和 HUD 共用单元 0，材质占用单元 1、2。
struct FrameState {
    GLint program, array, buffer, activeTexture, textures[3];
    GLint srcRGB, dstRGB, srcAlpha, dstAlpha;
    GLint equationRGB, equationAlpha, cullMode;
    GLint drawTarget, readTarget, viewport[4], scissorBox[4], winding;
    GLfloat clearColor[4];
    GLboolean blend = glIsEnabled(GL_BLEND);
    GLboolean cull = glIsEnabled(GL_CULL_FACE);
    GLboolean depth = glIsEnabled(GL_DEPTH_TEST);
    GLboolean scissor = glIsEnabled(GL_SCISSOR_TEST);
    GLboolean depthWrite{};

    FrameState() {
        glGetBooleanv(GL_DEPTH_WRITEMASK, &depthWrite);
        glDepthMask(GL_TRUE);
        glGetIntegerv(GL_CURRENT_PROGRAM, &program);
        glGetIntegerv(GL_VERTEX_ARRAY_BINDING, &array);
        glGetIntegerv(GL_ARRAY_BUFFER_BINDING, &buffer);
        glGetIntegerv(GL_BLEND_SRC_RGB, &srcRGB);
        glGetIntegerv(GL_BLEND_DST_RGB, &dstRGB);
        glGetIntegerv(GL_BLEND_SRC_ALPHA, &srcAlpha);
        glGetIntegerv(GL_BLEND_DST_ALPHA, &dstAlpha);
        glGetIntegerv(GL_BLEND_EQUATION_RGB, &equationRGB);
        glGetIntegerv(GL_BLEND_EQUATION_ALPHA, &equationAlpha);
        glGetIntegerv(GL_CULL_FACE_MODE, &cullMode);
        glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &drawTarget);
        glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING, &readTarget);
        glGetIntegerv(GL_VIEWPORT, viewport);
        glGetIntegerv(GL_SCISSOR_BOX, scissorBox);
        glDisable(GL_SCISSOR_TEST);
        glGetIntegerv(GL_FRONT_FACE, &winding);
        glGetFloatv(GL_COLOR_CLEAR_VALUE, clearColor);
        glGetIntegerv(GL_ACTIVE_TEXTURE, &activeTexture);
        for (int i = 2; i >= 0; --i) {
            glActiveTexture(GL_TEXTURE0 + i);
            glGetIntegerv(GL_TEXTURE_BINDING_2D, &textures[i]);
        }
        glDisable(GL_BLEND);
        glBlendEquation(GL_FUNC_ADD);
        glEnable(GL_CULL_FACE);
        glCullFace(GL_BACK);
        glEnable(GL_DEPTH_TEST);
        glClearColor(0, 0, 0, 1);
    }

    ~FrameState() {
        glUseProgram(program);
        glBindVertexArray(array);
        glBindBuffer(GL_ARRAY_BUFFER, buffer);
        for (int i = 0; i < 3; ++i) {
            glActiveTexture(GL_TEXTURE0 + i);
            glBindTexture(GL_TEXTURE_2D, textures[i]);
        }
        glActiveTexture(activeTexture);
        glBindFramebuffer(GL_DRAW_FRAMEBUFFER, drawTarget);
        glBindFramebuffer(GL_READ_FRAMEBUFFER, readTarget);
        glViewport(viewport[0], viewport[1], viewport[2], viewport[3]);
        glScissor(scissorBox[0], scissorBox[1], scissorBox[2], scissorBox[3]);
        (scissor ? glEnable : glDisable)(GL_SCISSOR_TEST);
        glFrontFace(winding);
        glClearColor(clearColor[0], clearColor[1], clearColor[2], clearColor[3]);
        glDepthMask(depthWrite);
        glBlendFuncSeparate(srcRGB, dstRGB, srcAlpha, dstAlpha);
        glBlendEquationSeparate(equationRGB, equationAlpha);
        glCullFace(cullMode);
        (blend ? glEnable : glDisable)(GL_BLEND);
        (cull ? glEnable : glDisable)(GL_CULL_FACE);
        (depth ? glEnable : glDisable)(GL_DEPTH_TEST);
    }
};

}

Renderer::Renderer(const std::filesystem::path& assets)
    : font_(assets), program_(linkProgram(vertexShader, fragmentShader)),
      hudProgram_(linkProgram(hudVertex, hudFragment)) {
    uniforms_ = {
        glGetUniformLocation(program_, "uViewProjection"), glGetUniformLocation(program_, "uModel"),
        glGetUniformLocation(program_, "uNormalMatrix"), glGetUniformLocation(program_, "uEye"),
        glGetUniformLocation(program_, "uColor"), glGetUniformLocation(program_, "uShininess"),
        glGetUniformLocation(program_, "uEmission"), glGetUniformLocation(program_, "uDirection"),
        glGetUniformLocation(program_, "uDirectionalColor"), glGetUniformLocation(program_, "uPointPosition"),
        glGetUniformLocation(program_, "uPointColor"), glGetUniformLocation(program_, "uTextured"),
        glGetUniformLocation(program_, "uMirror"), glGetUniformLocation(program_, "uBackground"),
        glGetUniformLocation(program_, "uPreview"), glGetUniformLocation(program_, "uPlayer"),
        glGetUniformLocation(program_, "uOpacity"), glGetUniformLocation(program_, "uBoard"),
        glGetUniformLocation(program_, "uParticles"), glGetUniformLocation(program_, "uWall"),
        glGetUniformLocation(program_, "uGhost"), glGetUniformLocation(program_, "uSharedFaces"),
        glGetUniformLocation(program_, "uSurface")
    };
    glUseProgram(program_);
    const auto setSampler = [&](const char* name, int unit) {
        const auto location = glGetUniformLocation(program_, name);
        if (location < 0) throw std::runtime_error(std::string("missing GLES sampler: ") + name);
        glUniform1i(location, unit);
    };
    setSampler("uInterior", 0);
    setSampler("uAlbedoMap", 1);
    setSampler("uNormalMap", 2);
    for (std::size_t i = 0; i < textures_.size(); ++i) {
        const auto maps = generateTexture(static_cast<TextureKind>(i + 1));
        glGenTextures(2, textures_[i].data());
        uploadMap(textures_[i][0], maps.albedo);
        uploadMap(textures_[i][1], maps.normal);
    }

    for (std::size_t i = 0; i < meshes_.size(); ++i) {
        meshes_[i] = uploadMesh(primitiveVertices(static_cast<MeshKind>(i)));
    }

    glBindVertexArray(meshes_[static_cast<std::size_t>(MeshKind::Cube)].vertexArray);
    glGenBuffers(1, &particleBuffer_);
    glBindBuffer(GL_ARRAY_BUFFER, particleBuffer_);
    glBufferData(GL_ARRAY_BUFFER, Particles::capacity * sizeof(ParticleInstance), nullptr, GL_STREAM_DRAW);
    glVertexAttribPointer(2, 4, GL_FLOAT, GL_FALSE, sizeof(ParticleInstance), nullptr);
    glVertexAttribPointer(3, 4, GL_FLOAT, GL_FALSE, sizeof(ParticleInstance),
                          reinterpret_cast<const void*>(offsetof(ParticleInstance, color)));
    glVertexAttribDivisor(2, 1);
    glVertexAttribDivisor(3, 1);

    glGenVertexArrays(1, &hudArray_);
    glBindVertexArray(hudArray_);
    glGenBuffers(1, &hudBuffer_);
    glBindBuffer(GL_ARRAY_BUFFER, hudBuffer_);
    glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, hudStride, nullptr);
    glVertexAttribPointer(1, 4, GL_FLOAT, GL_FALSE, hudStride,
                          reinterpret_cast<const void*>(2 * sizeof(float)));
    glVertexAttribPointer(2, 2, GL_FLOAT, GL_FALSE, hudStride,
                          reinterpret_cast<const void*>(6 * sizeof(float)));
    glEnableVertexAttribArray(0);
    glEnableVertexAttribArray(1);
    glEnableVertexAttribArray(2);
    glBindBuffer(GL_ARRAY_BUFFER, 0);
    glBindVertexArray(0);

    createTexture(transition_);
    createTexture(hudTexture_);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_R8, font_.width, font_.height, 0, GL_RED,
                 GL_UNSIGNED_BYTE, font_.pixels.data());
    glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
    font_.pixels.clear();
    font_.pixels.shrink_to_fit();
    glUseProgram(hudProgram_);
    glUniform1i(glGetUniformLocation(hudProgram_, "uFont"), 0);
    glUseProgram(0);

    for (auto& portal : portals_) {
        createTexture(portal.color);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
        const int levels = 1 + static_cast<int>(std::log2(textureSize));
        glTexStorage2D(GL_TEXTURE_2D, levels, GL_RGBA8, textureSize, textureSize);
        glGenRenderbuffers(1, &portal.depth);
        glBindRenderbuffer(GL_RENDERBUFFER, portal.depth);
        glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH_COMPONENT24, textureSize, textureSize);
        glGenFramebuffers(1, &portal.framebuffer);
        glBindFramebuffer(GL_FRAMEBUFFER, portal.framebuffer);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, portal.color, 0);
        glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, portal.depth);
        if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) {
            throw std::runtime_error("incomplete portal framebuffer");
        }
    }
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glBindRenderbuffer(GL_RENDERBUFFER, 0);
    glBindTexture(GL_TEXTURE_2D, 0);
    glEnable(GL_DEPTH_TEST);
    glEnable(GL_CULL_FACE);
}

Renderer::~Renderer() {
    for (const auto& pair : textures_) glDeleteTextures(2, pair.data());
    for (const auto& portal : portals_) {
        glDeleteFramebuffers(1, &portal.framebuffer);
        glDeleteRenderbuffers(1, &portal.depth);
        glDeleteTextures(1, &portal.color);
    }
    glDeleteTextures(1, &transition_);
    glDeleteTextures(1, &hudTexture_);
    glDeleteBuffers(1, &particleBuffer_);
    glDeleteBuffers(1, &hudBuffer_);
    glDeleteVertexArrays(1, &hudArray_);
    glDeleteProgram(hudProgram_);
    for (const Mesh& mesh : meshes_) {
        glDeleteBuffers(1, &mesh.vertexBuffer);
        glDeleteVertexArrays(1, &mesh.vertexArray);
    }
    glDeleteProgram(program_);
}

Renderer::Mesh Renderer::uploadMesh(const std::vector<Vertex>& vertices) {
    Mesh mesh;
    mesh.vertexCount = static_cast<GLsizei>(vertices.size());
    glGenVertexArrays(1, &mesh.vertexArray);
    glBindVertexArray(mesh.vertexArray);
    glGenBuffers(1, &mesh.vertexBuffer);
    glBindBuffer(GL_ARRAY_BUFFER, mesh.vertexBuffer);
    glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(vertices.size() * sizeof(Vertex)),
                 vertices.data(), GL_STATIC_DRAW);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(Vertex), nullptr);
    glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, sizeof(Vertex),
                          reinterpret_cast<const void*>(offsetof(Vertex, normal)));
    glEnableVertexAttribArray(0);
    glEnableVertexAttribArray(1);
    glBindVertexArray(0);
    return mesh;
}

void Renderer::drawScreen() const {
    const Mesh& floor = meshes_[static_cast<std::size_t>(MeshKind::Floor)];
    glBindVertexArray(floor.vertexArray);
    glDrawArrays(GL_TRIANGLES, 0, floor.vertexCount);
}

void Renderer::draw(const Entity& entity, const Mat4& parent) const {
    const Mat4 model = parent * entity.transform.matrix();
    if (entity.mesh == MeshKind::Door) return drawDoor(model, entity.material);
    if (entity.mesh == MeshKind::Window) return drawWindow(model, entity.material);
    if (entity.mesh == MeshKind::Wall) return drawWall(model, entity.material);
    const auto normalMatrix = model.normalMatrix();
    glUniformMatrix4fv(uniforms_.model, 1, GL_FALSE, model.values.data());
    glUniformMatrix3fv(uniforms_.normalMatrix, 1, GL_FALSE, normalMatrix.data());
    uniformVec3(uniforms_.color, entity.material.color);
    glUniform1f(uniforms_.shininess, entity.material.shininess);
    glUniform1f(uniforms_.emission, entity.material.emission);
    const auto kind = entity.material.texture;
    if (kind != TextureKind::None && kind != boundTexture_) {
        const auto& maps = textures_.at(static_cast<std::size_t>(kind) - 1);
        glActiveTexture(GL_TEXTURE1);
        glBindTexture(GL_TEXTURE_2D, maps[0]);
        glActiveTexture(GL_TEXTURE2);
        glBindTexture(GL_TEXTURE_2D, maps[1]);
        glActiveTexture(GL_TEXTURE0);
        boundTexture_ = kind;
    }
    const bool curved = entity.mesh == MeshKind::Sphere || entity.mesh == MeshKind::Cylinder
                     || entity.mesh == MeshKind::Cone || entity.mesh == MeshKind::Prism;
    glUniform1i(uniforms_.surface, kind == TextureKind::None ? 0 : (curved ? 2 : 1));
    const Mesh& mesh = meshes_.at(static_cast<std::size_t>(entity.mesh));
    glBindVertexArray(mesh.vertexArray);
    glDrawArrays(GL_TRIANGLES, 0, mesh.vertexCount);
}

void Renderer::drawDoor(const Mat4& model, Material material) const {
    const Material trim{material.color * 0.44F, material.shininess, material.emission, material.texture};
    draw({{{0, -0.46F, 0}, {1, 0.08F, 0.74F}}, material}, model);
    for (float x : {-0.41F, 0.41F}) {
        draw({{{x, -0.39F, 0}, {0.18F, 0.22F, 1}}, trim, MeshKind::Frustum}, model);
        draw({{{x, 0.05F, 0}, {0.10F, 0.66F, 0.58F}}, material, MeshKind::Cylinder}, model);
    }
    draw({{{0, 0.43F, 0}, {1, 0.10F, 0.88F}}, trim}, model);
    draw({{{0, 0.49F, 0}, {0.72F, 0.02F, 0.77F}}, material}, model);
}

void Renderer::drawWindow(const Mat4& model, Material material) const {
    const Material pane{material.color * 0.30F + Vec3{0.04F, 0.26F, 0.36F},
                        material.shininess, material.emission + 0.52F, material.texture};
    draw({{{}, {0.86F, 0.82F, 0.28F}}, pane}, model);
    for (float side : {-1.0F, 1.0F}) {
        draw({{{0, side * 0.455F, 0}, {1, 0.09F, 1}}, material}, model);
        draw({{{side * 0.46F, 0, 0}, {0.08F, 0.82F, 1}}, material}, model);
    }
    draw({{{}, {0.055F, 0.82F, 0.74F}}, material}, model);
}

void Renderer::drawWall(const Mat4& model, Material material) const {
    draw({{}, material, MeshKind::Cube}, model);
}

void Renderer::drawAxes(Vec3 origin) const {
    const auto axes = Mat4::translate(origin);
    const auto arrow = [&](const Mat4& orientation, Vec3 color) {
        const auto model = axes * orientation;
        const Material outline{{0.002F, 0.006F, 0.012F}};
        draw({{{0, 0.4F, 0}, {0.093F, 0.8F, 0.093F}}, outline, MeshKind::Cylinder}, model);
        draw({{{0, 0.89F, 0}, {0.24F, 0.3F, 0.24F}}, outline, MeshKind::Cone}, model);
        draw({{{0, 0.4F, 0}, {0.056F, 0.8F, 0.056F}}, {color}, MeshKind::Cylinder}, model);
        draw({{{0, 0.89F, 0}, {0.18F, 0.22F, 0.18F}}, {color}, MeshKind::Cone}, model);
    };
    // 坐标轴覆盖选中物体，三个轴的指示色独立于房间照明。
    glDisable(GL_DEPTH_TEST);
    glUniform1i(uniforms_.preview, GL_TRUE);
    arrow(Mat4::rotate({0, 0, 1}, -1.570796327F), {1, 0.025F, 0.02F});
    arrow(Mat4::identity(), {0.025F, 1, 0.09F});
    arrow(Mat4::rotate({1, 0, 0}, 1.570796327F), {0.035F, 0.23F, 1});
    draw({{origin, {0.10F, 0.10F, 0.10F}}, {{1, 1, 1}}, MeshKind::Sphere});
    glUniform1i(uniforms_.preview, GL_FALSE);
    glEnable(GL_DEPTH_TEST);
}

void Renderer::drawWorkshop(const Level& level, const Room& room, const Workshop& workshop) const {
    if (workshop.tool == Tool::Light) {
        draw({{room.point.vector, {0.34F, 0.34F, 0.34F}}, {room.point.color * 0.65F, 32, 1.0F}, MeshKind::Sphere});
        if (workshop.pointLight()) drawAxes(room.point.vector);
        return;
    }
    if (workshop.tool == Tool::Level || workshop.tool == Tool::Model) {
        const Mat4 cursor = Mat4::translate(workshop.cursorPosition(level));
        const Material glow{{1.0F, 0.54F, 0.035F}, 32, 1.25F};
        for (float side : {-0.46F, 0.46F}) {
            draw({{{side, 0, 0}, {0.052F, 0.074F, 0.97F}}, glow}, cursor);
            draw({{{0, 0, side}, {0.87F, 0.074F, 0.052F}}, glow}, cursor);
        }
    }
    if (workshop.tool == Tool::Level) return;
    if (const auto* selected = workshop.selected(room)) {
        drawAxes(selected->transform.position);
    }
}

void Renderer::bindView(const Room& room, const View& view) const {
    glBindFramebuffer(GL_FRAMEBUFFER, view.depth == 0 ? 0 : portals_[view.depth - 1].framebuffer);
    glViewport(0, 0, view.width, view.height);
    glUniform1i(uniforms_.preview, view.depth > 0);
    glFrontFace(view.mirrored ? GL_CW : GL_CCW);
    if (view.depth > 0) {
        const auto projection = previewProjection(room.width, room.height);
        glUniformMatrix4fv(uniforms_.viewProjection, 1, GL_FALSE, projection.values.data());
        return;
    }
    const float aspect = static_cast<float>(view.width) / view.height;
    auto viewProjection = view.camera->projection(aspect) * view.camera->view();
    auto eye = view.camera->position();
    if (view.mirrored) {
        viewProjection = viewProjection * Mat4::translate({room.width - 1.0F, 0, 0}) * Mat4::scale({-1, 1, 1});
        eye.x = room.width - 1 - eye.x;
    }
    glUniformMatrix4fv(uniforms_.viewProjection, 1, GL_FALSE, viewProjection.values.data());
    // 默认光源保持无彩色房间中性，工坊改过灯色后让棋盘也响应彩光。
    const bool defaultLights = colorIndex(lightColors, room.directional.color) == 0
                            && colorIndex(lightColors, room.point.color) == 1;
    glUniform1i(uniforms_.board, defaultLights);
    uniformVec3(uniforms_.eye, eye);
    uniformVec3(uniforms_.direction, room.directional.vector);
    uniformVec3(uniforms_.directionalColor, room.directional.color * room.directional.intensity);
    uniformVec3(uniforms_.pointPosition, room.point.vector);
    uniformVec3(uniforms_.pointColor, room.point.color * room.point.intensity);
}

void Renderer::drawLamp(Vec3 center, const Room& room, Material trim) const {
    const auto model = Mat4::translate(center);
    draw({{{0, 2.36F, 0.68F}, {0.105F, 0.40F, 0.105F}, 0, 1.570796327F},
          trim, MeshKind::Cylinder}, model);
    const auto light = room.directional.color;
    const Material glow{{light.x, light.y * 0.63F, light.z * 0.23F}, 48, 0.80F};
    draw({{{0, 2.12F, 0.88F}, {0.44F, 0.44F, 0.44F}}, glow, MeshKind::Sphere}, model);
    draw({{{0, 2.45F, 0.88F}, {0.43F, 0.29F, 0.43F}}, trim, MeshKind::Cone}, model);
}

std::vector<Entity> Renderer::drawBoard(const Frame& frame, const View& view) const {
    const auto& room = frame.level.rooms[view.room];
    const auto& grid = frame.level.solver.room(view.room);
    const auto [floor, wall] = roomColors(room.hsv, view.screenRatio, frame.particles.victory());
    const Vec3 base = floor * 0.36F;
    const float w = static_cast<float>(room.width);
    const float h = static_cast<float>(room.height);
    const float cx = (w - 1) * 0.5F;
    const float cz = (h - 1) * 0.5F;
    constexpr float cutHeight = 0.06F;
    WallProjection projection{};
    std::vector<Entity> ghosts;
    const Material stone{wall, 40, 0, TextureKind::Stone};
    const Material footing{wall * 0.44F, 40, 0, TextureKind::Stone};
    const Material trim{wall * 0.20F + Vec3{0.045F, 0.038F, 0.035F}, 58, 0.05F, TextureKind::BrushedMetal};
    const int lampSpacing = room.width >= 7 ? 4 : 3;
    int lastLamp = -lampSpacing;
    if (!view.depth) {
        projection = view.camera->wallProjection(room.width, room.wallHeight(), view.mirrored);
        glDisable(GL_DEPTH_TEST);
        glDisable(GL_CULL_FACE);
        glUniform1i(uniforms_.background, GL_TRUE);
        uniformVec3(uniforms_.color, floor);
        drawScreen();
        glUniform1i(uniforms_.background, GL_FALSE);
        glEnable(GL_CULL_FACE);
        glEnable(GL_DEPTH_TEST);
        draw({{{cx, -0.21F, cz}, {w + 0.06F, 0.41F, h + 0.06F}}, {base, 18}});
        draw({{{cx, -0.30F, cz}, {w + 0.075F, 0.046F, h + 0.075F}}, {wall, 24, 0.3F}});
    }

    for (int row = 0; row < room.height; ++row) {
        for (int column = 0; column < room.width; ++column) {
            const parabox::Vec cell{column, row};
            const auto center = position(cell);
            const float x = center.x, z = center.z;
            if (view.depth) {
                const auto color = grid.walls.count(cell) ? wall : floor;
                draw({{center, {1, 1, 1}}, {color}, MeshKind::Floor});
                continue;
            }
            if (grid.walls.count(cell)) {
                const bool cut = wallOccludesFloor(grid, cell, projection);
                glUniform1i(uniforms_.wall, GL_TRUE);
                if (cut) {
                    draw({{{x, cutHeight * 0.5F, z}, {1, cutHeight, 1}}, footing});
                    const float top = room.wallHeight(row);
                    ghosts.push_back({{{x, (top + cutHeight) * 0.5F, z}, {1, top - cutHeight, 1}}, {wall}});
                    glUniform1i(uniforms_.wall, GL_FALSE);
                    continue;
                }
                for (float y = 0.5F; y < room.wallHeight(row); y += 1.0F) {
                    draw({{{x, y, z}, {1, 1, 1}}, stone});
                }
                glUniform1i(uniforms_.wall, GL_FALSE);
                if ((column == 0 || column == room.width - 1) && (row == 0 || row == room.height - 1)) {
                    const float px = x + (column ? 0.49F : -0.49F);
                    const float pz = z + (row ? 0.49F : -0.49F);
                    draw({{{px, 1.50F, pz}, {0.36F, 2.80F, 0.36F}}, trim, MeshKind::Prism});
                    draw({{{px, 0.10F, pz}, {0.46F, 0.20F, 0.46F}}, trim, MeshKind::Frustum});
                    draw({{{px, 2.92F, pz}, {0.46F, 0.20F, 0.46F}, 0, 3.14159265F}, trim, MeshKind::Frustum});
                }
                // 厚墙在最靠近通道的一排挂灯，避开窗口和相邻灯具。
                if (row <= room.height / 2 && row + 1 < room.height && !grid.walls.count({column, row + 1})) {
                    if (room.width >= 6 && column == room.width / 2) {
                        draw({{{x, 1.56F, z + 0.51F}, {0.76F, 0.62F, 0.07F}}, trim, MeshKind::Window});
                    } else if (column - lastLamp >= lampSpacing) {
                        drawLamp(center, room, trim);
                        lastLamp = column;
                    }
                }
                continue;
            }

            const float check = (row + column) % 2 ? 0.94F : 1.0F;
            draw({{center, {0.975F, 1, 0.975F}}, {floor * check, 28, 0, TextureKind::Tile}, MeshKind::Floor});
            // 门框只占底层，通道上方敞开。
            if (column && row && column + 1 < room.width && row + 1 < room.height) continue;
            for (const auto side : {parabox::Vec{0, 1}, {1, 0}, {0, -1}, {-1, 0}}) {
                if (grid.contains(cell + side)) continue;
                const auto edge = center + position(side) * 0.455F;
                const auto yaw = std::atan2(static_cast<float>(side.x), static_cast<float>(side.y));
                const bool cut = dot(position(side), projection.ray) < -0.0001F;
                const Transform doorway{edge + Vec3{0, doorHeight * 0.5F, 0}, {0.96F, doorHeight, 0.16F}, yaw};
                if (cut) {
                    draw({{edge + Vec3{0, cutHeight * 0.5F, 0}, {0.96F, cutHeight, 0.16F}, yaw}, footing});
                    ghosts.push_back({doorway, {wall}, MeshKind::Door});
                } else {
                    draw({doorway, {wall, 30, 0.38F, TextureKind::BrushedMetal}, MeshKind::Door});
                }
            }
        }
    }

    const auto goals = [&](const std::set<parabox::Vec>& cells, bool player) {
        for (const auto cell : cells) {
            drawGoal(position(cell), player, base, frame.particles.victory(), view.depth > 0);
        }
    };
    goals(grid.boxGoals, false);
    goals(grid.playerGoals, true);
    const auto distanceSquared = [&](const Entity& ghost) {
        const auto offset = ghost.transform.position - projection.eye;
        return dot(offset, offset);
    };
    std::stable_sort(ghosts.begin(), ghosts.end(), [&](const Entity& a, const Entity& b) {
        return distanceSquared(a) > distanceSquared(b);
    });
    return ghosts;
}

void Renderer::drawGhosts(const std::vector<Entity>& ghosts, const parabox::Room& grid) const {
    if (ghosts.empty()) return;
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glDepthMask(GL_FALSE);
    glUniform1i(uniforms_.ghost, GL_TRUE);
    for (const auto& ghost : ghosts) {
        const bool door = ghost.mesh == MeshKind::Door;
        glUniform1i(uniforms_.wall, !door);
        if (door) {
            glUniform4f(uniforms_.sharedFaces, 0, 0, 0, 0);
            const auto model = ghost.transform.matrix();
            for (float x : {-0.41F, 0.41F}) {
                draw({{{x, -0.035F, 0}, {0.10F, 0.83F, 0.58F}}, ghost.material}, model);
            }
            draw({{{0, 0.44F, 0}, {1, 0.12F, 0.88F}}, ghost.material}, model);
        } else {
            const int x = static_cast<int>(ghost.transform.position.x);
            const int z = static_cast<int>(ghost.transform.position.z);
            glUniform4f(uniforms_.sharedFaces, grid.walls.count({x + 1, z}), grid.walls.count({x, z + 1}),
                        grid.walls.count({x - 1, z}), grid.walls.count({x, z - 1}));
            draw(ghost);
        }
    }
    glUniform1i(uniforms_.wall, GL_FALSE);
    glUniform1i(uniforms_.ghost, GL_FALSE);
    glDepthMask(GL_TRUE);
    glDisable(GL_BLEND);
}

void Renderer::drawGoal(Vec3 center, bool player, Vec3 base, float win, bool miniature) const {
    const auto tint = linearRgb(player ? hsvToRgb(0.9F, 0.74F, 1) : crateColor);
    const Material glow{tint + Vec3{0.42F, 0.42F, 0.42F} * win, 30, 0.48F};
    const Material inset{base * (1 - win) + glow.color * win};
    const float angle = player ? 0.785398F * (1 - win) : 0;
    const auto model = Mat4::translate(center) * Mat4::rotate({0, 1, 0}, angle);
    const auto square = [&](float size, float y, Material material) {
        draw({{{0, y, 0}, {size, 1, size}}, material, MeshKind::Floor}, model);
    };
    if (player) {
        square(0.67F + 0.43F * win, 0.016F, glow);
        square(0.53F, 0.018F, inset);
        square(0.38F, 0.020F, glow);
        square(0.23F, 0.022F, inset);
    } else {
        square(0.88F + 0.1F * win, 0.016F, glow);
        square(miniature ? 0.56F : 0.70F, 0.018F, inset);
    }
}

void Renderer::drawPlayer(const Mat4& model) const {
    const Material shell{linearRgb(playerColor), 45, 0.12F};
    glUniform1i(uniforms_.player, GL_TRUE);
    draw({{{}, {1, 1, 1}}, shell}, model);
    glUniform1i(uniforms_.player, GL_FALSE);
}

void Renderer::drawCrate(const Mat4& model) const {
    const auto orange = linearRgb(crateColor);
    const Material wood{orange, 22, 0.05F, TextureKind::WoodCrate};
    const Material gold{linearRgb(hsvToRgb(0.11F, 0.65F, 1)), 34, 0.10F, TextureKind::BrushedMetal};
    draw({{{0, 0.50F, 0}, {0.90F, 0.94F, 0.90F}}, wood}, model);
    draw({{{0, 0.04F, 0}, {0.94F, 0.08F, 0.94F}}, gold}, model);
    draw({{{0, 0.94F, 0}, {0.94F, 0.08F, 0.94F}}, gold}, model);
    draw({{{0, 0.985F, 0}, {0.84F, 0.03F, 0.84F}}, wood}, model);
}

void Renderer::drawPortalBody(const Mat4& model, RoomColors colors, const parabox::Room* grid, bool flip) const {
    const auto [floor, wall] = colors;
    const Material body{wall, 38, 0.08F, TextureKind::BrushedMetal};
    const Material recess{floor * 0.065F, 16};

    draw({{{0, 0.05F, 0}, {0.96F, 0.10F, 0.96F}}, body}, model);
    draw({{{0, 0.50F, 0}, {0.72F, 0.80F, 0.72F}}, recess}, model);
    draw({{{0, 0.95F, 0}, {0.96F, 0.10F, 0.96F}}, body}, model);

    for (const auto side : {parabox::Vec{0, 1}, {1, 0}, {0, -1}, {-1, 0}}) {
        const bool lateral = side.x != 0;
        const int length = grid ? (lateral ? grid->height : grid->width) : 3;
        const auto isWall = [&](int i) {
            if (!grid) return i != 1;
            parabox::Vec cell = lateral ? parabox::Vec{side.x < 0 ? 0 : grid->width - 1, i}
                                        : parabox::Vec{i, side.y < 0 ? 0 : grid->height - 1};
            if (flip) cell.x = grid->width - 1 - cell.x;
            return grid->walls.count(cell) != 0;
        };
        // 合并连续墙段，避免同一平面在推箱时出现细缝。
        for (int i = 0; i < length;) {
            const int start = i;
            const bool solid = isWall(i++);
            while (i < length && isWall(i) == solid) ++i;
            const float span = 0.96F * (i - start) / length;
            const float along = 0.48F * (start + i) / length - 0.48F;
            const auto segment = [&](float offset, float y, float thickness, float height, Material material) {
                const Vec3 center = lateral ? Vec3{side.x * offset, y, along}
                                            : Vec3{along, y, side.y * offset};
                const Vec3 size = lateral ? Vec3{thickness, height, span} : Vec3{span, height, thickness};
                draw({{center, size}, material}, model);
            };
            if (solid) {
                segment(0.42F, 0.50F, 0.12F, 0.80F, body);
            } else {
                segment(0.36F, 0.50F, 0.012F, 0.80F, recess);
                segment(0.453F, 0.11F, 0.05F, 0.02F, {wall, 32, 0.48F});
            }
        }
    }
}

void Renderer::drawPortal(const Frame& frame, const View& view, int index, const Mat4& model) const {
    const auto& solver = frame.level.solver;
    const auto& box = solver.entities()[index];
    const auto& child = frame.level.rooms[box.inside];
    const auto& grid = solver.room(box.inside);
    const auto& parent = solver.room(view.room);
    const float ratio = view.screenRatio * 0.96F / std::max(parent.width, parent.height);
    const auto colors = roomColors(child.hsv, ratio, frame.particles.victory());
    if (!view.depth) drawPortalBody(model, colors, &grid, box.spot.flip);

    // 子视窗画完立即贴到顶面，兄弟节点可安全复用同一深度的纹理。
    if (view.depth < maxDepth) {
        renderRoom(frame, {box.inside, view.depth + 1, nullptr, textureSize, textureSize, false, ratio});
        bindView(frame.level.rooms[view.room], view);
        glBindTexture(GL_TEXTURE_2D, portals_[view.depth].color);
        glGenerateMipmap(GL_TEXTURE_2D);
        glUniform1i(uniforms_.mirror, box.spot.flip);
        glUniform1i(uniforms_.textured, GL_TRUE);
    }
    draw({{{0, 1.002F, 0}, {0.96F, 1, 0.96F}}, {colors.floor}, MeshKind::Floor}, model);
    glUniform1i(uniforms_.textured, GL_FALSE);
    glUniform1i(uniforms_.mirror, GL_FALSE);
    glBindTexture(GL_TEXTURE_2D, 0);
}

void Renderer::renderRoom(const Frame& frame, const View& view) const {
    bindView(frame.level.rooms[view.room], view);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    const auto ghosts = drawBoard(frame, view);
    const auto& entities = frame.level.solver.entities();
    for (int i = 0; i < static_cast<int>(entities.size()); ++i) {
        const auto pose = frame.animation.visiblePose(i, entities[i].spot, view.room, frame.outgoing);
        if (!pose) continue;
        const auto model = Mat4::translate(pose->center) * pose->rotation * Mat4::scale(pose->scale);
        if (i == parabox::PushSolver::playerId) {
            drawPlayer(model);
        } else if (entities[i].inside < 0) {
            if (view.depth) {
                draw({{{0, 1, 0}, {0.82F, 1, 0.82F}}, {linearRgb(crateColor)}, MeshKind::Floor}, model);
                continue;
            }
            drawCrate(model);
        } else {
            drawPortal(frame, view, i, model);
        }
    }
    if (view.depth) return;
    glUniform1i(uniforms_.board, GL_FALSE);
    for (const auto& entity : frame.level.rooms[view.room].decorations) {
        if (entity.exhibit) {
            const auto& p = entity.transform.position;
            draw({{{p.x, -0.18F, p.z}, {0.98F, 0.16F, 0.98F}},
                  {{0.066F, 0.102F, 0.17F}, 36}, MeshKind::Cylinder});
        }
        draw(entity);
    }
    if (!frame.outgoing) {
        if (frame.workshop.active) drawWorkshop(frame.level, frame.level.rooms[view.room], frame.workshop);
        drawParticles(frame.particles, view.room);
    }
    drawGhosts(ghosts, frame.level.solver.room(view.room));
}

void Renderer::drawPreviews(const Workshop& workshop, int width, int height) const {
    using Layout = PreviewLayout;
    glUseProgram(program_);
    glEnable(GL_DEPTH_TEST);
    glEnable(GL_CULL_FACE);
    glFrontFace(GL_CCW);
    glDisable(GL_BLEND);
    glEnable(GL_SCISSOR_TEST);
    uniformVec3(uniforms_.direction, {-0.42F, 0.95F, 0.64F});
    uniformVec3(uniforms_.directionalColor, {1, 0.98F, 0.94F});
    uniformVec3(uniforms_.pointPosition, {2.8F, 1.2F, 1.4F});
    uniformVec3(uniforms_.pointColor, {0.84F, 0.92F, 1.0F});

    const int x = Layout::iconX * width / 1024;
    const int w = std::max(1, Layout::iconSize * width / 1024);
    const int h = std::max(1, Layout::iconSize * height / 768);
    for (std::size_t row = 0; row < workshop.previewCount(); ++row) {
        const int bottom = Layout::centerY(row) + Layout::iconSize / 2;
        const int y = height - bottom * height / 768;
        glViewport(x, y, w, h);
        glScissor(x, y, w, h);
        glClear(GL_DEPTH_BUFFER_BIT);

        const bool modeling = workshop.tool == Tool::Model;
        const auto brush = static_cast<Brush>(row);
        const bool goal = !modeling && (brush == Brush::BoxGoal || brush == Brush::PlayerGoal);
        const Vec3 eye = goal ? Vec3{0.25F, 4, 2} : Vec3{2.4F, 2.45F, 3.8F};
        const float half = (goal ? 0.61F : 0.93F) / (row == workshop.previewIndex() ? 1.12F : 1.0F);
        const float span = half * w / h;
        const auto matrix = Mat4::ortho(-span, span, -half, half, 0.1F, 10.0F)
                          * Mat4::lookAt(eye, {}, {0, 1, 0});
        glUniformMatrix4fv(uniforms_.viewProjection, 1, GL_FALSE, matrix.values.data());
        uniformVec3(uniforms_.eye, eye);
        if (modeling) {
            auto object = workshopObject(row, {});
            object.transform.position = {};
            if (object.mesh < MeshKind::Door) object.transform.scale = object.transform.scale * 1.28F;
            draw(object);
            continue;
        }
        const auto base = Mat4::translate({0, -0.5F, 0});
        switch (brush) {
            case Brush::Wall:
                glUniform1i(uniforms_.wall, GL_TRUE);
                draw({{}, {{0.72F, 0.78F, 0.84F}, 40, 0, TextureKind::Stone}});
                glUniform1i(uniforms_.wall, GL_FALSE);
                break;
            case Brush::Floor:
                draw({{{}, {1.15F, 0.12F, 1.15F}}, {{0.34F, 0.47F, 0.56F}, 28, 0, TextureKind::Tile}});
                break;
            case Brush::Crate: drawCrate(base); break;
            case Brush::Player: drawPlayer(Mat4::identity()); break;
            case Brush::BoxGoal:
            case Brush::PlayerGoal: drawGoal({}, brush == Brush::PlayerGoal, {0.02F, 0.04F, 0.07F}, 0, false); break;
            case Brush::Portal:
                drawPortalBody(base, {{0.015F, 0.065F, 0.22F}, {0.025F, 0.28F, 0.95F}});
                draw({{{0, 0.502F, 0}, {0.79F, 1, 0.79F}}, {{0.015F, 0.06F, 0.19F}}, MeshKind::Floor});
                break;
        }
    }
    glDisable(GL_SCISSOR_TEST);
    glViewport(0, 0, width, height);
}

void Renderer::drawParticles(const Particles& particles, int room) const {
    std::array<ParticleInstance, Particles::capacity> instances;
    GLsizei count = 0;
    for (const auto& particle : particles) {
        if (particle.room != room) continue;
        const float fade = smoothStep(2 * particle.remaining / particle.lifetime);
        instances[count++] = {particle.position, particle.size * fade, particle.color, 0.8F * fade};
    }
    if (!count) return;

    const Mesh& cube = meshes_[static_cast<std::size_t>(MeshKind::Cube)];
    glBindVertexArray(cube.vertexArray);
    glBindBuffer(GL_ARRAY_BUFFER, particleBuffer_);
    glBufferSubData(GL_ARRAY_BUFFER, 0, count * sizeof(ParticleInstance), instances.data());
    glEnableVertexAttribArray(2);
    glEnableVertexAttribArray(3);
    glUniform1i(uniforms_.particles, GL_TRUE);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glDepthMask(GL_FALSE);
    glDrawArraysInstanced(GL_TRIANGLES, 0, cube.vertexCount, count);
    glDepthMask(GL_TRUE);
    glDisable(GL_BLEND);
    glUniform1i(uniforms_.particles, GL_FALSE);
    glDisableVertexAttribArray(2);
    glDisableVertexAttribArray(3);
}

void Renderer::render(const Level& level, const Animation& animation, const Particles& particles,
                      const OrbitCamera& camera, const HudText& hud, const Workshop& workshop,
                      int width, int height) {
    const FrameState previous;
    boundTexture_ = TextureKind::None;
    glUseProgram(program_);
    glUniform1f(uniforms_.opacity, 1);
    const auto& player = level.solver.spot(parabox::PushSolver::playerId);
    const auto& passage = animation.passage;
    const auto mainView = [&](parabox::Spot spot, const OrbitCamera& activeCamera) {
        const auto& room = level.rooms[spot.room];
        // 在棋盘中心估算投影宽高的平均值与屏高之比，子视窗按格宽继续缩放。
        const float focal = activeCamera.projection(static_cast<float>(width) / height)(1, 1);
        const float span = room.width + room.height * std::sin(activeCamera.pitch());
        const float ratio = 0.25F * focal * span / activeCamera.distance();
        return View{spot.room, 0, &activeCamera, width, height, spot.flip, ratio};
    };
    if (passage) {
        renderRoom({level, animation, particles, workshop, true}, mainView(passage->from, passage->previousCamera));
        glBindTexture(GL_TEXTURE_2D, transition_);
        if (width != transitionWidth_ || height != transitionHeight_) {
            glTexImage2D(GL_TEXTURE_2D, 0, GL_RGB, width, height, 0, GL_RGB, GL_UNSIGNED_BYTE, nullptr);
            transitionWidth_ = width;
            transitionHeight_ = height;
        }
        glCopyTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, 0, 0, width, height);
        glBindTexture(GL_TEXTURE_2D, 0);
    }
    const auto arrival = passage ? passage->arrival(camera) : camera;
    renderRoom({level, animation, particles, workshop, false}, mainView(player, arrival));
    if (passage) {
        glDisable(GL_DEPTH_TEST);
        glDisable(GL_CULL_FACE);
        glEnable(GL_BLEND);
        glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
        glUniform1i(uniforms_.background, GL_TRUE);
        glUniform1i(uniforms_.textured, GL_TRUE);
        glUniform1f(uniforms_.opacity, 1 - passage->amount());
        glBindTexture(GL_TEXTURE_2D, transition_);
        drawScreen();
        glUniform1i(uniforms_.background, GL_FALSE);
        glUniform1i(uniforms_.textured, GL_FALSE);
    }
    drawHud(hud, workshop, width, height);
}

}
