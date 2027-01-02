#include "renderer/Renderer.hpp"
#include "renderer/Screenshot.hpp"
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

constexpr char depthVertex[] = R"(#version 300 es
layout(location = 0) in vec3 aPosition;
uniform mat4 uLightViewProjection;
uniform mat4 uModel;
void main() {
    gl_Position = uLightViewProjection * uModel * vec4(aPosition, 1.0);
}
)";

constexpr char depthFragment[] = R"(#version 300 es
precision highp float;
void main() {}
)";

constexpr char vertexShader[] = R"(#version 300 es
layout(location = 0) in vec3 aPosition;
layout(location = 1) in vec3 aNormal;
layout(location = 2) in vec4 aCenterSize;
layout(location = 3) in vec4 aTint;
uniform mat4 uViewProjection;
uniform mat4 uLightViewProjection;
uniform bool uUseShadow;
uniform mat4 uModel;
uniform mat3 uNormalMatrix;
out vec3 vPosition;
out vec3 vShadow;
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
    if (uUseShadow) vShadow = (uLightViewProjection * world).xyz * 0.5 + 0.5;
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
in vec3 vShadow;
in vec3 vNormal;
in vec3 vLocalPosition;
in vec3 vLocalNormal;
in vec2 vUV;
flat in vec4 vTint;
uniform sampler2D uInterior;
uniform sampler2D uAlbedoMap;
uniform sampler2D uNormalMap;
uniform highp sampler2DShadow uShadowMap;
uniform bool uUseShadow;
uniform bool uMembrane;
uniform float uPhase;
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
uniform vec2 uTransition;
uniform vec3 uEye;
uniform vec3 uColor;
uniform float uShininess;
uniform float uEmission;
uniform vec3 uDirection;
uniform vec3 uDirectionalColor;
uniform vec3 uPointPosition;
uniform vec3 uPointColor;
out vec4 fragColor;

