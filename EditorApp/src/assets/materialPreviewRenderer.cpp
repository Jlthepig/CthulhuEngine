#include "materialPreviewRenderer.hpp"

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <vector>

#include <glm.hpp>
#include <gtc/matrix_transform.hpp>
#include <gtc/type_ptr.hpp>

#include "log_utils.hpp"
#include "project.hpp"

using KalaHeaders::KalaLog::Log;
using KalaHeaders::KalaLog::LogType;

namespace Cthulhu::Editor
{
namespace
{
constexpr float Pi = 3.14159265359f;

const char *kBackdropVert = R"(#version 330 core
out vec2 vUv;
void main() {
    vec2 pos = vec2((gl_VertexID == 1) ? 3.0 : -1.0, (gl_VertexID == 2) ? 3.0 : -1.0);
    vUv = pos * 0.5 + 0.5;
    gl_Position = vec4(pos, 0.9999, 1.0);
}
)";

const char *kBackdropFrag = R"(#version 330 core
in vec2 vUv;
out vec4 FragColor;
void main() {
    vec3 bottom = vec3(0.085, 0.092, 0.108);
    vec3 top    = vec3(0.165, 0.178, 0.205);
    float d = length(vUv - vec2(0.5, 0.48));
    vec3 col = mix(bottom, top, clamp(vUv.y, 0.0, 1.0));
    col *= 1.0 - smoothstep(0.25, 0.95, d) * 0.35;
    FragColor = vec4(col, 1.0);
}
)";

const char *kPreviewVert = R"(#version 330 core
layout (location = 0) in vec3 aPos;
layout (location = 1) in vec3 aNormal;
layout (location = 2) in vec2 aTexCoord;
layout (location = 3) in vec4 aTangent;

uniform mat4 uViewProj;

out vec3 vWorldPos;
out vec2 vTexCoord;
out mat3 vTBN;

void main() {
    vWorldPos = aPos;
    vTexCoord = aTexCoord;
    vec3 N = normalize(aNormal);
    vec3 T = normalize(aTangent.xyz - dot(aTangent.xyz, N) * N);
    vec3 B = cross(N, T) * (aTangent.w < 0.0 ? -1.0 : 1.0);
    vTBN = mat3(T, B, N);
    gl_Position = uViewProj * vec4(aPos, 1.0);
}
)";

const char *kPreviewFrag = R"(#version 330 core
in vec3 vWorldPos;
in vec2 vTexCoord;
in mat3 vTBN;

uniform vec3 uCamPos;
uniform sampler2D uAlbedoMap;
uniform sampler2D uOrmMap;
uniform sampler2D uNormalMap;
uniform sampler2D uEmissiveMap;

uniform vec4 uBaseColorFactor;
uniform float uMetallicFactor;
uniform float uRoughnessFactor;
uniform float uAoStrength;
uniform float uNormalStrength;
uniform vec3 uEmissiveFactor;
uniform vec2 uUvTiling;
uniform int uAlphaMode;
uniform float uAlphaCutoff;

out vec4 FragColor;

const float PI = 3.14159265359;

float distGGX(vec3 N, vec3 H, float roughness) {
    float a = roughness * roughness;
    float a2 = a * a;
    float NdotH = max(dot(N, H), 0.0);
    float denom = (NdotH * NdotH * (a2 - 1.0) + 1.0);
    return a2 / (PI * denom * denom + 1e-6);
}

float geomSchlick(float NdotV, float roughness) {
    float r = roughness + 1.0;
    float k = (r * r) / 8.0;
    return NdotV / (NdotV * (1.0 - k) + k + 1e-6);
}

float geomSmith(vec3 N, vec3 V, vec3 L, float roughness) {
    return geomSchlick(max(dot(N, V), 0.0), roughness) * geomSchlick(max(dot(N, L), 0.0), roughness);
}

vec3 fresnelSchlick(float cosTheta, vec3 F0) {
    return F0 + (1.0 - F0) * pow(clamp(1.0 - cosTheta, 0.0, 1.0), 5.0);
}

