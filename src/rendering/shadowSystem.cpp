#include "shadowSystem.hpp"

#include <algorithm>
#include <cmath>
#include <string>

#include <ext/matrix_clip_space.hpp>
#include <ext/matrix_transform.hpp>

#include "log_utils.hpp"
#include "materialAsset.hpp"
#include "model.hpp"
#include "pathEncoding.hpp"

namespace Cthulhu::Rendering
{
namespace
{
constexpr std::uint64_t kFnvOffsetBasis = 14695981039346656037ull;
constexpr std::uint64_t kFnvPrime = 1099511628211ull;

std::uint64_t hashBytes(std::uint64_t seed, const void *data, std::size_t size) noexcept
{
    const auto *bytes = static_cast<const unsigned char *>(data);
    std::uint64_t h = seed;
    for (std::size_t i = 0; i < size; ++i)
    {
        h ^= static_cast<std::uint64_t>(bytes[i]);
        h *= kFnvPrime;
    }
    return h;
}

template <typename T> std::uint64_t hashValue(std::uint64_t seed, const T &value) noexcept
{
    return hashBytes(seed, &value, sizeof(T));
}

bool aabbIntersectsSphere(const Scene::AABB &box, const glm::vec3 &center, float radius) noexcept
{
    const glm::vec3 closest = glm::clamp(center, box.min, box.max);
    const glm::vec3 diff = center - closest;
    return glm::dot(diff, diff) <= radius * radius;
}

void allocateDepthTextureArray(GLuint fbo, GLuint &texArray, unsigned int resolution, std::size_t layers)
{
    if (texArray != 0)
    {
        glDeleteTextures(1, &texArray);
        texArray = 0;
    }

    glGenTextures(1, &texArray);
    glBindTexture(GL_TEXTURE_2D_ARRAY, texArray);
    glTexImage3D(GL_TEXTURE_2D_ARRAY,
                 0,
                 GL_DEPTH_COMPONENT32F,
                 static_cast<GLsizei>(resolution),
                 static_cast<GLsizei>(resolution),
                 static_cast<GLsizei>(layers),
                 0,
                 GL_DEPTH_COMPONENT,
                 GL_FLOAT,
                 nullptr);

    glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_COMPARE_MODE, GL_COMPARE_REF_TO_TEXTURE);
    glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_COMPARE_FUNC, GL_LEQUAL);
    glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_BORDER);
    glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_BORDER);
    const float borderColor[4] = {1.0f, 1.0f, 1.0f, 1.0f};
    glTexParameterfv(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_BORDER_COLOR, borderColor);
    glBindTexture(GL_TEXTURE_2D_ARRAY, 0);

    glBindFramebuffer(GL_FRAMEBUFFER, fbo);
    glFramebufferTextureLayer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, texArray, 0, 0);
    glDrawBuffer(GL_NONE);
    glReadBuffer(GL_NONE);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
}
} // namespace