float visibility(vec3 normal, vec3 light) {
    if (!uUseShadow || any(lessThan(vShadow, vec3(0.0))) || any(greaterThan(vShadow, vec3(1.0)))) return 1.0;
    vec2 texel = 1.35 / vec2(textureSize(uShadowMap, 0));
    float bias = 0.00022 + 0.002 * (1.0 - clamp(dot(normal, light), 0.0, 1.0));
    float sum = 0.0;
    for (int y = -1; y <= 1; ++y) {
        for (int x = -1; x <= 1; ++x) {
            sum += texture(uShadowMap, vec3(vShadow.xy + vec2(x, y) * texel, vShadow.z - bias));
        }
    }
    return sum / 9.0;
}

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
        float alpha = 1.0;
        if (uBackground) {
            // 进箱时从中心展开，出箱时向中心收拢。只在过渡带内混合两间房。
            vec2 size = vec2(textureSize(uInterior, 0));
            float radius = length((vUV * 2.0 - 1.0) * size) / length(size);
            const float feather = 0.14;
            float edge = mix(-feather, 1.0 + feather, uTransition.x);
            float outside = smoothstep(edge - feather, edge + feather, radius);
            alpha = mix(outside, 1.0 - outside, uTransition.y);
        }
        fragColor = vec4(texture(uInterior, vec2(uMirror ? 1.0 - vUV.x : vUV.x, vUV.y)).rgb, alpha);
        return;
    }
    if (uMembrane) {
        vec2 uv = vLocalPosition.xz;
        float edge = smoothstep(0.39, 0.49, max(abs(uv.x), abs(uv.y)));
        float ripple = 16.0 * uv.y + 2.2 * sin(5.0 * uv.x + uPhase) + 10.0 * vLocalPosition.y;
        float wave = 0.5 + 0.5 * sin(ripple + 2.0 * uPhase);
        float crest = smoothstep(0.72, 1.0, wave);
        vec3 glow = mix(vec3(0.03, 0.88, 1.0), sqrt(uColor), 0.16);
        glow = mix(glow, vec3(0.84, 1.0, 1.0), max(edge, 0.76 * crest));
        fragColor = vec4(glow, mix(0.38 + 0.34 * wave + 0.12 * crest, 0.92, edge));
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
    vec3 color = albedo * (vec3(0.13, 0.15, 0.20) + uEmission);
    vec3 sun = normalize(uDirection);
    color += illuminate(sun, uDirectionalColor, normal, view, albedo) * visibility(normalize(vNormal), sun);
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

// 视窗、转场和 HUD 共用单元 0，材质占用单元 1、2，深度比较使用单元 3。
struct FrameState {
    GLint program, array, buffer, activeTexture, textures[4], samplers[4];
    GLint srcRGB, dstRGB, srcAlpha, dstAlpha;
    GLint equationRGB, equationAlpha, cullMode;
    GLint drawTarget, readTarget, viewport[4], scissorBox[4], winding;
    GLfloat clearColor[4], clearDepth, offsetFactor, offsetUnits;
    GLint depthFunction;
    GLboolean offset = glIsEnabled(GL_POLYGON_OFFSET_FILL);
    GLboolean blend = glIsEnabled(GL_BLEND);
    GLboolean cull = glIsEnabled(GL_CULL_FACE);
    GLboolean depth = glIsEnabled(GL_DEPTH_TEST);
    GLboolean scissor = glIsEnabled(GL_SCISSOR_TEST);
    GLboolean depthWrite{};

    FrameState() {
        glGetBooleanv(GL_DEPTH_WRITEMASK, &depthWrite);
        glGetIntegerv(GL_DEPTH_FUNC, &depthFunction);
        glGetFloatv(GL_DEPTH_CLEAR_VALUE, &clearDepth);
        glGetFloatv(GL_POLYGON_OFFSET_FACTOR, &offsetFactor);
        glGetFloatv(GL_POLYGON_OFFSET_UNITS, &offsetUnits);
        glDisable(GL_POLYGON_OFFSET_FILL);
        glDepthFunc(GL_LESS);
        glClearDepthf(1);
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
        for (int i = 3; i >= 0; --i) {
            glActiveTexture(GL_TEXTURE0 + i);
            glGetIntegerv(GL_TEXTURE_BINDING_2D, &textures[i]);
            glGetIntegerv(GL_SAMPLER_BINDING, &samplers[i]);
            glBindSampler(i, 0);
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
        for (int i = 0; i < 4; ++i) {
            glActiveTexture(GL_TEXTURE0 + i);
            glBindTexture(GL_TEXTURE_2D, textures[i]);
            glBindSampler(i, samplers[i]);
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
        glDepthFunc(depthFunction);
        glClearDepthf(clearDepth);
        glPolygonOffset(offsetFactor, offsetUnits);
        (offset ? glEnable : glDisable)(GL_POLYGON_OFFSET_FILL);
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
      shadowProgram_(linkProgram(depthVertex, depthFragment)),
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
        glGetUniformLocation(program_, "uTransition"), glGetUniformLocation(program_, "uBoard"),
        glGetUniformLocation(program_, "uParticles"), glGetUniformLocation(program_, "uWall"),
        glGetUniformLocation(program_, "uGhost"), glGetUniformLocation(program_, "uSharedFaces"),
        glGetUniformLocation(program_, "uSurface"), glGetUniformLocation(program_, "uLightViewProjection"),
        glGetUniformLocation(program_, "uUseShadow"), glGetUniformLocation(program_, "uMembrane"),
        glGetUniformLocation(program_, "uPhase")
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
    setSampler("uShadowMap", 3);
    shadowModel_ = glGetUniformLocation(shadowProgram_, "uModel");
    shadowProjection_ = glGetUniformLocation(shadowProgram_, "uLightViewProjection");
    for (std::size_t i = 0; i < textures_.size(); ++i) {
        const auto maps = generateTexture(static_cast<TextureKind>(i + 1));
        glGenTextures(2, textures_[i].data());
        uploadMap(textures_[i][0], maps.albedo);
        uploadMap(textures_[i][1], maps.normal);
    }

    for (std::size_t i = 0; i < meshes_.size(); ++i) {
        meshes_[i] = uploadMesh(primitiveVertices(static_cast<MeshKind>(i)));
    }
    stream_ = uploadMesh({});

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

    glActiveTexture(GL_TEXTURE3);
    createTexture(shadowMap_);
    glTexStorage2D(GL_TEXTURE_2D, 1, GL_DEPTH_COMPONENT24, shadowSize, shadowSize);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_COMPARE_MODE, GL_COMPARE_REF_TO_TEXTURE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_COMPARE_FUNC, GL_LEQUAL);
    glGenFramebuffers(1, &shadowFramebuffer_);
    glBindFramebuffer(GL_FRAMEBUFFER, shadowFramebuffer_);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, shadowMap_, 0);
    constexpr GLenum none = GL_NONE;
    glDrawBuffers(1, &none);
    glReadBuffer(GL_NONE);
    if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) {
        throw std::runtime_error("incomplete shadow framebuffer");
    }
    glBindTexture(GL_TEXTURE_2D, 0);
    glActiveTexture(GL_TEXTURE0);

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
    glDeleteFramebuffers(1, &shadowFramebuffer_);
    glDeleteTextures(1, &shadowMap_);
    glDeleteProgram(shadowProgram_);
    deleteMesh(stream_);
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
    for (const Mesh& mesh : meshes_) deleteMesh(mesh);
    for (const auto& entry : customMeshes_) deleteMesh(entry.second);
    glDeleteProgram(program_);
}

void Renderer::deleteMesh(const Mesh& mesh) {
    glDeleteBuffers(1, &mesh.vertexBuffer);
    glDeleteVertexArrays(1, &mesh.vertexArray);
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

void Renderer::streamVertices(const std::vector<Vertex>& vertices) const {
    glBindVertexArray(stream_.vertexArray);
    glBindBuffer(GL_ARRAY_BUFFER, stream_.vertexBuffer);
    glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(vertices.size() * sizeof(Vertex)),
                 vertices.data(), GL_STREAM_DRAW);
}

void Renderer::drawScreen() const {
    const Mesh& floor = meshes_[static_cast<std::size_t>(MeshKind::Floor)];
    glBindVertexArray(floor.vertexArray);
    glDrawArrays(GL_TRIANGLES, 0, floor.vertexCount);
}

void Renderer::drawMesh(const Entity& entity, const Mat4& model, Surface surface,
                        std::size_t first, std::size_t count) const {
    const Mesh* mesh;
    if (entity.mesh == MeshKind::CustomObj || entity.mesh == MeshKind::Nurbs) {
        // 编辑后换用新的控制网，深度与颜色两遍共用同一份细分网格。
        const bool nurbs = entity.mesh == MeshKind::Nurbs;
        const MeshKey key = nurbs ? MeshKey(entity.nurbs) : MeshKey(entity.geometry);
        auto [it, inserted] = customMeshes_.try_emplace(key);
        if (inserted) {
            it->second = nurbs ? uploadMesh(tessellateNurbs(*entity.nurbs)) : uploadMesh(entity.geometry->vertices);
        }
        mesh = &it->second;
        if (nurbs) count = mesh->vertexCount;
    } else {
        mesh = &meshes_.at(static_cast<std::size_t>(entity.mesh));
        count = mesh->vertexCount;
    }
    glBindVertexArray(mesh->vertexArray);
    if (shadowPass_) {
        glUniformMatrix4fv(shadowModel_, 1, GL_FALSE, model.values.data());
        glDrawArrays(GL_TRIANGLES, static_cast<GLint>(first), static_cast<GLsizei>(count));
        return;
    }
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
                     || entity.mesh == MeshKind::Cone || entity.mesh == MeshKind::Prism
                     || entity.mesh == MeshKind::CustomObj || entity.mesh == MeshKind::Nurbs;
    glUniform1i(uniforms_.surface, kind == TextureKind::None ? 0 : (curved ? 2 : 1));
    if (surface == Surface::Wall) glUniform1i(uniforms_.wall, GL_TRUE);
    if (surface == Surface::Player) glUniform1i(uniforms_.player, GL_TRUE);
    glDrawArrays(GL_TRIANGLES, static_cast<GLint>(first), static_cast<GLsizei>(count));
    if (surface == Surface::Player) glUniform1i(uniforms_.player, GL_FALSE);
    if (surface == Surface::Wall) glUniform1i(uniforms_.wall, GL_FALSE);
}

void Renderer::drawAxes(Vec3 origin, float size) const {
    const auto axes = Mat4::translate(origin) * Mat4::scale({size, size, size});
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
    draw({{{}, {0.10F, 0.10F, 0.10F}}, {{1, 1, 1}}, MeshKind::Sphere}, axes);
    glUniform1i(uniforms_.preview, GL_FALSE);
    glEnable(GL_DEPTH_TEST);
}

void Renderer::drawControlNet(const Entity& object, std::size_t selected) const {
    const auto model = object.transform.matrix();
    const auto& points = object.nurbs->controlPoints;
    std::vector<Vertex> lines;
    lines.reserve(48);
    for (std::size_t i = 0; i < points.size(); ++i) {
        const auto connect = [&](std::size_t j) {
            lines.push_back({points[i], {0, 1, 0}});
            lines.push_back({points[j], {0, 1, 0}});
        };
        if (i % 4) connect(i - 1);
        if (i >= 4) connect(i - 4);
    }
    glDisable(GL_DEPTH_TEST);
    glUniform1i(uniforms_.preview, GL_TRUE);
    glUniformMatrix4fv(uniforms_.model, 1, GL_FALSE, model.values.data());
    uniformVec3(uniforms_.color, {0.02F, 0.24F, 0.38F});
    streamVertices(lines);
    glDrawArrays(GL_LINES, 0, static_cast<GLsizei>(lines.size()));
    for (std::size_t i = 0; i < points.size(); ++i) {
        const float size = i == selected ? 0.19F : 0.105F;
        const Vec3 tint = i == selected ? Vec3{1, 0.58F, 0.01F} : Vec3{0.75F, 0.98F, 1};
        draw({{model.transformPoint(points[i]), {size, size, size}}, {tint}, MeshKind::Sphere});
    }
    drawAxes(model.transformPoint(points[selected]), 0.56F);
}

void Renderer::drawMembranes(const std::vector<Opening>& openings, float phase) const {
    if (openings.empty()) return;
    // 四边固定在门框上，同一帧的所有开口共享一张波面。
    NurbsSurface wave;
    for (auto& point : wave.controlPoints) {
        const bool inside = std::abs(point.x) < 0.5F && std::abs(point.z) < 0.5F;
        point.y = inside ? 0.16F + 0.085F * std::sin(phase + 6 * point.x + 4 * point.z) : 0;
    }
    const auto vertices = tessellateNurbs(wave);
    streamVertices(vertices);
    glUniform1i(uniforms_.membrane, GL_TRUE);
    glUniform1f(uniforms_.phase, phase);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE);
    glDepthMask(GL_FALSE);
    for (const auto& opening : openings) {
        glUniformMatrix4fv(uniforms_.model, 1, GL_FALSE, opening.model.values.data());
        uniformVec3(uniforms_.color, opening.color);
        glDrawArrays(GL_TRIANGLES, 0, static_cast<GLsizei>(vertices.size()));
    }
    glDepthMask(GL_TRUE);
    glDisable(GL_BLEND);
    glUniform1i(uniforms_.membrane, GL_FALSE);
}