vec3 fresnelRoughness(float cosTheta, vec3 F0, float roughness) {
    return F0 + (max(vec3(1.0 - roughness), F0) - F0) * pow(clamp(1.0 - cosTheta, 0.0, 1.0), 5.0);
}

vec3 evalDirect(vec3 N, vec3 V, vec3 L, vec3 radiance, vec3 albedo, float metallic, float roughness, vec3 F0) {
    float NdotL = max(dot(N, L), 0.0);
    if (NdotL <= 0.0) return vec3(0.0);
    vec3 H = normalize(V + L);
    float NDF = distGGX(N, H, roughness);
    float G = geomSmith(N, V, L, roughness);
    vec3 F = fresnelSchlick(max(dot(H, V), 0.0), F0);
    vec3 spec = (NDF * G * F) / (4.0 * max(dot(N, V), 0.0) * NdotL + 1e-4);
    vec3 kD = (vec3(1.0) - F) * (1.0 - metallic);
    return (kD * albedo / PI + spec) * radiance * NdotL;
}

// Procedural studio softbox environment (no HDR file required)
vec3 sampleStudioEnv(vec3 dir, float roughness) {
    float y = clamp(dir.y, -1.0, 1.0);
    vec3 ground = vec3(0.11, 0.115, 0.125);
    vec3 horizon = vec3(0.32, 0.34, 0.38);
    vec3 zenith = vec3(0.55, 0.62, 0.74);
    vec3 env = y >= 0.0 ? mix(horizon, zenith, pow(y, 0.65)) : mix(horizon, ground, pow(-y, 0.55));

    float sharp = mix(28.0, 2.0, roughness);
    float keyBox = pow(max(dot(dir, normalize(vec3(0.55, 0.72, 0.42))), 0.0), sharp);
    float rimBox = pow(max(dot(dir, normalize(vec3(-0.75, 0.35, -0.56))), 0.0), sharp * 0.75);
    env += vec3(1.55, 1.48, 1.38) * keyBox * mix(1.0, 0.25, roughness);
    env += vec3(0.70, 0.85, 1.15) * rimBox * mix(0.85, 0.2, roughness);
    return env;
}

vec3 acesToneMap(vec3 x) {
    const float a = 2.51, b = 0.03, c = 2.43, d = 0.59, e = 0.14;
    return clamp((x * (a * x + b)) / (x * (c * x + d) + e), 0.0, 1.0);
}

void main() {
    vec2 uv = vTexCoord * uUvTiling;

    vec4 baseSample = texture(uAlbedoMap, uv) * uBaseColorFactor;
    if (uAlphaMode == 1 && baseSample.a < uAlphaCutoff) {
        discard;
    }
    vec3 albedo = baseSample.rgb;

    vec3 nMap = texture(uNormalMap, uv).rgb * 2.0 - 1.0;
    nMap.xy *= uNormalStrength;
    vec3 N = normalize(vTBN * normalize(nMap));
    if (!gl_FrontFacing) {
        N = -N;
    }

    vec3 V = normalize(uCamPos - vWorldPos);
    vec4 orm = texture(uOrmMap, uv);
    float materialAO = mix(1.0, orm.r, clamp(uAoStrength, 0.0, 1.0));
    float roughness = clamp(orm.g * uRoughnessFactor, 0.04, 1.0);
    float metallic = clamp(orm.b * uMetallicFactor, 0.0, 1.0);

    vec3 F0 = mix(vec3(0.04), albedo, metallic);

    // 3-point studio light rig
    vec3 Lo = vec3(0.0);
    Lo += evalDirect(N, V, normalize(vec3(0.55, 0.72, 0.42)),  vec3(2.4, 2.32, 2.20), albedo, metallic, roughness, F0);
    Lo += evalDirect(N, V, normalize(vec3(-0.65, 0.25, 0.70)), vec3(0.75, 0.85, 1.05), albedo, metallic, roughness, F0);
    Lo += evalDirect(N, V, normalize(vec3(-0.35, 0.55, -0.75)),vec3(1.10, 1.15, 1.25), albedo, metallic, roughness, F0);

    // Analytic studio IBL
    float NdotV = clamp(dot(N, V), 0.001, 0.999);
    vec3 F = fresnelRoughness(NdotV, F0, roughness);
    vec3 kD = (1.0 - F) * (1.0 - metallic);
    vec3 diffuseEnv = sampleStudioEnv(N, 1.0) * albedo;
    vec3 specEnv = sampleStudioEnv(reflect(-V, N), roughness) * F;
    vec3 ambient = (kD * diffuseEnv + specEnv) * materialAO * 0.55;

    vec3 emissive = texture(uEmissiveMap, uv).rgb * uEmissiveFactor;
    vec3 color = acesToneMap(ambient + Lo + emissive);
    color = pow(color, vec3(1.0 / 2.2));

    float outAlpha = (uAlphaMode == 2) ? baseSample.a : 1.0;
    FragColor = vec4(color, outAlpha);
}
)";