void ShadowSystem::init(const Project::ProjectRenderingSettings &settings,
                        const std::filesystem::path &engineResourceRoot)
{
    dirResolution = std::clamp(settings.directionalShadowResolution, 256u, 4096u);
    activeCascadeCount = std::clamp(settings.directionalShadowCascades, 1u, MAX_SHADOW_CASCADES);
    localResolution = std::clamp(settings.localShadowResolution, 256u, 4096u);

    const std::string shaderPath = Utils::pathToUtf8(engineResourceRoot / "shaders/forward/shadow_depth.glsl");
    standardShader.load(shaderPath, "#define PASS_STANDARD");
    pointShader.load(shaderPath, "#define PASS_POINT");

    // Directional CSM FBO + array
    glGenFramebuffers(1, &dirFBO);
    allocateDepthTextureArray(dirFBO, dirDepthArray, dirResolution, activeCascadeCount);

    // Spot FBO + 1-layer initial array
    glGenFramebuffers(1, &spotFBO);
    spotAllocatedCount = 1;
    allocateDepthTextureArray(spotFBO, spotDepthArray, localResolution, spotAllocatedCount);

    // Point cubemap array FBO + depth RBO
    GLint maxArrayLayers = 0;
    glGetIntegerv(GL_MAX_ARRAY_TEXTURE_LAYERS, &maxArrayLayers);
    pointMaxCubes = maxArrayLayers > 0 ? static_cast<std::size_t>(maxArrayLayers) / 6 : 0;

    glGenTextures(1, &pointCubeArray);
    glBindTexture(GL_TEXTURE_CUBE_MAP_ARRAY, pointCubeArray);
    glTexParameteri(GL_TEXTURE_CUBE_MAP_ARRAY, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_CUBE_MAP_ARRAY, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_CUBE_MAP_ARRAY, GL_TEXTURE_WRAP_R, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_CUBE_MAP_ARRAY, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_CUBE_MAP_ARRAY, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glBindTexture(GL_TEXTURE_CUBE_MAP_ARRAY, 0);

    glGenRenderbuffers(1, &pointRBO);
    glBindRenderbuffer(GL_RENDERBUFFER, pointRBO);
    glRenderbufferStorage(GL_RENDERBUFFER,
                          GL_DEPTH_COMPONENT24,
                          static_cast<GLsizei>(localResolution),
                          static_cast<GLsizei>(localResolution));

    glGenFramebuffers(1, &pointFBO);
    glBindFramebuffer(GL_FRAMEBUFFER, pointFBO);
    glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, pointRBO);
    glDrawBuffer(GL_COLOR_ATTACHMENT0);
    glReadBuffer(GL_NONE);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);

    cachedPointHashes.fill(0);
    cachedSpotHashes.fill(0);
    initialized = true;
}

void ShadowSystem::configure(const Project::ProjectRenderingSettings &settings)
{
    const unsigned int clampedDirRes = std::clamp(settings.directionalShadowResolution, 256u, 4096u);
    const unsigned int clampedCascades = std::clamp(settings.directionalShadowCascades, 1u, MAX_SHADOW_CASCADES);
    if (clampedDirRes != dirResolution || clampedCascades != activeCascadeCount)
    {
        dirResolution = clampedDirRes;
        activeCascadeCount = clampedCascades;
        if (initialized)
        {
            allocateDepthTextureArray(dirFBO, dirDepthArray, dirResolution, activeCascadeCount);
        }
    }

    const unsigned int clampedLocal = std::clamp(settings.localShadowResolution, 256u, 4096u);
    if (clampedLocal != localResolution)
    {
        localResolution = clampedLocal;
        if (initialized)
        {
            spotAllocatedCount = std::max<std::size_t>(spotAllocatedCount, 1);
            allocateDepthTextureArray(spotFBO, spotDepthArray, localResolution, spotAllocatedCount);

            if (pointRBO != 0)
            {
                glBindRenderbuffer(GL_RENDERBUFFER, pointRBO);
                glRenderbufferStorage(GL_RENDERBUFFER,
                                      GL_DEPTH_COMPONENT24,
                                      static_cast<GLsizei>(localResolution),
                                      static_cast<GLsizei>(localResolution));
                glBindRenderbuffer(GL_RENDERBUFFER, 0);
            }
            pointAllocatedCubes = 0;
            pointFailedCubes = 0;
        }
    }
}

std::size_t ShadowSystem::ensureSpotCapacity(std::size_t requestedSpotCount)
{
    const std::size_t target = std::min<std::size_t>(requestedSpotCount, KRAKEN_MAX_SPOT_SHADOWS);
    if (!initialized || target == 0)
    {
        return target;
    }

    if (target > spotAllocatedCount)
    {
        spotAllocatedCount = target;
        allocateDepthTextureArray(spotFBO, spotDepthArray, localResolution, spotAllocatedCount);
    }
    return std::min(target, spotAllocatedCount);
}