void Renderer::drawWorkshop(const Level& level, const Room& room, const Workshop& workshop) const {
    if (workshop.tool == Tool::File) return;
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
        if (workshop.editingSurface() && selected->nurbs) return drawControlNet(*selected, workshop.controlPoint);
        drawAxes(selected->transform.position);
    }
}

void Renderer::bindView(const Room& room, const View& view) const {
    glBindFramebuffer(GL_FRAMEBUFFER, view.depth == 0 ? 0 : portals_[view.depth - 1].framebuffer);
    glViewport(0, 0, view.width, view.height);
    glUniform1i(uniforms_.preview, view.depth > 0);
    glUniform1i(uniforms_.useShadow, view.depth == 0);
    glFrontFace(view.mirrored ? GL_CW : GL_CCW);
    if (view.depth > 0) {
        const auto projection = previewProjection(room.width, room.height);
        glUniformMatrix4fv(uniforms_.viewProjection, 1, GL_FALSE, projection.values.data());
        return;
    }
    const float aspect = static_cast<float>(view.width) / view.height;
    auto projection = view.camera->projection(aspect);
    // 只平移主视图的投影中心，工坊侧栏不改变观察方向和子房间贴图。
    projection(0, 2) -= view.offsetX;
    auto viewProjection = projection * view.camera->view();
    auto eye = view.camera->position();
    if (view.mirrored) {
        viewProjection = viewProjection * roomMirror(room.width);
        eye.x = room.width - 1 - eye.x;
    }
    glUniformMatrix4fv(uniforms_.viewProjection, 1, GL_FALSE, viewProjection.values.data());
    uniformVec3(uniforms_.eye, eye);
    uniformVec3(uniforms_.direction, room.directional.vector);
    uniformVec3(uniforms_.directionalColor, room.directional.color * room.directional.intensity);
    uniformVec3(uniforms_.pointPosition, room.point.vector);
    uniformVec3(uniforms_.pointColor, room.point.color * room.point.intensity);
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

void Renderer::drawPortal(const Frame& frame, const View& view, int index, const Mat4& model,
                          std::vector<Opening>* openings) const {
    const auto& solver = frame.level.solver;
    const auto& box = solver.entities()[index];
    const auto& child = frame.level.rooms[box.inside];
    const auto& grid = solver.room(box.inside);
    const auto& parent = solver.room(view.room);
    const float ratio = view.screenRatio * 0.96F / std::max(parent.width, parent.height);
    const auto colors = roomColors(child.hsv, ratio, frame.particles.victory());
    if (!view.depth) drawPortalBody(model, colors, &grid, box.spot.flip, openings);
    if (shadowPass_) return;

    // 子视窗画完立即贴到顶面，兄弟节点可安全复用同一深度的纹理。
    if (view.depth < maxDepth) {
        renderRoom(frame, {box.inside, view.depth + 1, nullptr, textureSize, textureSize, false, ratio});
        bindView(frame.level.rooms[view.room], view);
        glBindTexture(GL_TEXTURE_2D, portals_[view.depth].color);
        glGenerateMipmap(GL_TEXTURE_2D);
        glUniform1i(uniforms_.mirror, box.spot.flip);
        glUniform1i(uniforms_.textured, GL_TRUE);
    }
    drawPortalTop(model, colors);
    glUniform1i(uniforms_.textured, GL_FALSE);
    glUniform1i(uniforms_.mirror, GL_FALSE);
    glBindTexture(GL_TEXTURE_2D, 0);
}

void Renderer::renderShadow(const Frame& frame, const View& view, const WallProjection& projection) const {
    const auto& room = frame.level.rooms[view.room];
    auto sun = normalized(room.directional.vector);
    // 光照在房间局部坐标计算，镜像时灯与几何一起反射。
    if (view.mirrored) sun.x = -sun.x;
    const Vec3 up = std::abs(sun.y) > 0.99F ? Vec3{0, 0, 1} : Vec3{0, 1, 0};
    auto lightView = Mat4::lookAt(sun, {}, up);
    if (view.mirrored) lightView = lightView * roomMirror(room.width);
    const auto [low, high] = roomBounds(room, lightView);
    constexpr float pad = 0.05F;
    const auto matrix = Mat4::ortho(low.x - pad, high.x + pad, low.y - pad, high.y + pad,
                                    -high.z - pad, -low.z + pad) * lightView;
    glBindFramebuffer(GL_FRAMEBUFFER, shadowFramebuffer_);
    glViewport(0, 0, shadowSize, shadowSize);
    glClear(GL_DEPTH_BUFFER_BIT);
    glFrontFace(view.mirrored ? GL_CW : GL_CCW);
    glEnable(GL_POLYGON_OFFSET_FILL);
    glPolygonOffset(1.5F, 2.0F);
    glUseProgram(shadowProgram_);
    glUniformMatrix4fv(shadowProjection_, 1, GL_FALSE, matrix.values.data());
    shadowPass_ = true;
    drawBoard(frame.level, view.room, {}, 0, BoardPass::Shadow, &projection);
    drawEntities(frame, view, nullptr);
    drawDecorations(frame.level, view.room, frame.workshop.active ? nullptr : &projection);
    shadowPass_ = false;
    glDisable(GL_POLYGON_OFFSET_FILL);
    glUseProgram(program_);
    glUniformMatrix4fv(uniforms_.lightViewProjection, 1, GL_FALSE, matrix.values.data());
    glActiveTexture(GL_TEXTURE3);
    glBindTexture(GL_TEXTURE_2D, shadowMap_);
    glActiveTexture(GL_TEXTURE0);
}

void Renderer::drawEntities(const Frame& frame, const View& view, std::vector<Opening>* openings) const {
    const auto& entities = frame.level.solver.entities();
    constexpr int player = parabox::PushSolver::playerId;
    for (int i = player + 1; i < static_cast<int>(entities.size()); ++i) {
        const auto pose = frame.animation.visiblePose(i, entities[i].spot, view.room, frame.outgoing);
        if (!pose) continue;
        const auto model = Mat4::translate(pose->center) * pose->rotation * Mat4::scale(pose->scale);
        if (entities[i].inside < 0) {
            if (view.depth) {
                draw({{{0, 1, 0}, {0.82F, 1, 0.82F}}, {linearRgb(crateColor)}, MeshKind::Floor}, model);
                continue;
            }
            drawCrate(model);
        } else {
            drawPortal(frame, view, i, model, openings);
        }
    }
    // 能量膜只叠加颜色，最后画玩家，走过近侧门洞时也能看清角色。
    if (openings) drawMembranes(*openings, frame.animation.membranePhase);
    if (const auto pose = frame.animation.visiblePose(player, entities[player].spot, view.room, frame.outgoing)) {
        drawPlayer(Mat4::translate(pose->center) * pose->rotation * Mat4::scale(pose->scale));
    }
}

void Renderer::renderRoom(const Frame& frame, const View& view) const {
    const auto& room = frame.level.rooms[view.room];
    const auto colors = roomColors(room.hsv, view.screenRatio, frame.particles.victory());
    WallProjection projection{};
    if (!view.depth) {
        projection = view.camera->wallProjection(room.width, room.wallHeight(), view.mirrored);
        renderShadow(frame, view, projection);
    }
    bindView(room, view);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    if (!view.depth) {
        glDisable(GL_DEPTH_TEST);
        glDisable(GL_CULL_FACE);
        glUniform1i(uniforms_.background, GL_TRUE);
        uniformVec3(uniforms_.color, colors.floor);
        drawScreen();
        glUniform1i(uniforms_.background, GL_FALSE);
        glEnable(GL_CULL_FACE);
        glEnable(GL_DEPTH_TEST);
        drawDecorations(frame.level, view.room, frame.workshop.active ? nullptr : &projection);
        // 默认光源保持无彩色房间中性，工坊改过灯色后让棋盘也响应彩光。
        const bool defaultLights = colorIndex(lightColors, room.directional.color) == 0
                                && colorIndex(lightColors, room.point.color) == 1;
        glUniform1i(uniforms_.board, defaultLights);
    }
    std::vector<Opening> openings;
    auto* membranes = !view.depth && !frame.workshop.active ? &openings : nullptr;
    const auto ghosts = drawBoard(frame.level, view.room, colors, frame.particles.victory(),
                                  view.depth ? BoardPass::Miniature : BoardPass::Main,
                                  view.depth ? nullptr : &projection, membranes);
    // 剖切墙不写深度，先叠在地板上，让角色、箱面和工坊标记保留完整轮廓。
    if (!view.depth) drawGhosts(ghosts, frame.level.solver.room(view.room));
    drawEntities(frame, view, membranes);
    if (view.depth) return;
    glUniform1i(uniforms_.board, GL_FALSE);
    if (!frame.outgoing) {
        if (frame.workshop.active) drawWorkshop(frame.level, frame.level.rooms[view.room], frame.workshop);
        drawParticles(frame.particles, view.room);
    }
}

void Renderer::drawPreviews(const Workshop& workshop, int width, int height) const {
    using Layout = PreviewLayout;
    glUseProgram(program_);
    glUniform1i(uniforms_.useShadow, GL_FALSE);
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
    const auto count = workshop.previewCount();
    const int size = Layout::iconSize(count);
    const int w = std::max(1, size * width / 1024);
    const int h = std::max(1, size * height / 768);
    for (std::size_t row = 0; row < count; ++row) {
        const int bottom = Layout::centerY(row, count) + size / 2;
        const int y = height - bottom * height / 768;
        glViewport(x, y, w, h);
        glScissor(x, y, w, h);
        glClear(GL_DEPTH_BUFFER_BIT);

        const bool modeling = workshop.tool == Tool::Model;
        const auto brush = static_cast<Brush>(row);
        const bool goal = !modeling && (brush == Brush::BoxGoal || brush == Brush::PlayerGoal);
        const bool flat = !modeling && (goal || brush == Brush::Size);
        const Vec3 eye = flat ? Vec3{0.25F, 4, 2} : Vec3{2.4F, 2.45F, 3.8F};
        const float half = (goal ? 0.61F : 0.93F) / (row == workshop.previewIndex() ? 1.12F : 1.0F);
        const float span = half * w / h;
        const auto matrix = Mat4::ortho(-span, span, -half, half, 0.1F, 10.0F)
                          * Mat4::lookAt(eye, {}, {0, 1, 0});
        glUniformMatrix4fv(uniforms_.viewProjection, 1, GL_FALSE, matrix.values.data());
        uniformVec3(uniforms_.eye, eye);
        if (modeling) {
            static const auto models = [] {
                std::array<Entity, objectKinds.size()> objects;
                for (std::size_t i = 0; i < objects.size(); ++i) {
                    auto& object = objects[i];
                    object = workshopObject(i, {});
                    object.transform.position = {};
                    if (object.mesh < MeshKind::Door) object.transform.scale = object.transform.scale * 1.28F;
                }
                return objects;
            }();
            draw(models[row]);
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
            case Brush::Size: {
                const Material mint{{0.03F, 0.91F, 0.60F}, 32, 0.75F};
                for (float x : {-1.0F, 1.0F}) {
                    for (float z : {-1.0F, 1.0F}) {
                        const auto tile = x == z ? Vec3{0.34F, 0.56F, 0.72F} : Vec3{0.065F, 0.18F, 0.29F};
                        draw({{{x * 0.26F, -0.04F, z * 0.26F}, {0.48F, 0.18F, 0.48F}}, {tile}});
                        draw({{{x * 0.44F, 0.08F, z * 0.60F}, {0.44F, 0.12F, 0.12F}}, mint});
                        draw({{{x * 0.60F, 0.08F, z * 0.38F}, {0.12F, 0.12F, 0.32F}}, mint});
                    }
                }
                break;
            }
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
    for (auto it = customMeshes_.begin(); it != customMeshes_.end();) {
        if (it->first.expired()) {
            deleteMesh(it->second);
            it = customMeshes_.erase(it);
        } else {
            ++it;
        }
    }
    boundTexture_ = TextureKind::None;
    glUseProgram(program_);
    const auto& player = level.solver.spot(parabox::PushSolver::playerId);
    const auto& passage = animation.passage;
    const auto mainView = [&](parabox::Spot spot, const OrbitCamera& activeCamera) {
        const auto& room = level.rooms[spot.room];
        // 在棋盘中心估算投影宽高的平均值与屏高之比，子视窗按格宽继续缩放。
        const float focal = activeCamera.projection(static_cast<float>(width) / height)(1, 1);
        const float span = room.width + room.height * std::sin(activeCamera.pitch());
        const float ratio = 0.25F * focal * span / activeCamera.distance();
        const bool sidebar = workshop.active && (workshop.previewCount() || workshop.tool == Tool::File);
        const float offset = sidebar ? (PreviewLayout::left + PreviewLayout::width) / 1024.0F : 0.0F;
        return View{spot.room, 0, &activeCamera, width, height, spot.flip, ratio, offset};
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
        const float t = passage->amount();
        glUniform2f(uniforms_.transition, passage->entering ? t : 1 - t, passage->entering ? 0 : 1);
        glBindTexture(GL_TEXTURE_2D, transition_);
        drawScreen();
        glUniform1i(uniforms_.background, GL_FALSE);
        glUniform1i(uniforms_.textured, GL_FALSE);
    }
    drawHud(hud, workshop, width, height);
}

void Renderer::captureScreenshot(const std::filesystem::path& path, int width, int height) const {
    if (width <= 0 || height <= 0) throw std::invalid_argument("empty framebuffer");
    const auto stride = static_cast<std::size_t>(width) * 4;
    std::vector<std::uint8_t> pixels(stride * height);
    GLint readTarget, buffer;
    glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING, &readTarget);
    glGetIntegerv(GL_PIXEL_PACK_BUFFER_BINDING, &buffer);
    glBindFramebuffer(GL_READ_FRAMEBUFFER, 0);
    glBindBuffer(GL_PIXEL_PACK_BUFFER, 0);
    constexpr GLenum pack[]{GL_PACK_ALIGNMENT, GL_PACK_ROW_LENGTH, GL_PACK_SKIP_ROWS, GL_PACK_SKIP_PIXELS};
    GLint previous[4];
    for (int i = 0; i < 4; ++i) {
        glGetIntegerv(pack[i], &previous[i]);
        glPixelStorei(pack[i], i == 0 ? 1 : 0);
    }
    glReadPixels(0, 0, width, height, GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());
    for (int i = 0; i < 4; ++i) glPixelStorei(pack[i], previous[i]);
    glBindBuffer(GL_PIXEL_PACK_BUFFER, buffer);
    glBindFramebuffer(GL_READ_FRAMEBUFFER, readTarget);
    if (glGetError() != GL_NO_ERROR) throw std::runtime_error("framebuffer read failed");
    for (int row = 0; row < height / 2; ++row) {
        auto* bottom = pixels.data() + row * stride;
        std::swap_ranges(bottom, bottom + stride, pixels.data() + (height - 1 - row) * stride);
    }
    saveRgbaPng(path, width, height, pixels.data());
}

}