GLuint compileProgram(const char *vertSrc, const char *fragSrc)
{
    auto compile = [](GLenum type, const char *src) -> GLuint {
        GLuint s = glCreateShader(type);
        glShaderSource(s, 1, &src, nullptr);
        glCompileShader(s);
        GLint ok = 0;
        glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
        if (!ok)
        {
            char log[512]{};
            glGetShaderInfoLog(s, 512, nullptr, log);
            Log::Print(std::string("PREVIEW SHADER COMPILE ERROR: ") + log, "MaterialPreview", LogType::LOG_ERROR);
            glDeleteShader(s);
            return 0;
        }
        return s;
    };

    const GLuint vs = compile(GL_VERTEX_SHADER, vertSrc);
    const GLuint fs = compile(GL_FRAGMENT_SHADER, fragSrc);
    if (!vs || !fs)
    {
        if (vs) glDeleteShader(vs);
        if (fs) glDeleteShader(fs);
        return 0;
    }

    GLuint prog = glCreateProgram();
    glAttachShader(prog, vs);
    glAttachShader(prog, fs);
    glLinkProgram(prog);
    glDeleteShader(vs);
    glDeleteShader(fs);

    GLint ok = 0;
    glGetProgramiv(prog, GL_LINK_STATUS, &ok);
    if (!ok)
    {
        char log[512]{};
        glGetProgramInfoLog(prog, 512, nullptr, log);
        Log::Print(std::string("PREVIEW SHADER LINK ERROR: ") + log, "MaterialPreview", LogType::LOG_ERROR);
        glDeleteProgram(prog);
        return 0;
    }
    return prog;
}
} // namespace

bool MaterialPreviewRenderer::ensureInitialized()
{
    if (initialized)
        return true;
    if (initFailed)
        return false;

    pbrProgram = compileProgram(kPreviewVert, kPreviewFrag);
    backdropProgram = compileProgram(kBackdropVert, kBackdropFrag);
    if (!pbrProgram || !backdropProgram)
    {
        shutdown();
        initFailed = true;
        return false;
    }

    glGenVertexArrays(1, &emptyVao);

    const unsigned char whitePx[4] = {255, 255, 255, 255};
    glGenTextures(1, &defaultWhiteTex);
    glBindTexture(GL_TEXTURE_2D, defaultWhiteTex);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, 1, 1, 0, GL_RGBA, GL_UNSIGNED_BYTE, whitePx);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);

    const unsigned char flatNormPx[4] = {128, 128, 255, 255};
    glGenTextures(1, &defaultNormalTex);
    glBindTexture(GL_TEXTURE_2D, defaultNormalTex);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, 1, 1, 0, GL_RGBA, GL_UNSIGNED_BYTE, flatNormPx);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glBindTexture(GL_TEXTURE_2D, 0);

    glUseProgram(pbrProgram);
    glUniform1i(glGetUniformLocation(pbrProgram, "uAlbedoMap"), 0);
    glUniform1i(glGetUniformLocation(pbrProgram, "uOrmMap"), 1);
    glUniform1i(glGetUniformLocation(pbrProgram, "uNormalMap"), 2);
    glUniform1i(glGetUniformLocation(pbrProgram, "uEmissiveMap"), 3);
    glUseProgram(0);

    buildSphereMesh();
    buildCubeMesh();
    buildPlaneMesh();

    initialized = true;
    return true;
}