std::size_t ShadowSystem::ensurePointCapacity(std::size_t requestedCubeCount)
{
    const std::size_t targetCubeCount = std::min(requestedCubeCount, pointMaxCubes);
    if (targetCubeCount <= pointAllocatedCubes)
    {
        return targetCubeCount;
    }
    if (targetCubeCount <= pointFailedCubes)
    {
        return std::min(pointAllocatedCubes, targetCubeCount);
    }

    const GLsizei layerCount = static_cast<GLsizei>(targetCubeCount * 6);
    glBindTexture(GL_TEXTURE_CUBE_MAP_ARRAY, pointCubeArray);
    glTexImage3D(GL_TEXTURE_CUBE_MAP_ARRAY,
                 0,
                 GL_R32F,
                 static_cast<GLsizei>(localResolution),
                 static_cast<GLsizei>(localResolution),
                 layerCount,
                 0,
                 GL_RED,
                 GL_FLOAT,
                 nullptr);
    GLint allocatedLayerCount = 0;
    glGetTexLevelParameteriv(GL_TEXTURE_CUBE_MAP_ARRAY, 0, GL_TEXTURE_DEPTH, &allocatedLayerCount);
    glBindTexture(GL_TEXTURE_CUBE_MAP_ARRAY, 0);
    if (allocatedLayerCount < layerCount)
    {
        KalaHeaders::KalaLog::Log::Print("POINT SHADOW ARRAY ALLOCATION FAILED",
                                         "ShadowSystem",
                                         KalaHeaders::KalaLog::LogType::LOG_ERROR);
        pointFailedCubes = targetCubeCount;
        return std::min(pointAllocatedCubes, targetCubeCount);
    }

    glBindFramebuffer(GL_FRAMEBUFFER, pointFBO);
    glFramebufferTextureLayer(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, pointCubeArray, 0, 0);
    const GLenum status = glCheckFramebufferStatus(GL_FRAMEBUFFER);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    if (status != GL_FRAMEBUFFER_COMPLETE)
    {
        KalaHeaders::KalaLog::Log::Print("POINT SHADOW ARRAY FBO NOT COMPLETE: " + std::to_string(status),
                                         "ShadowSystem",
                                         KalaHeaders::KalaLog::LogType::LOG_ERROR);
        pointFailedCubes = targetCubeCount;
        return std::min(pointAllocatedCubes, targetCubeCount);
    }

    pointAllocatedCubes = targetCubeCount;
    pointFailedCubes = 0;
    return targetCubeCount;
}

void ShadowSystem::updateCascades(const RenderView &view, const glm::vec3 &lightDirection)
{
    const float dirLen = glm::length(lightDirection);
    const glm::vec3 dir = dirLen > 1e-4f ? (lightDirection / dirLen) : glm::vec3(-0.2f, -1.0f, -0.3f);

    const float nearPlane = std::max(view.nearPlane, 0.05f);
    const float farPlane = std::max(std::min(view.farPlane, 120.0f), nearPlane + 1.0f);
    shadowFarDistance = farPlane;

    const float aspect =
        (view.width > 0 && view.height > 0) ? (static_cast<float>(view.width) / static_cast<float>(view.height)) : 1.0f;
    const float fovRad = glm::radians(std::clamp(view.fovDegrees, 10.0f, 160.0f));

    // Practical Split Scheme (PSSM): 75% logarithmic, 25% uniform
    constexpr float lambda = 0.75f;
    std::array<float, MAX_SHADOW_CASCADES + 1> splitBounds{};
    splitBounds[0] = nearPlane;
    for (unsigned int i = 0; i < activeCascadeCount; ++i)
    {
        const float p = static_cast<float>(i + 1) / static_cast<float>(activeCascadeCount);
        const float logSplit = nearPlane * std::pow(farPlane / nearPlane, p);
        const float uniSplit = nearPlane + (farPlane - nearPlane) * p;
        splitBounds[i + 1] = uniSplit + lambda * (logSplit - uniSplit);
    }

    const glm::vec3 up = std::abs(dir.y) > 0.99f ? glm::vec3(0.0f, 0.0f, 1.0f) : glm::vec3(0.0f, 1.0f, 0.0f);
    const glm::mat4 lightRot = glm::lookAt(glm::vec3(0.0f), dir, up);
    const glm::mat4 invLightRot = glm::inverse(lightRot);

    cascadeSplits = glm::vec4(farPlane);
    cascadeTexelSizes = glm::vec4(0.01f);

    for (unsigned int i = 0; i < MAX_SHADOW_CASCADES; ++i)
    {
        if (i >= activeCascadeCount)
        {
            cascadeMatrices[i] = cascadeMatrices[activeCascadeCount - 1];
            cascadeSplits[static_cast<glm::length_t>(i)] = farPlane;
            cascadeTexelSizes[static_cast<glm::length_t>(i)] =
                cascadeTexelSizes[static_cast<glm::length_t>(activeCascadeCount - 1)];
            continue;
        }

        const float sliceNear = splitBounds[i];
        const float sliceFar = splitBounds[i + 1];
        cascadeSplits[static_cast<glm::length_t>(i)] = sliceFar;

        const glm::mat4 sliceProj = glm::perspective(fovRad, aspect, sliceNear, sliceFar);
        const glm::mat4 invSliceVP = glm::inverse(sliceProj * view.view);

        std::array<glm::vec3, 8> corners{};
        glm::vec3 center(0.0f);
        std::size_t idx = 0;
        for (int x = 0; x < 2; ++x)
        {
            for (int y = 0; y < 2; ++y)
            {
                for (int z = 0; z < 2; ++z)
                {
                    const glm::vec4 ndc(x ? 1.0f : -1.0f, y ? 1.0f : -1.0f, z ? 1.0f : -1.0f, 1.0f);
                    glm::vec4 world = invSliceVP * ndc;
                    world /= world.w;
                    corners[idx++] = glm::vec3(world);
                    center += glm::vec3(world);
                }
            }
        }
        center /= 8.0f;

        // Rotation-invariant bounding sphere radius prevents texel-size shimmering on camera rotation
        float radius = 0.0f;
        for (const glm::vec3 &c : corners)
        {
            radius = std::max(radius, glm::length(c - center));
        }
        radius = std::max(std::ceil(radius * 16.0f) / 16.0f, 0.5f);

        const float worldUnitsPerTexel = (2.0f * radius) / static_cast<float>(dirResolution);
        cascadeTexelSizes[static_cast<glm::length_t>(i)] = worldUnitsPerTexel;

        glm::vec3 centerLS = glm::vec3(lightRot * glm::vec4(center, 1.0f));
        centerLS.x = std::floor(centerLS.x / worldUnitsPerTexel) * worldUnitsPerTexel;
        centerLS.y = std::floor(centerLS.y / worldUnitsPerTexel) * worldUnitsPerTexel;
        const glm::vec3 snappedCenter = glm::vec3(invLightRot * glm::vec4(centerLS, 1.0f));

        const float zPullBack = std::max(radius * 4.0f, 50.0f);
        const glm::vec3 eye = snappedCenter - dir * zPullBack;
        const glm::mat4 lightView = glm::lookAt(eye, snappedCenter, up);
        const glm::mat4 lightProj = glm::ortho(-radius, radius, -radius, radius, 0.1f, zPullBack + radius * 2.0f);
        cascadeMatrices[i] = lightProj * lightView;
    }
}