void MaterialPreviewRenderer::uploadMesh(PreviewMesh &mesh,
                                         const float *vertices,
                                         std::size_t floatCount,
                                         const uint32_t *indices,
                                         std::size_t indexCount)
{
    glGenVertexArrays(1, &mesh.vao);
    glGenBuffers(1, &mesh.vbo);
    glGenBuffers(1, &mesh.ebo);

    glBindVertexArray(mesh.vao);
    glBindBuffer(GL_ARRAY_BUFFER, mesh.vbo);
    glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(floatCount * sizeof(float)), vertices, GL_STATIC_DRAW);

    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, mesh.ebo);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER, static_cast<GLsizeiptr>(indexCount * sizeof(uint32_t)), indices, GL_STATIC_DRAW);

    constexpr GLsizei stride = static_cast<GLsizei>(12 * sizeof(float)); // pos(3) + norm(3) + uv(2) + tan(4)
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, stride, reinterpret_cast<const void *>(0));
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, stride, reinterpret_cast<const void *>(3 * sizeof(float)));
    glEnableVertexAttribArray(2);
    glVertexAttribPointer(2, 2, GL_FLOAT, GL_FALSE, stride, reinterpret_cast<const void *>(6 * sizeof(float)));
    glEnableVertexAttribArray(3);
    glVertexAttribPointer(3, 4, GL_FLOAT, GL_FALSE, stride, reinterpret_cast<const void *>(8 * sizeof(float)));

    glBindVertexArray(0);
    mesh.indexCount = static_cast<GLsizei>(indexCount);
}

void MaterialPreviewRenderer::buildSphereMesh()
{
    constexpr int segs = 48;
    constexpr int rings = 24;
    std::vector<float> verts;
    std::vector<uint32_t> idx;

    for (int y = 0; y <= rings; ++y)
    {
        const float v = static_cast<float>(y) / static_cast<float>(rings);
        const float phi = v * Pi;
        const float sinPhi = std::sin(phi);
        const float cosPhi = std::cos(phi);

        for (int x = 0; x <= segs; ++x)
        {
            const float u = static_cast<float>(x) / static_cast<float>(segs);
            const float theta = u * 2.0f * Pi;
            const float sinTheta = std::sin(theta);
            const float cosTheta = std::cos(theta);

            const glm::vec3 n(sinPhi * cosTheta, cosPhi, sinPhi * sinTheta);
            const glm::vec3 p = n * 0.95f;
            const glm::vec3 t(-sinTheta, 0.0f, cosTheta);

            verts.insert(verts.end(), {p.x, p.y, p.z, n.x, n.y, n.z, u, v, t.x, t.y, t.z, 1.0f});
        }
    }

    for (int y = 0; y < rings; ++y)
    {
        for (int x = 0; x < segs; ++x)
        {
            const uint32_t i0 = static_cast<uint32_t>(y * (segs + 1) + x);
            const uint32_t i1 = i0 + 1;
            const uint32_t i2 = static_cast<uint32_t>((y + 1) * (segs + 1) + x);
            const uint32_t i3 = i2 + 1;
            idx.insert(idx.end(), {i0, i1, i2, i1, i3, i2});
        }
    }
    uploadMesh(sphereMesh, verts.data(), verts.size(), idx.data(), idx.size());
}