void ShadowSystem::updateSpotMatrix(std::size_t slot, const SpotLight &light)
{
    if (slot >= KRAKEN_MAX_SPOT_SHADOWS)
    {
        return;
    }

    const float dirLen = glm::length(light.direction);
    const glm::vec3 dir = dirLen > 1e-4f ? (light.direction / dirLen) : glm::vec3(0.0f, -1.0f, 0.0f);
    const glm::vec3 up = std::abs(dir.y) > 0.99f ? glm::vec3(0.0f, 0.0f, 1.0f) : glm::vec3(0.0f, 1.0f, 0.0f);

    const float innerDeg = std::clamp(light.innerConeDegrees, 0.5f, 84.5f);
    const float outerDeg = std::clamp(std::max(light.outerConeDegrees, innerDeg + 0.5f), 1.0f, 85.0f);
    const float fovRad = glm::radians(std::clamp(outerDeg * 2.0f, 4.0f, 170.0f));
    const float farPlane = std::max(light.range, 0.5f);

    const glm::mat4 lightView = glm::lookAt(light.position, light.position + dir, up);
    const glm::mat4 lightProj = glm::perspective(fovRad, 1.0f, 0.1f, farPlane);
    spotMatrices[slot] = lightProj * lightView;
}

void ShadowSystem::beginDepthArrayLayer(GLuint fbo,
                                        GLuint texArray,
                                        unsigned int resolution,
                                        std::size_t layer,
                                        const glm::mat4 &lightSpaceMatrix)
{
    glBindFramebuffer(GL_FRAMEBUFFER, fbo);
    glFramebufferTextureLayer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, texArray, 0, static_cast<GLint>(layer));
    glViewport(0, 0, static_cast<GLsizei>(resolution), static_cast<GLsizei>(resolution));

    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_LESS);
    glDepthMask(GL_TRUE);
    glClear(GL_DEPTH_BUFFER_BIT);

    glEnable(GL_POLYGON_OFFSET_FILL);
    glPolygonOffset(1.5f, 3.0f);

    standardShader.use();
    standardShader.setMat4("lightSpaceMatrix", lightSpaceMatrix);
}

void ShadowSystem::render(const RenderScene &scene,
                          const RenderView &view,
                          std::span<const std::size_t> pointShadowIndices,
                          std::span<const std::size_t> spotShadowIndices)
{
    // 1. Precompute world AABB, mirrored flag, and geometry hash once per renderable
    cachedCasters.clear();
    cachedCasters.reserve(scene.renderables.size());
    for (const auto &renderable : scene.renderables)
    {
        if (!renderable.model || (view.viewmodelPassActive && renderable.isViewmodel))
        {
            continue;
        }
        CachedShadowCaster caster{};
        caster.renderable = &renderable;
        caster.worldBounds = transformAABB({renderable.boundsMin, renderable.boundsMax}, renderable.modelMatrix);
        caster.mirrored = glm::determinant(glm::mat3(renderable.modelMatrix)) < 0.0f;

        std::uint64_t h = kFnvOffsetBasis;
        const auto modelPtr = reinterpret_cast<std::uintptr_t>(renderable.model);
        h = hashValue(h, modelPtr);
        h = hashBytes(h, &renderable.modelMatrix, sizeof(glm::mat4));
        if (renderable.materialOverride)
        {
            const uint8_t alphaByte = static_cast<uint8_t>(renderable.materialOverride->alphaMode);
            const uint8_t sidedByte = renderable.materialOverride->doubleSided ? 1u : 0u;
            h = hashValue(h, alphaByte);
            h = hashValue(h, sidedByte);
        }
        caster.geometryHash = h;
        cachedCasters.push_back(caster);
    }

    bool cullEnabled = true;
    bool frontFaceCW = false;
    const auto resetRasterState = [&]() {
        if (!cullEnabled)
        {
            glEnable(GL_CULL_FACE);
            cullEnabled = true;
        }
        if (frontFaceCW)
        {
            glFrontFace(GL_CCW);
            frontFaceCW = false;
        }
    };

    const auto drawShadowCaster = [&](const CachedShadowCaster &caster, Shader &depthShader) {
        const Renderable &renderable = *caster.renderable;
        if (caster.mirrored != frontFaceCW)
        {
            glFrontFace(caster.mirrored ? GL_CW : GL_CCW);
            frontFaceCW = caster.mirrored;
        }
        depthShader.setMat4("model", renderable.modelMatrix);
        const auto &materials = renderable.model->materials;
        for (auto &mesh : renderable.model->meshes)
        {
            bool doubleSided = false;
            if (renderable.materialOverride)
            {
                if (renderable.materialOverride->alphaMode == AlphaMode::Blend)
                {
                    continue;
                }
                doubleSided = renderable.materialOverride->doubleSided;
            }
            else if (mesh.materialIndex >= 0 && mesh.materialIndex < static_cast<int>(materials.size()))
            {
                const auto &mat = materials[static_cast<std::size_t>(mesh.materialIndex)];
                if (mat.alphaMode == AlphaMode::Blend)
                {
                    continue;
                }
                doubleSided = mat.doubleSided;
            }
            const bool wantCull = !doubleSided;
            if (wantCull != cullEnabled)
            {
                if (wantCull)
                    glEnable(GL_CULL_FACE);
                else
                    glDisable(GL_CULL_FACE);
                cullEnabled = wantCull;
            }
            mesh.draw();
        }
    };

    // 2. Directional Cascaded Shadow Maps
    updateCascades(view, scene.sunLight.direction);
    if (scene.sunLight.castShadows && scene.sunLight.intensity > 0.0f)
    {
        glEnable(GL_CULL_FACE);
        glFrontFace(GL_CCW);
        cullEnabled = true;
        frontFaceCW = false;

        for (unsigned int cascade = 0; cascade < activeCascadeCount; ++cascade)
        {
            Scene::Frustum cascadeFrustum{};
            cascadeFrustum.extractFromMatrix(cascadeMatrices[cascade]);

            beginDepthArrayLayer(dirFBO, dirDepthArray, dirResolution, cascade, cascadeMatrices[cascade]);
            for (const auto &caster : cachedCasters)
            {
                if (!cascadeFrustum.testAABB(caster.worldBounds.min, caster.worldBounds.max))
                {
                    continue;
                }
                drawShadowCaster(caster, standardShader);
            }
        }
        resetRasterState();
        glDisable(GL_POLYGON_OFFSET_FILL);
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
    }

    // 3. Point Light Shadows
    for (std::size_t slot = pointShadowIndices.size(); slot < KRAKEN_MAX_POINT_SHADOWS; ++slot)
    {
        cachedPointHashes[slot] = 0;
    }

    for (std::size_t slot = 0; slot < pointShadowIndices.size(); ++slot)
    {
        const std::size_t lightIndex = pointShadowIndices[slot];
        if (lightIndex >= scene.pointLights.size() || slot >= pointAllocatedCubes)
        {
            cachedPointHashes[slot] = 0;
            continue;
        }

        const PointLight &light = scene.pointLights[lightIndex];
        const glm::vec3 lightPos = light.position;
        const float farPlane = std::max(light.radius, 0.5f);

        intersectingIndices.clear();
        std::uint64_t slotHash = kFnvOffsetBasis;
        slotHash = hashValue(slotHash, localResolution);
        slotHash = hashValue(slotHash, pointAllocatedCubes);
        slotHash = hashValue(slotHash, pointCubeArray);
        slotHash = hashValue(slotHash, lightPos);
        slotHash = hashValue(slotHash, farPlane);

        for (std::size_t cIdx = 0; cIdx < cachedCasters.size(); ++cIdx)
        {
            if (aabbIntersectsSphere(cachedCasters[cIdx].worldBounds, lightPos, farPlane))
            {
                intersectingIndices.push_back(cIdx);
                slotHash = hashValue(slotHash, cachedCasters[cIdx].geometryHash);
            }
        }
        if (slotHash == 0)
        {
            slotHash = 1;
        }
        if (cachedPointHashes[slot] == slotHash)
        {
            continue;
        }

        const glm::mat4 faceProj = glm::perspective(glm::radians(90.0f), 1.0f, 0.1f, farPlane);
        const glm::mat4 captureViews[6] = {
            glm::lookAt(lightPos, lightPos + glm::vec3(1.0f, 0.0f, 0.0f), glm::vec3(0.0f, -1.0f, 0.0f)),
            glm::lookAt(lightPos, lightPos + glm::vec3(-1.0f, 0.0f, 0.0f), glm::vec3(0.0f, -1.0f, 0.0f)),
            glm::lookAt(lightPos, lightPos + glm::vec3(0.0f, 1.0f, 0.0f), glm::vec3(0.0f, 0.0f, 1.0f)),
            glm::lookAt(lightPos, lightPos + glm::vec3(0.0f, -1.0f, 0.0f), glm::vec3(0.0f, 0.0f, -1.0f)),
            glm::lookAt(lightPos, lightPos + glm::vec3(0.0f, 0.0f, 1.0f), glm::vec3(0.0f, -1.0f, 0.0f)),
            glm::lookAt(lightPos, lightPos + glm::vec3(0.0f, 0.0f, -1.0f), glm::vec3(0.0f, -1.0f, 0.0f)),
        };

        glEnable(GL_CULL_FACE);
        glFrontFace(GL_CCW);
        cullEnabled = true;
        frontFaceCW = false;

        glBindFramebuffer(GL_FRAMEBUFFER, pointFBO);
        glViewport(0, 0, static_cast<GLsizei>(localResolution), static_cast<GLsizei>(localResolution));
        glEnable(GL_DEPTH_TEST);
        glDepthFunc(GL_LESS);
        glDepthMask(GL_TRUE);
        glClearColor(1.0f, 1.0f, 1.0f, 1.0f);

        pointShader.use();
        pointShader.setMat4("projection", faceProj);
        pointShader.setVec3("lightPos", lightPos);
        pointShader.setFloat("farPlane", farPlane);

        for (int face = 0; face < 6; ++face)
        {
            Scene::Frustum faceFrustum{};
            faceFrustum.extractFromMatrix(faceProj * captureViews[face]);

            const GLint layer = static_cast<GLint>(slot * 6 + static_cast<std::size_t>(face));
            glFramebufferTextureLayer(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, pointCubeArray, 0, layer);
            glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
            pointShader.setMat4("view", captureViews[face]);

            for (const std::size_t cIdx : intersectingIndices)
            {
                const auto &caster = cachedCasters[cIdx];
                if (!faceFrustum.testAABB(caster.worldBounds.min, caster.worldBounds.max))
                {
                    continue;
                }
                drawShadowCaster(caster, pointShader);
            }
        }
        resetRasterState();
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
        cachedPointHashes[slot] = slotHash;
    }

    // 4. Spot Light Shadows
    for (std::size_t slot = spotShadowIndices.size(); slot < KRAKEN_MAX_SPOT_SHADOWS; ++slot)
    {
        cachedSpotHashes[slot] = 0;
    }

    for (std::size_t slot = 0; slot < spotShadowIndices.size(); ++slot)
    {
        const std::size_t lightIndex = spotShadowIndices[slot];
        if (lightIndex >= scene.spotLights.size() || slot >= spotAllocatedCount)
        {
            cachedSpotHashes[slot] = 0;
            continue;
        }

        updateSpotMatrix(slot, scene.spotLights[lightIndex]);
        const glm::mat4 &lightMat = spotMatrices[slot];

        Scene::Frustum spotFrustum{};
        spotFrustum.extractFromMatrix(lightMat);

        intersectingIndices.clear();
        std::uint64_t slotHash = kFnvOffsetBasis;
        slotHash = hashValue(slotHash, localResolution);
        slotHash = hashValue(slotHash, spotAllocatedCount);
        slotHash = hashValue(slotHash, spotDepthArray);
        slotHash = hashBytes(slotHash, &lightMat, sizeof(glm::mat4));

        for (std::size_t cIdx = 0; cIdx < cachedCasters.size(); ++cIdx)
        {
            if (spotFrustum.testAABB(cachedCasters[cIdx].worldBounds.min, cachedCasters[cIdx].worldBounds.max))
            {
                intersectingIndices.push_back(cIdx);
                slotHash = hashValue(slotHash, cachedCasters[cIdx].geometryHash);
            }
        }
        if (slotHash == 0)
        {
            slotHash = 1;
        }
        if (cachedSpotHashes[slot] == slotHash)
        {
            continue;
        }

        glEnable(GL_CULL_FACE);
        glFrontFace(GL_CCW);
        cullEnabled = true;
        frontFaceCW = false;

        beginDepthArrayLayer(spotFBO, spotDepthArray, localResolution, slot, lightMat);
        for (const std::size_t cIdx : intersectingIndices)
        {
            drawShadowCaster(cachedCasters[cIdx], standardShader);
        }
        resetRasterState();
        glDisable(GL_POLYGON_OFFSET_FILL);
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
        cachedSpotHashes[slot] = slotHash;
    }
}