void MaterialPreviewRenderer::buildCubeMesh()
{
    std::vector<float> verts;
    std::vector<uint32_t> idx;
    const auto addFace = [&](glm::vec3 n, glm::vec3 t, glm::vec3 b) {
        const uint32_t base = static_cast<uint32_t>(verts.size() / 12);
        const float h = 0.72f;
        const glm::vec3 p0 = (n - t - b) * h;
        const glm::vec3 p1 = (n + t - b) * h;
        const glm::vec3 p2 = (n + t + b) * h;
        const glm::vec3 p3 = (n - t + b) * h;
        verts.insert(verts.end(), {p0.x, p0.y, p0.z, n.x, n.y, n.z, 0.0f, 1.0f, t.x, t.y, t.z, 1.0f});
        verts.insert(verts.end(), {p1.x, p1.y, p1.z, n.x, n.y, n.z, 1.0f, 1.0f, t.x, t.y, t.z, 1.0f});
        verts.insert(verts.end(), {p2.x, p2.y, p2.z, n.x, n.y, n.z, 1.0f, 0.0f, t.x, t.y, t.z, 1.0f});
        verts.insert(verts.end(), {p3.x, p3.y, p3.z, n.x, n.y, n.z, 0.0f, 0.0f, t.x, t.y, t.z, 1.0f});
        idx.insert(idx.end(), {base, base + 1, base + 2, base, base + 2, base + 3});
    };

    addFace({0, 0, 1}, {1, 0, 0}, {0, 1, 0});
    addFace({0, 0, -1}, {-1, 0, 0}, {0, 1, 0});
    addFace({1, 0, 0}, {0, 0, -1}, {0, 1, 0});
    addFace({-1, 0, 0}, {0, 0, 1}, {0, 1, 0});
    addFace({0, 1, 0}, {1, 0, 0}, {0, 0, -1});
    addFace({0, -1, 0}, {1, 0, 0}, {0, 0, 1});
    uploadMesh(cubeMesh, verts.data(), verts.size(), idx.data(), idx.size());
}

void MaterialPreviewRenderer::buildPlaneMesh()
{
    const float h = 0.95f;
    const float verts[] = {
        -h, -h, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 1.0f, 1.0f, 0.0f, 0.0f, 1.0f,
         h, -h, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f, 1.0f, 0.0f, 0.0f, 1.0f,
         h,  h, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 0.0f, 1.0f, 0.0f, 0.0f, 1.0f,
        -h,  h, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 1.0f,
    };
    const uint32_t idx[] = {0, 1, 2, 0, 2, 3};
    uploadMesh(planeMesh, verts, std::size(verts), idx, std::size(idx));
}

void MaterialPreviewRenderer::destroyMesh(PreviewMesh &mesh) noexcept
{
    if (mesh.vao) glDeleteVertexArrays(1, &mesh.vao);
    if (mesh.vbo) glDeleteBuffers(1, &mesh.vbo);
    if (mesh.ebo) glDeleteBuffers(1, &mesh.ebo);
    mesh = {};
}

GLuint MaterialPreviewRenderer::resolveTexture(const std::string &resourcePath,
                                               bool isSRGB,
                                               const Project::Project *project,
                                               GLuint fallback)
{
    if (resourcePath.empty() || !project)
        return fallback;

    const std::string key = (isSRGB ? "srgb|" : "lin|") + resourcePath;
    if (const auto it = textureCache.find(key); it != textureCache.end())
        return it->second.loaded ? it->second.texture.getID() : fallback;

    CachedTex entry{};
    if (const auto file = project->resolveResourcePath(resourcePath))
        entry.loaded = entry.texture.loadFromFile(*file, isSRGB);

    const GLuint id = entry.loaded ? entry.texture.getID() : fallback;
    textureCache.emplace(key, std::move(entry));
    return id;
}