void ShadowSystem::fillUniforms(SceneUniforms &ubo,
                                bool dirShadowsOn,
                                std::size_t activeSpotShadowCount) const noexcept
{
    for (unsigned int i = 0; i < MAX_SHADOW_CASCADES; ++i)
    {
        ubo.cascadeMatrices[i] = cascadeMatrices[i];
    }
    ubo.cascadeSplits = cascadeSplits;
    ubo.cascadeTexelSizes = cascadeTexelSizes;
    ubo.shadowParams = glm::vec4(static_cast<float>(activeCascadeCount),
                                 dirShadowsOn ? 1.0f : 0.0f,
                                 shadowFarDistance,
                                 static_cast<float>(activeSpotShadowCount));
    for (std::size_t i = 0; i < KRAKEN_MAX_SPOT_SHADOWS; ++i)
    {
        ubo.spotShadowMatrices[i] = spotMatrices[i];
    }
}

void ShadowSystem::bindTextures() const noexcept
{
    glActiveTexture(GL_TEXTURE1);
    glBindTexture(GL_TEXTURE_2D_ARRAY, dirDepthArray);
    glActiveTexture(GL_TEXTURE2);
    glBindTexture(GL_TEXTURE_CUBE_MAP_ARRAY, pointCubeArray);
    glActiveTexture(GL_TEXTURE3);
    glBindTexture(GL_TEXTURE_2D_ARRAY, spotDepthArray);
}