GLuint MaterialPreviewRenderer::resolveOrmTexture(const Assets::MaterialAsset &material, const Project::Project *project)
{
    const bool hasSeparate =
        !material.aoTexture.empty() || !material.roughnessTexture.empty() || !material.metallicTexture.empty();
    if (!hasSeparate)
        return resolveTexture(material.ormTexture, false, project, defaultWhiteTex);

    if (!project)
        return defaultWhiteTex;

    const std::string key = "pack|" + material.ormTexture + "|" + material.aoTexture + "|" +
                            material.roughnessTexture + "|" + material.metallicTexture;
    if (const auto it = textureCache.find(key); it != textureCache.end())
        return it->second.loaded ? it->second.texture.getID() : defaultWhiteTex;

    const auto res = [project](const std::string &p) -> std::filesystem::path {
        if (p.empty())
            return {};
        const auto f = project->resolveResourcePath(p);
        return f ? *f : std::filesystem::path{};
    };

    CachedTex entry{};
    entry.loaded = entry.texture.loadPackedORM(res(material.ormTexture), res(material.aoTexture),
                                               res(material.roughnessTexture), res(material.metallicTexture));
    const GLuint id = entry.loaded ? entry.texture.getID() : defaultWhiteTex;
    textureCache.emplace(key, std::move(entry));
    return id;
}