void ShadowSystem::shutdown()
{
    standardShader.destroy();
    pointShader.destroy();

    if (dirFBO != 0)
    {
        glDeleteFramebuffers(1, &dirFBO);
        dirFBO = 0;
    }
    if (dirDepthArray != 0)
    {
        glDeleteTextures(1, &dirDepthArray);
        dirDepthArray = 0;
    }
    if (spotFBO != 0)
    {
        glDeleteFramebuffers(1, &spotFBO);
        spotFBO = 0;
    }
    if (spotDepthArray != 0)
    {
        glDeleteTextures(1, &spotDepthArray);
        spotDepthArray = 0;
    }
    if (pointFBO != 0)
    {
        glDeleteFramebuffers(1, &pointFBO);
        pointFBO = 0;
    }
    if (pointCubeArray != 0)
    {
        glDeleteTextures(1, &pointCubeArray);
        pointCubeArray = 0;
    }
    if (pointRBO != 0)
    {
        glDeleteRenderbuffers(1, &pointRBO);
        pointRBO = 0;
    }

    spotAllocatedCount = 0;
    pointAllocatedCubes = 0;
    pointFailedCubes = 0;
    cachedCasters.clear();
    intersectingIndices.clear();
    cachedPointHashes.fill(0);
    cachedSpotHashes.fill(0);
    initialized = false;
}
} // namespace Cthulhu::Rendering