void MaterialPreviewRenderer::render(const Assets::MaterialAsset &material,
                                     const Project::Project *project,
                                     PreviewShape shape,
                                     float yawRadians,
                                     float pitchRadians,
                                     float distance,
                                     int viewportX,
                                     int viewportY,
                                     int viewportWidth,
                                     int viewportHeight)
{
    if (viewportWidth <= 2 || viewportHeight <= 2 || !ensureInitialized())
        return;

    // Save GL state touched by preview (OctoGUI draws right after us)
    GLint prevViewport[4]{};
    GLint prevScissor[4]{};
    glGetIntegerv(GL_VIEWPORT, prevViewport);
    glGetIntegerv(GL_SCISSOR_BOX, prevScissor);
    const GLboolean prevScissorTest = glIsEnabled(GL_SCISSOR_TEST);
    const GLboolean prevDepthTest = glIsEnabled(GL_DEPTH_TEST);
    const GLboolean prevCullFace = glIsEnabled(GL_CULL_FACE);
    const GLboolean prevBlend = glIsEnabled(GL_BLEND);

    glViewport(viewportX, viewportY, viewportWidth, viewportHeight);
    glEnable(GL_SCISSOR_TEST);
    glScissor(viewportX, viewportY, viewportWidth, viewportHeight);
    glClear(GL_DEPTH_BUFFER_BIT);

    // 1. Studio gradient backdrop
    glDisable(GL_DEPTH_TEST);
    glDepthMask(GL_FALSE);
    glDisable(GL_CULL_FACE);
    glDisable(GL_BLEND);
    glUseProgram(backdropProgram);
    glBindVertexArray(emptyVao);
    glDrawArrays(GL_TRIANGLES, 0, 3);

    // 2. Orbit camera & 3D PBR shape
    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_LESS);
    glDepthMask(GL_TRUE);

    const bool doubleSided = material.doubleSided || shape == PreviewShape::Plane;
    if (doubleSided)
        glDisable(GL_CULL_FACE);
    else
    {
        glEnable(GL_CULL_FACE);
        glCullFace(GL_BACK);
        glFrontFace(GL_CCW);
    }

    if (material.alphaMode == Rendering::AlphaMode::Blend)
    {
        glEnable(GL_BLEND);
        glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    }

    const float aspect = static_cast<float>(viewportWidth) / static_cast<float>(viewportHeight);
    const glm::vec3 camPos(distance * std::cos(pitchRadians) * std::sin(yawRadians),
                           distance * std::sin(pitchRadians),
                           distance * std::cos(pitchRadians) * std::cos(yawRadians));
    const glm::mat4 view = glm::lookAt(camPos, glm::vec3(0.0f), glm::vec3(0.0f, 1.0f, 0.0f));
    const glm::mat4 proj = glm::perspective(glm::radians(40.0f), aspect, 0.05f, 50.0f);
    const glm::mat4 viewProj = proj * view;

    glUseProgram(pbrProgram);
    glUniformMatrix4fv(glGetUniformLocation(pbrProgram, "uViewProj"), 1, GL_FALSE, glm::value_ptr(viewProj));
    glUniform3fv(glGetUniformLocation(pbrProgram, "uCamPos"), 1, glm::value_ptr(camPos));
    glUniform4fv(glGetUniformLocation(pbrProgram, "uBaseColorFactor"), 1, glm::value_ptr(material.baseColorFactor));
    glUniform1f(glGetUniformLocation(pbrProgram, "uMetallicFactor"), material.metallicFactor);
    glUniform1f(glGetUniformLocation(pbrProgram, "uRoughnessFactor"), material.roughnessFactor);
    glUniform1f(glGetUniformLocation(pbrProgram, "uAoStrength"), material.aoStrength);
    glUniform1f(glGetUniformLocation(pbrProgram, "uNormalStrength"), material.normalStrength);
    const glm::vec3 emissive = material.emissiveColor * material.emissiveIntensity;
    glUniform3fv(glGetUniformLocation(pbrProgram, "uEmissiveFactor"), 1, glm::value_ptr(emissive));
    glUniform2fv(glGetUniformLocation(pbrProgram, "uUvTiling"), 1, glm::value_ptr(material.uvTiling));
    glUniform1i(glGetUniformLocation(pbrProgram, "uAlphaMode"), static_cast<int>(material.alphaMode));
    glUniform1f(glGetUniformLocation(pbrProgram, "uAlphaCutoff"), material.alphaCutoff);

    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, resolveTexture(material.albedoTexture, true, project, defaultWhiteTex));
    glActiveTexture(GL_TEXTURE1);
    glBindTexture(GL_TEXTURE_2D, resolveOrmTexture(material, project));
    glActiveTexture(GL_TEXTURE2);
    glBindTexture(GL_TEXTURE_2D, resolveTexture(material.normalTexture, false, project, defaultNormalTex));
    glActiveTexture(GL_TEXTURE3);
    glBindTexture(GL_TEXTURE_2D, resolveTexture(material.emissiveTexture, true, project, defaultWhiteTex));

    const PreviewMesh &mesh =
        (shape == PreviewShape::Cube) ? cubeMesh : ((shape == PreviewShape::Plane) ? planeMesh : sphereMesh);
    glBindVertexArray(mesh.vao);
    glDrawElements(GL_TRIANGLES, mesh.indexCount, GL_UNSIGNED_INT, nullptr);

    // Restore GL state cleanly
    glBindVertexArray(0);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, 0);
    glUseProgram(0);

    glViewport(prevViewport[0], prevViewport[1], prevViewport[2], prevViewport[3]);
    glScissor(prevScissor[0], prevScissor[1], prevScissor[2], prevScissor[3]);
    if (!prevScissorTest) glDisable(GL_SCISSOR_TEST);
    if (!prevDepthTest) glDisable(GL_DEPTH_TEST);
    if (!prevCullFace) glDisable(GL_CULL_FACE);
    if (prevBlend) glEnable(GL_BLEND); else glDisable(GL_BLEND);
}

void MaterialPreviewRenderer::clearTextureCache()
{
    textureCache.clear();
}

void MaterialPreviewRenderer::shutdown()
{
    textureCache.clear();
    destroyMesh(sphereMesh);
    destroyMesh(cubeMesh);
    destroyMesh(planeMesh);
    if (emptyVao) { glDeleteVertexArrays(1, &emptyVao); emptyVao = 0; }
    if (defaultWhiteTex) { glDeleteTextures(1, &defaultWhiteTex); defaultWhiteTex = 0; }
    if (defaultNormalTex) { glDeleteTextures(1, &defaultNormalTex); defaultNormalTex = 0; }
    if (pbrProgram) { glDeleteProgram(pbrProgram); pbrProgram = 0; }
    if (backdropProgram) { glDeleteProgram(backdropProgram); backdropProgram = 0; }
    initialized = false;
    initFailed = false;
}
} // namespace Cthulhu::Editor