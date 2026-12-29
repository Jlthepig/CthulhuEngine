#include "krakenPasses.hpp"

#include <algorithm>
#include <cstddef>
#include <limits>
#include <fstream>
#include <type_traits>

#include <ext/matrix_transform.hpp>
#include <ext/matrix_clip_space.hpp>

#include "log_utils.hpp"
#include "materialAsset.hpp"
#include "model.hpp"
#include "renderContext.hpp"
#include "cortaoParameters.hpp"

using KalaHeaders::KalaLog::Log;
using KalaHeaders::KalaLog::LogType;

namespace Cthulhu::Rendering
{
static_assert(std::is_standard_layout_v<OverlayVertex>);


// <<<< ShadowPass >>>>

namespace
{
constexpr std::uint64_t kFnvOffsetBasis = 14695981039346656037ull;
constexpr std::uint64_t kFnvPrime = 1099511628211ull;

inline std::uint64_t hashBytes(std::uint64_t seed, const void *data, std::size_t size) noexcept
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

template <typename T> inline std::uint64_t hashValue(std::uint64_t seed, const T &value) noexcept
{
    return hashBytes(seed, &value, sizeof(T));
}

inline bool aabbIntersectsSphere(const Scene::AABB &box, const glm::vec3 &center, float radius) noexcept
{
    const glm::vec3 closest = glm::clamp(center, box.min, box.max);
    const glm::vec3 diff = center - closest;
    return glm::dot(diff, diff) <= radius * radius;
}
} // namespace

bool ShadowPass::init(RenderContext &)
{
    cachedPointHashes_.fill(0);
    cachedSpotHashes_.fill(0);
    return true;
}

void ShadowPass::execute(RenderContext &ctx, const RenderScene &scene, const RenderView &view)
{
    // 1. Precompute world AABB, mirrored flag, and geometry hash once per renderable
    cachedCasters_.clear();
    cachedCasters_.reserve(scene.renderables.size());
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
        cachedCasters_.push_back(caster);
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

    // 2. Directional Cascaded Shadow Maps (frustum-culled per cascade)
    auto &shadowMap = ctx.shadowMap();
    shadowMap.updateCascades(view, scene.sunLight.direction);
    if (scene.sunLight.castShadows && scene.sunLight.intensity > 0.0f)
    {
        glEnable(GL_CULL_FACE);
        glFrontFace(GL_CCW);
        cullEnabled = true;
        frontFaceCW = false;

        const unsigned int cascades = shadowMap.getCascadeCount();
        const auto &cascadeMatrices = shadowMap.getCascadeMatrices();
        for (unsigned int cascade = 0; cascade < cascades; ++cascade)
        {
            Scene::Frustum cascadeFrustum{};
            cascadeFrustum.extractFromMatrix(cascadeMatrices[cascade]);

            shadowMap.beginCascade(cascade);
            for (const auto &caster : cachedCasters_)
            {
                if (!cascadeFrustum.testAABB(caster.worldBounds.min, caster.worldBounds.max))
                {
                    continue;
                }
                drawShadowCaster(caster, shadowMap.getDepthShader());
            }
        }
        resetRasterState();
        shadowMap.endPass();
    }

    // 3. Point Light Shadows (sphere + face frustum-culled + static slot caching)
    auto &pointShadowMap = ctx.pointShadowMap();
    const auto pointShadowIndices = ctx.pointShadowLightIndices();
    for (std::size_t slot = pointShadowIndices.size(); slot < KRAKEN_MAX_POINT_SHADOWS; ++slot)
    {
        cachedPointHashes_[slot] = 0;
    }

    for (std::size_t slot = 0; slot < pointShadowIndices.size(); ++slot)
    {
        const std::size_t lightIndex = pointShadowIndices[slot];
        if (lightIndex >= scene.pointLights.size())
        {
            cachedPointHashes_[slot] = 0;
            continue;
        }

        const PointLight &light = scene.pointLights[lightIndex];
        const glm::vec3 lightPos = light.position;
        const float farPlane = std::max(light.radius, 0.5f);

        intersectingIndices_.clear();
        std::uint64_t slotHash = kFnvOffsetBasis;
        slotHash = hashValue(slotHash, pointShadowMap.getResolution());
        slotHash = hashValue(slotHash, pointShadowMap.getAllocatedCubeCount());
        slotHash = hashValue(slotHash, pointShadowMap.getDepthCubeMapArray());
        slotHash = hashValue(slotHash, lightPos);
        slotHash = hashValue(slotHash, farPlane);

        for (std::size_t cIdx = 0; cIdx < cachedCasters_.size(); ++cIdx)
        {
            if (aabbIntersectsSphere(cachedCasters_[cIdx].worldBounds, lightPos, farPlane))
            {
                intersectingIndices_.push_back(cIdx);
                slotHash = hashValue(slotHash, cachedCasters_[cIdx].geometryHash);
            }
        }
        if (slotHash == 0)
        {
            slotHash = 1;
        }

        if (cachedPointHashes_[slot] == slotHash)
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

        pointShadowMap.beginPass(slot, lightPos, 0.1f, farPlane);
        for (int face = 0; face < 6; ++face)
        {
            Scene::Frustum faceFrustum{};
            faceFrustum.extractFromMatrix(faceProj * captureViews[face]);

            pointShadowMap.bindFace(face, captureViews[face]);
            for (const std::size_t cIdx : intersectingIndices_)
            {
                const auto &caster = cachedCasters_[cIdx];
                if (!faceFrustum.testAABB(caster.worldBounds.min, caster.worldBounds.max))
                {
                    continue;
                }
                drawShadowCaster(caster, pointShadowMap.getDepthShader());
            }
        }
        resetRasterState();
        pointShadowMap.endPass();
        cachedPointHashes_[slot] = slotHash;
    }

    // 4. Spot Light Shadows (frustum-culled + static slot caching)
    auto &spotShadowMap = ctx.spotShadowMap();
    const auto spotShadowIndices = ctx.spotShadowLightIndices();
    for (std::size_t slot = spotShadowIndices.size(); slot < KRAKEN_MAX_SPOT_SHADOWS; ++slot)
    {
        cachedSpotHashes_[slot] = 0;
    }

    for (std::size_t slot = 0; slot < spotShadowIndices.size(); ++slot)
    {
        const std::size_t lightIndex = spotShadowIndices[slot];
        if (lightIndex >= scene.spotLights.size())
        {
            cachedSpotHashes_[slot] = 0;
            continue;
        }

        const SpotLight &light = scene.spotLights[lightIndex];
        spotShadowMap.updateLightMatrix(slot, light);
        const glm::mat4 &lightMat = spotShadowMap.getLightMatrices()[slot];

        Scene::Frustum spotFrustum{};
        spotFrustum.extractFromMatrix(lightMat);

        intersectingIndices_.clear();
        std::uint64_t slotHash = kFnvOffsetBasis;
        slotHash = hashValue(slotHash, spotShadowMap.getResolution());
        slotHash = hashValue(slotHash, spotShadowMap.getAllocatedCount());
        slotHash = hashValue(slotHash, spotShadowMap.getDepthMap());
        slotHash = hashBytes(slotHash, &lightMat, sizeof(glm::mat4));

        for (std::size_t cIdx = 0; cIdx < cachedCasters_.size(); ++cIdx)
        {
            if (spotFrustum.testAABB(cachedCasters_[cIdx].worldBounds.min, cachedCasters_[cIdx].worldBounds.max))
            {
                intersectingIndices_.push_back(cIdx);
                slotHash = hashValue(slotHash, cachedCasters_[cIdx].geometryHash);
            }
        }
        if (slotHash == 0)
        {
            slotHash = 1;
        }

        if (cachedSpotHashes_[slot] == slotHash)
        {
            continue;
        }

        glEnable(GL_CULL_FACE);
        glFrontFace(GL_CCW);
        cullEnabled = true;
        frontFaceCW = false;

        spotShadowMap.beginPass(slot);
        for (const std::size_t cIdx : intersectingIndices_)
        {
            drawShadowCaster(cachedCasters_[cIdx], spotShadowMap.getDepthShader());
        }
        resetRasterState();
        spotShadowMap.endPass();
        cachedSpotHashes_[slot] = slotHash;
    }
}

void ShadowPass::shutdown()
{
    cachedCasters_.clear();
    intersectingIndices_.clear();
    cachedPointHashes_.fill(0);
    cachedSpotHashes_.fill(0);
}

// <<<< DepthPrepass >>>>

bool DepthPrepass::init(RenderContext &ctx)
{
    if (!prepassShader_.load(ctx.engineResourcePath("shaders/forward/depth_prepass.glsl")))
    {
        return false;
    }

    prepassShader_.use();
    prepassShader_.setInt("uTexture", 0);
    prepassShader_.setInt("uMetallicRoughnessTexture", 6);
    prepassShader_.setInt("uNormalMap", 7);
    return true;
}

void DepthPrepass::execute(RenderContext &ctx, const RenderScene &scene, const RenderView &view)
{
    ctx.bindPrepassFramebuffer();

    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_LESS);
    glDepthMask(GL_TRUE);
    glEnable(GL_CULL_FACE);
    glDisable(GL_BLEND);

    glClearColor(0.0f, 0.0f, 0.0f, 0.0f);
    glClearDepth(1.0);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

    prepassShader_.use();
    ctx.uploadSceneUniforms(scene, view);
    prepassShader_.setInt("uMsaaSamples", static_cast<int>(ctx.activeMsaaSamples()));
    ctx.resetMaterialBindCache();

    if (scene.queues)
    {
        for (const auto &item : scene.queues->opaque)
        {
            if (item.renderableIndex >= scene.renderables.size())
                continue;
            const auto &renderable = scene.renderables[item.renderableIndex];
            if (!renderable.model || item.meshIndex >= renderable.model->meshes.size())
                continue;

            if (item.doubleSided)
                glDisable(GL_CULL_FACE);
            else
                glEnable(GL_CULL_FACE);

            glFrontFace(item.mirrored ? GL_CW : GL_CCW);
            prepassShader_.setMat4("model", renderable.modelMatrix);
            prepassShader_.setMat4("uNormalMatrix", renderable.normalMatrix);
            prepassShader_.setFloat("uModelHandedness", item.mirrored ? -1.0f : 1.0f);

            auto &modelMesh = renderable.model->meshes[item.meshIndex];
            if (renderable.materialOverride)
            {
                ctx.bindPrepassMaterialAsset(prepassShader_, *renderable.materialOverride, scene.project);
            }
            else if (modelMesh.materialIndex >= 0 &&
                     modelMesh.materialIndex < static_cast<int>(renderable.model->materials.size()))
            {
                ctx.bindPrepassMaterial(prepassShader_,
                                        renderable.model->materials[static_cast<std::size_t>(modelMesh.materialIndex)],
                                        renderable.model->textures);
            }
            else
            {
                ctx.bindDefaultPrepassMaterial(prepassShader_);
            }
            modelMesh.draw();
        }
    }

    glEnable(GL_CULL_FACE);
    glFrontFace(GL_CCW);
    glActiveTexture(GL_TEXTURE0);
    ctx.resolvePrepassIfMsaa();
    ctx.setDepthPrepassCompleted(true);
}

void DepthPrepass::shutdown()
{
    prepassShader_.destroy();
}

// <<<< TileLightCullPass >>>>

bool TileLightCullPass::init(RenderContext &ctx)
{
    if (!cullShader_.loadCompute(ctx.engineResourcePath("shaders/forward/light_cull.comp")))
    {
        return false;
    }

    cullShader_.use();
    cullShader_.setInt("uDepthTexture", 0);
    return true;
}

void TileLightCullPass::execute(RenderContext &ctx, const RenderScene &scene, const RenderView &view)
{
    if (ctx.tileCountX() == 0 || ctx.tileCountY() == 0)
    {
        return;
    }

    ctx.uploadSceneUniforms(scene, view);

    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    cullShader_.use();
    cullShader_.setMat4("uInverseProjection", glm::inverse(view.projection));

    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, ctx.sceneFramebuffer().getDepthTexture());

    cullShader_.dispatch(ctx.tileCountX(), ctx.tileCountY(), 1);
    glMemoryBarrier(GL_SHADER_STORAGE_BARRIER_BIT);

    glBindTexture(GL_TEXTURE_2D, 0);
    ctx.setTileCullingCompleted(true);
}

void TileLightCullPass::shutdown()
{
    cullShader_.destroy();
}

// <<<< AmbientOcclusionPass >>>>

bool AmbientOcclusionPass::init(RenderContext &ctx)
{
    const std::string aoPath = ctx.engineResourcePath("shaders/ao/ao.comp");
    if (!ssaoShader_.loadCompute(aoPath, "#define PASS_SSAO") ||
        !blurShader_.loadCompute(aoPath, "#define PASS_BILATERAL_BLUR") ||
        !aoTemporalShader_.loadCompute(aoPath, "#define PASS_TEMPORAL"))
    {
        ssaoShader_.destroy();
        blurShader_.destroy();
        aoTemporalShader_.destroy();
        return false;
    }

    ssaoShader_.use();
    ssaoShader_.setInt("uDepthTexture", 0);
    ssaoShader_.setInt("uViewNormalTexture", 1);

    blurShader_.use();
    blurShader_.setInt("uInputAO", 0);
    blurShader_.setInt("uDepthTexture", 1);
    blurShader_.setInt("uViewNormalTexture", 2);

    aoTemporalShader_.use();
    aoTemporalShader_.setInt("uCurrentAO", 0);
    aoTemporalShader_.setInt("uHistoryAO", 1);
    aoTemporalShader_.setInt("uDepthTexture", 2);

    return true;
}

bool AmbientOcclusionPass::ensureAoTargets(unsigned int width, unsigned int height)
{
    if (width == 0 || height == 0)
    {
        return false;
    }
    if (aoRawTexture_ != 0 && aoBlurTempTexture_ != 0 && aoFinalTexture_ != 0 && aoHistoryTexture_ != 0 &&
        aoWidth_ == width && aoHeight_ == height)
    {
        return true;
    }

    destroyAoTargets();

    const auto createR8Tex = [width, height](GLint filter, bool borderWhite) {
        GLuint tex = 0;
        glGenTextures(1, &tex);
        glBindTexture(GL_TEXTURE_2D, tex);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_R8, static_cast<GLsizei>(width), static_cast<GLsizei>(height),
                     0, GL_RED, GL_UNSIGNED_BYTE, nullptr);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, filter);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, filter);
        if (borderWhite)
        {
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_BORDER);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_BORDER);
            const float border[4] = {1.0f, 1.0f, 1.0f, 1.0f};
            glTexParameterfv(GL_TEXTURE_2D, GL_TEXTURE_BORDER_COLOR, border);
        }
        else
        {
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        }
        glBindTexture(GL_TEXTURE_2D, 0);
        return tex;
    };

    const auto createRG16FTex = [width, height](GLint filter) {
        GLuint tex = 0;
        glGenTextures(1, &tex);
        glBindTexture(GL_TEXTURE_2D, tex);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RG16F, static_cast<GLsizei>(width), static_cast<GLsizei>(height),
                     0, GL_RG, GL_HALF_FLOAT, nullptr);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, filter);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, filter);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glBindTexture(GL_TEXTURE_2D, 0);
        return tex;
    };

    aoRawTexture_ = createR8Tex(GL_NEAREST, true);
    aoBlurTempTexture_ = createRG16FTex(GL_NEAREST);
    aoFinalTexture_ = createRG16FTex(GL_LINEAR);
    aoHistoryTexture_ = createRG16FTex(GL_LINEAR);
    if (aoRawTexture_ == 0 || aoBlurTempTexture_ == 0 || aoFinalTexture_ == 0 || aoHistoryTexture_ == 0)
    {
        destroyAoTargets();
        return false;
    }

    aoWidth_ = width;
    aoHeight_ = height;
    return true;
}

bool AmbientOcclusionPass::ensureCortaoResources(RenderContext &ctx)
{
    if (cortaoShadersLoaded_ && cortaoOccluderLutTex_ != 0 && cortaoParamsUBO_ != 0)
    {
        return true;
    }

    if (!cortaoShadersLoaded_)
    {
        const std::string prepassPath = ctx.engineResourcePath("shaders/ao/cortao/cortao_prepass.comp");
        const std::string mainPath = ctx.engineResourcePath("shaders/ao/cortao/cortao_main.comp");
        const std::string filterPath = ctx.engineResourcePath("shaders/ao/cortao/cortao_filter.comp");

        if (!cortaoPrepassShader_.loadCompute(prepassPath) ||
            !cortaoMainShaders_[0].loadCompute(mainPath, "#define CORTAO_SAMPLE_COUNT 6") ||
            !cortaoMainShaders_[1].loadCompute(mainPath, "#define CORTAO_SAMPLE_COUNT 12") ||
            !cortaoMainShaders_[2].loadCompute(mainPath, "#define CORTAO_SAMPLE_COUNT 16") ||
            !cortaoFilterShader_.loadCompute(filterPath))
        {
            cortaoPrepassShader_.destroy();
            for (auto &shader : cortaoMainShaders_)
                shader.destroy();
            cortaoFilterShader_.destroy();
            Log::Print("FAILED TO LOAD CORTAO COMPUTE SHADERS", "AmbientOcclusionPass", LogType::LOG_ERROR);
            return false;
        }

        cortaoPrepassShader_.use();
        cortaoPrepassShader_.setInt("uDepthBuffer", 0);
        cortaoPrepassShader_.setInt("uNormalBuffer", 1);

        for (auto &shader : cortaoMainShaders_)
        {
            shader.use();
            shader.setInt("uPackedDataBuffer", 0);
            shader.setInt("uNormalBuffer", 1);
            shader.setInt("uOccluderLUT", 2);
        }

        cortaoFilterShader_.use();
        cortaoFilterShader_.setInt("uPackedDataBuffer", 0);
        cortaoFilterShader_.setInt("uRawAO", 1);

        cortaoShadersLoaded_ = true;
    }

    if (cortaoOccluderLutTex_ == 0)
    {
        constexpr GLsizei lutW = 24;
        constexpr GLsizei lutH = 24;
        constexpr GLsizei lutD = 16;
        constexpr std::size_t expectedBytes = static_cast<std::size_t>(lutW * lutH * lutD) * sizeof(std::uint16_t);
        std::vector<std::uint16_t> lutData(static_cast<std::size_t>(lutW * lutH * lutD), 0u);

        const std::string lutPath = ctx.engineResourcePath("luts/cortao_24x24x16x16_r16u.bin");
        std::ifstream file(lutPath, std::ios::binary);
        bool loaded = false;
        if (file.is_open())
        {
            file.read(reinterpret_cast<char *>(lutData.data()), static_cast<std::streamsize>(expectedBytes));
            loaded = static_cast<std::size_t>(file.gcount()) == expectedBytes;
        }
        if (!loaded)
        {
            Log::Print("CORTAO OCCLUDER LUT MISSING OR INVALID: " + lutPath,
                       "AmbientOcclusionPass",
                       LogType::LOG_ERROR);
            return false;
        }

        glGenTextures(1, &cortaoOccluderLutTex_);
        glBindTexture(GL_TEXTURE_3D, cortaoOccluderLutTex_);
        glTexImage3D(GL_TEXTURE_3D, 0, GL_R16UI, lutW, lutH, lutD, 0, GL_RED_INTEGER, GL_UNSIGNED_SHORT, lutData.data());
        glTexParameteri(GL_TEXTURE_3D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_3D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_3D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_3D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_3D, GL_TEXTURE_WRAP_R, GL_CLAMP_TO_EDGE);
        glBindTexture(GL_TEXTURE_3D, 0);
    }

    if (cortaoParamsUBO_ == 0)
    {
        constexpr GLsizeiptr maxSize = static_cast<GLsizeiptr>(
            std::max({sizeof(CORTAO::CORTAOPrepassParameters),
                      sizeof(CORTAO::CORTAOMainPassParameters),
                      sizeof(CORTAO::CORTAOFilterPassParameters)}));
        glGenBuffers(1, &cortaoParamsUBO_);
        glBindBuffer(GL_UNIFORM_BUFFER, cortaoParamsUBO_);
        glBufferData(GL_UNIFORM_BUFFER, maxSize, nullptr, GL_DYNAMIC_DRAW);
        glBindBuffer(GL_UNIFORM_BUFFER, 0);
    }

    return true;
}

bool AmbientOcclusionPass::ensureCortaoTargets(unsigned int width, unsigned int height)
{
    if (width == 0 || height == 0)
    {
        return false;
    }
    if (cortaoPackedDataTex_ != 0 && cortaoPackedWidth_ == width && cortaoPackedHeight_ == height)
    {
        return true;
    }

    destroyCortaoTargets();

    unsigned int maxDim = std::max(width, height);
    unsigned int mips = 1;
    while (maxDim > 64 && mips < 8)
    {
        maxDim = std::max(maxDim >> 1u, 1u);
        ++mips;
    }
    mips = std::clamp(mips, 1u, 8u);

    glGenTextures(1, &cortaoPackedDataTex_);
    glBindTexture(GL_TEXTURE_2D, cortaoPackedDataTex_);
    glTexStorage2D(GL_TEXTURE_2D, static_cast<GLsizei>(mips), GL_R32UI,
                   static_cast<GLsizei>(width), static_cast<GLsizei>(height));
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST_MIPMAP_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_BORDER);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_BORDER);
    const GLuint zeroBorder[4] = {0u, 0u, 0u, 0u};
    glTexParameterIuiv(GL_TEXTURE_2D, GL_TEXTURE_BORDER_COLOR, zeroBorder);
    glBindTexture(GL_TEXTURE_2D, 0);

    cortaoPackedWidth_ = width;
    cortaoPackedHeight_ = height;
    cortaoMipCount_ = mips;
    return cortaoPackedDataTex_ != 0;
}

void AmbientOcclusionPass::execute(RenderContext &ctx, const RenderScene &scene, const RenderView &view)
{
    const auto &rendering = ctx.getConfig().rendering;
    if (rendering.ssaoQuality == Project::EffectQuality::Off ||
        !scene.environment.ssaoEnabled ||
        !ctx.depthPrepassCompleted() ||
        view.width == 0 || view.height == 0)
    {
        aoHistoryValid_ = false;
        ctx.setActiveAOTexture(0);
        return;
    }

    if (!ensureAoTargets(view.width, view.height))
    {
        ctx.setActiveAOTexture(0);
        return;
    }

    glBindFramebuffer(GL_FRAMEBUFFER, 0);

    const bool useCortao = (rendering.aoTechnique == Project::AmbientOcclusionTechnique::CORTAO) &&
                           ensureCortaoResources(ctx) &&
                           ensureCortaoTargets(view.width, view.height);

    if (useCortao)
    {
        CORTAO::CORTAOConfigurationParameters cfg{};
        cfg.width = view.width;
        cfg.height = view.height;
        cfg.mipCount = cortaoMipCount_;
        ++cortaoFrameIndex_;
        cfg.randomSeed = cortaoFrameIndex_ * 1664525u + 1013904223u;
        cfg.flipY = false;            // OpenGL bottom-left UV matches NDC -Y
        cfg.isPerspective = true;
        const glm::mat4 invProj = glm::inverse(view.projection);
        std::memcpy(cfg.projectionMatrix, &view.projection[0][0], sizeof(cfg.projectionMatrix));
        std::memcpy(cfg.inverseProjectionMatrix, &invProj[0][0], sizeof(cfg.inverseProjectionMatrix));
        cfg.nearPlane = view.nearPlane;
        cfg.farPlane = view.farPlane;
        cfg.maxRadius = std::max(scene.environment.ssaoRadius, 0.05f);

        // 1. CORTAO Prepass (8x8 workgroups) -> populates R32UI linear depth + normal mipmaps
        CORTAO::CORTAOPrepassParameters preParams{};
        CORTAO::populatePrepassParameters(cfg, &preParams);
        glBindBuffer(GL_UNIFORM_BUFFER, cortaoParamsUBO_);
        glBufferSubData(GL_UNIFORM_BUFFER, 0, static_cast<GLsizeiptr>(sizeof(preParams)), &preParams);
        glBindBufferBase(GL_UNIFORM_BUFFER, 7, cortaoParamsUBO_);

        cortaoPrepassShader_.use();
        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, ctx.sceneFramebuffer().getDepthTexture());
        glActiveTexture(GL_TEXTURE1);
        glBindTexture(GL_TEXTURE_2D, ctx.getViewNormalTexture());
        for (unsigned int mip = 0; mip < 8; ++mip)
        {
            const GLint bindMip = static_cast<GLint>(std::min(mip, cortaoMipCount_ - 1));
            glBindImageTexture(mip, cortaoPackedDataTex_, bindMip, GL_FALSE, 0, GL_WRITE_ONLY, GL_R32UI);
        }
        cortaoPrepassShader_.dispatch((view.width + 7u) / 8u, (view.height + 7u) / 8u, 1u);
        glMemoryBarrier(GL_SHADER_IMAGE_ACCESS_BARRIER_BIT | GL_TEXTURE_FETCH_BARRIER_BIT);

        // 2. CORTAO Main Pass (16x16 workgroups) -> traces 16 rays via 3D LUT into aoRawTexture_
        CORTAO::CORTAOMainPassParameters mainParams{};
        CORTAO::populateMainPassParameters(cfg, &mainParams);
        glBindBuffer(GL_UNIFORM_BUFFER, cortaoParamsUBO_);
        glBufferSubData(GL_UNIFORM_BUFFER, 0, static_cast<GLsizeiptr>(sizeof(mainParams)), &mainParams);

        const std::size_t qualIdx = std::clamp<std::size_t>(
            static_cast<std::size_t>(rendering.ssaoQuality) - 1u, 0u, 2u);
        Shader &mainShader = cortaoMainShaders_[qualIdx];
        mainShader.use();
        mainShader.setFloat("uAoIntensity", scene.environment.ssaoIntensity);

        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, cortaoPackedDataTex_);
        glActiveTexture(GL_TEXTURE1);
        glBindTexture(GL_TEXTURE_2D, ctx.getViewNormalTexture());
        glActiveTexture(GL_TEXTURE2);
        glBindTexture(GL_TEXTURE_3D, cortaoOccluderLutTex_);
        glBindImageTexture(0, aoRawTexture_, 0, GL_FALSE, 0, GL_WRITE_ONLY, GL_R8);

        mainShader.dispatch((view.width + 15u) / 16u, (view.height + 15u) / 16u, 1u);
        glMemoryBarrier(GL_SHADER_IMAGE_ACCESS_BARRIER_BIT | GL_TEXTURE_FETCH_BARRIER_BIT);

        // 3. CORTAO 13-tap Edge-Aware Filter Pass (8x8 threads, each covering 2x2 pixels = 16x16 tile)
        CORTAO::CORTAOFilterPassParameters filterParams{};
        CORTAO::populateFilterPassParameters(cfg, &filterParams);
        glBindBuffer(GL_UNIFORM_BUFFER, cortaoParamsUBO_);
        glBufferSubData(GL_UNIFORM_BUFFER, 0, static_cast<GLsizeiptr>(sizeof(filterParams)), &filterParams);
        glBindBuffer(GL_UNIFORM_BUFFER, 0);

        cortaoFilterShader_.use();
        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, cortaoPackedDataTex_);
        glActiveTexture(GL_TEXTURE1);
        glBindTexture(GL_TEXTURE_2D, aoRawTexture_);
        glBindImageTexture(0, aoBlurTempTexture_, 0, GL_FALSE, 0, GL_WRITE_ONLY, GL_RG16F);

        cortaoFilterShader_.dispatch((view.width + 15u) / 16u, (view.height + 15u) / 16u, 1u);
        glMemoryBarrier(GL_SHADER_IMAGE_ACCESS_BARRIER_BIT | GL_TEXTURE_FETCH_BARRIER_BIT);

        // 4. Temporal AO accumulation (ping-pong aoHistoryTexture_ <-> aoFinalTexture_)
        if (aoHistoryValid_)
        {
            std::swap(aoHistoryTexture_, aoFinalTexture_);
        }
        const GLuint temporalGroupsX = (view.width + 15u) / 16u;
        const GLuint temporalGroupsY = (view.height + 15u) / 16u;
        aoTemporalShader_.use();
        aoTemporalShader_.setMat4("uInvViewProjection", view.inverseViewProjection);
        aoTemporalShader_.setMat4("uPrevViewProjection", prevViewProjection_);
        aoTemporalShader_.setInt("uScreenWidth", static_cast<int>(view.width));
        aoTemporalShader_.setInt("uScreenHeight", static_cast<int>(view.height));
        aoTemporalShader_.setInt("uHistoryValid", aoHistoryValid_ ? 1 : 0);
        aoTemporalShader_.setFloat("uNearPlane", view.nearPlane);
        aoTemporalShader_.setFloat("uFarPlane", view.farPlane);
        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, aoBlurTempTexture_);
        glActiveTexture(GL_TEXTURE1);
        glBindTexture(GL_TEXTURE_2D, aoHistoryTexture_);
        glActiveTexture(GL_TEXTURE2);
        glBindTexture(GL_TEXTURE_2D, ctx.sceneFramebuffer().getDepthTexture());
        glBindImageTexture(0, aoFinalTexture_, 0, GL_FALSE, 0, GL_WRITE_ONLY, GL_RG16F);
        aoTemporalShader_.dispatch(temporalGroupsX, temporalGroupsY, 1u);
        glMemoryBarrier(GL_SHADER_IMAGE_ACCESS_BARRIER_BIT | GL_TEXTURE_FETCH_BARRIER_BIT);
        prevViewProjection_ = view.viewProjection;
        aoHistoryValid_ = true;

        glActiveTexture(GL_TEXTURE2);
        glBindTexture(GL_TEXTURE_2D, 0);
        glBindTexture(GL_TEXTURE_3D, 0);
        glActiveTexture(GL_TEXTURE1);
        glBindTexture(GL_TEXTURE_2D, 0);
        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, 0);
    }
    else
    {
        aoHistoryValid_ = false;
        // Regular SSAO + Separable Bilateral Blur
        const int sampleCount = (rendering.ssaoQuality == Project::EffectQuality::Low)    ? 16
                              : (rendering.ssaoQuality == Project::EffectQuality::High)   ? 64
                                                                                           : 32;
        const GLuint groupsX = (view.width + 15u) / 16u;
        const GLuint groupsY = (view.height + 15u) / 16u;

        // 1. SSAO hemisphere pass
        ssaoShader_.use();
        ssaoShader_.setMat4("uProjection", view.projection);
        ssaoShader_.setMat4("uInverseProjection", glm::inverse(view.projection));
        ssaoShader_.setInt("uScreenWidth", static_cast<int>(view.width));
        ssaoShader_.setInt("uScreenHeight", static_cast<int>(view.height));
        ssaoShader_.setInt("uSampleCount", sampleCount);
        ssaoShader_.setFloat("uRadius", scene.environment.ssaoRadius);
        ssaoShader_.setFloat("uBias", scene.environment.ssaoBias);
        ssaoShader_.setFloat("uIntensity", scene.environment.ssaoIntensity);

        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, ctx.sceneFramebuffer().getDepthTexture());
        glActiveTexture(GL_TEXTURE1);
        glBindTexture(GL_TEXTURE_2D, ctx.getViewNormalTexture());
        glBindImageTexture(0, aoRawTexture_, 0, GL_FALSE, 0, GL_WRITE_ONLY, GL_R8);

        ssaoShader_.dispatch(groupsX, groupsY, 1u);
        glMemoryBarrier(GL_SHADER_IMAGE_ACCESS_BARRIER_BIT | GL_TEXTURE_FETCH_BARRIER_BIT);

        // 2. Separable Bilateral Blur (Horizontal -> Vertical)
        blurShader_.use();
        blurShader_.setInt("uScreenWidth", static_cast<int>(view.width));
        blurShader_.setInt("uScreenHeight", static_cast<int>(view.height));
        blurShader_.setFloat("uNearPlane", view.nearPlane);
        blurShader_.setFloat("uFarPlane", view.farPlane);

        glActiveTexture(GL_TEXTURE1);
        glBindTexture(GL_TEXTURE_2D, ctx.sceneFramebuffer().getDepthTexture());
        glActiveTexture(GL_TEXTURE2);
        glBindTexture(GL_TEXTURE_2D, ctx.getViewNormalTexture());

        // Horizontal: aoRawTexture_ -> aoBlurTempTexture_
        glUniform2i(glGetUniformLocation(blurShader_.getId(), "uDirection"), 1, 0);
        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, aoRawTexture_);
        glBindImageTexture(0, aoBlurTempTexture_, 0, GL_FALSE, 0, GL_WRITE_ONLY, GL_RG16F);
        blurShader_.dispatch(groupsX, groupsY, 1u);
        glMemoryBarrier(GL_SHADER_IMAGE_ACCESS_BARRIER_BIT | GL_TEXTURE_FETCH_BARRIER_BIT);

        // Vertical: aoBlurTempTexture_ -> aoFinalTexture_
        glUniform2i(glGetUniformLocation(blurShader_.getId(), "uDirection"), 0, 1);
        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, aoBlurTempTexture_);
        glBindImageTexture(0, aoFinalTexture_, 0, GL_FALSE, 0, GL_WRITE_ONLY, GL_RG16F);
        blurShader_.dispatch(groupsX, groupsY, 1u);
        glMemoryBarrier(GL_SHADER_IMAGE_ACCESS_BARRIER_BIT | GL_TEXTURE_FETCH_BARRIER_BIT);

        glActiveTexture(GL_TEXTURE2);
        glBindTexture(GL_TEXTURE_2D, 0);
        glActiveTexture(GL_TEXTURE1);
        glBindTexture(GL_TEXTURE_2D, 0);
        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, 0);
    }

    ctx.setActiveAOTexture(aoFinalTexture_);
}

void AmbientOcclusionPass::destroyAoTargets()
{
    if (aoRawTexture_ != 0)
    {
        glDeleteTextures(1, &aoRawTexture_);
        aoRawTexture_ = 0;
    }
    if (aoBlurTempTexture_ != 0)
    {
        glDeleteTextures(1, &aoBlurTempTexture_);
        aoBlurTempTexture_ = 0;
    }
    if (aoFinalTexture_ != 0)
    {
        glDeleteTextures(1, &aoFinalTexture_);
        aoFinalTexture_ = 0;
    }
    if (aoHistoryTexture_ != 0)
    {
        glDeleteTextures(1, &aoHistoryTexture_);
        aoHistoryTexture_ = 0;
    }
    aoHistoryValid_ = false;
    aoWidth_ = 0;
    aoHeight_ = 0;
}

void AmbientOcclusionPass::destroyCortaoTargets()
{
    if (cortaoPackedDataTex_ != 0)
    {
        glDeleteTextures(1, &cortaoPackedDataTex_);
        cortaoPackedDataTex_ = 0;
    }
    cortaoPackedWidth_ = 0;
    cortaoPackedHeight_ = 0;
    cortaoMipCount_ = 0;
}

void AmbientOcclusionPass::shutdown()
{
    ssaoShader_.destroy();
    blurShader_.destroy();
    aoTemporalShader_.destroy();
    aoHistoryValid_ = false;
    cortaoFrameIndex_ = 0;
    cortaoPrepassShader_.destroy();
    for (auto &shader : cortaoMainShaders_)
    {
        shader.destroy();
    }
    cortaoFilterShader_.destroy();
    cortaoShadersLoaded_ = false;

    destroyAoTargets();
    destroyCortaoTargets();

    if (cortaoOccluderLutTex_ != 0)
    {
        glDeleteTextures(1, &cortaoOccluderLutTex_);
        cortaoOccluderLutTex_ = 0;
    }
    if (cortaoParamsUBO_ != 0)
    {
        glDeleteBuffers(1, &cortaoParamsUBO_);
        cortaoParamsUBO_ = 0;
    }
}

// <<<< SsrPass >>>>

bool SsrPass::init(RenderContext &ctx)
{
    const std::string ssrPath = ctx.engineResourcePath("shaders/post/ssr.comp");
    if (!traceShader_.loadCompute(ssrPath, "#define PASS_TRACE") ||
        !resolveShader_.loadCompute(ssrPath, "#define PASS_RESOLVE"))
    {
        shutdown();
        return false;
    }

    traceShader_.use();
    traceShader_.setInt("uFullDepth", 0);
    traceShader_.setInt("uViewNormalRoughness", 1);
    traceShader_.setInt("uPrevHdrColor", 2);

    resolveShader_.use();
    resolveShader_.setInt("uSsrRaw", 0);
    resolveShader_.setInt("uSsrHistory", 1);
    resolveShader_.setInt("uFullDepth", 2);
    resolveShader_.setInt("uViewNormalRoughness", 3);
    resolveShader_.setInt("uSsrMeta", 4);
    resolveShader_.setInt("uSsrPrevMeta", 5);
    return true;
}

bool SsrPass::ensureTargets(unsigned int fullWidth, unsigned int fullHeight)
{
    const unsigned int halfW = std::max(1u, fullWidth / 2u);
    const unsigned int halfH = std::max(1u, fullHeight / 2u);
    if (ssrRawTexture_ != 0 && halfWidth_ == halfW && halfHeight_ == halfH)
    {
        return true;
    }

    destroyTargets();

    const auto makeHalfTex = [&](GLuint &tex, GLenum internalFormat, GLint filter) {
        glGenTextures(1, &tex);
        glBindTexture(GL_TEXTURE_2D, tex);
        glTexStorage2D(GL_TEXTURE_2D, 1, internalFormat, static_cast<GLsizei>(halfW), static_cast<GLsizei>(halfH));
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, filter);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, filter);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    };

    makeHalfTex(ssrRawTexture_, GL_RGBA16F, GL_LINEAR);
    makeHalfTex(ssrFinalTexture_, GL_RGBA16F, GL_LINEAR);
    makeHalfTex(ssrHistoryTexture_, GL_RGBA16F, GL_LINEAR);
    makeHalfTex(ssrMetaTexture_, GL_RG16F, GL_NEAREST);
    makeHalfTex(ssrPrevMetaTexture_, GL_RG16F, GL_NEAREST);
    glBindTexture(GL_TEXTURE_2D, 0);

    halfWidth_ = halfW;
    halfHeight_ = halfH;
    temporalValid_ = false;
    return ssrRawTexture_ != 0 && ssrFinalTexture_ != 0 && ssrHistoryTexture_ != 0 &&
           ssrMetaTexture_ != 0 && ssrPrevMetaTexture_ != 0;
}

void SsrPass::destroyTargets()
{
    const auto delTex = [](GLuint &tex) {
        if (tex != 0)
        {
            glDeleteTextures(1, &tex);
            tex = 0;
        }
    };
    delTex(ssrRawTexture_);
    delTex(ssrMetaTexture_);
    delTex(ssrPrevMetaTexture_);
    delTex(ssrFinalTexture_);
    delTex(ssrHistoryTexture_);
    halfWidth_ = 0;
    halfHeight_ = 0;
    temporalValid_ = false;
}

void SsrPass::execute(RenderContext &ctx, const RenderScene &scene, const RenderView &view)
{
    const auto quality = ctx.getConfig().rendering.ssrQuality;
    if (quality == Project::EffectQuality::Off ||
        !scene.environment.ssrEnabled ||
        !ctx.depthPrepassCompleted() ||
        !ctx.isSceneColorHistoryValid() ||
        view.width < 2 || view.height < 2)
    {
        temporalValid_ = false;
        ctx.setActiveSsrTexture(0);
        return;
    }

    if (!ensureTargets(view.width, view.height))
    {
        ctx.setActiveSsrTexture(0);
        return;
    }

    glBindFramebuffer(GL_FRAMEBUFFER, 0);

    const int maxSteps = (quality == Project::EffectQuality::Low)    ? 32
                       : (quality == Project::EffectQuality::High)   ? 96
                                                                     : 64;
    const float maxRoughness = (quality == Project::EffectQuality::Low)  ? 0.55f
                             : (quality == Project::EffectQuality::High) ? 0.85f
                                                                         : 0.70f;
    const bool enableSpatial = quality != Project::EffectQuality::Low;

    if (temporalValid_)
    {
        std::swap(ssrPrevMetaTexture_, ssrMetaTexture_);
        std::swap(ssrHistoryTexture_, ssrFinalTexture_);
    }

    const glm::mat4 invProj = glm::inverse(view.projection);
    const glm::mat4 invView = glm::inverse(view.view);
    const GLuint groupsX = (halfWidth_ + 7u) / 8u;
    const GLuint groupsY = (halfHeight_ + 7u) / 8u;

    // 1. Half-Res Perspective-Correct DDA Trace
    ++frameIndex_;
    traceShader_.use();
    traceShader_.setMat4("uProjection", view.projection);
    traceShader_.setMat4("uInvProjection", invProj);
    traceShader_.setMat4("uInvView", invView);
    traceShader_.setMat4("uPrevViewProjection", ctx.getPrevViewProjection());
    traceShader_.setInt("uHalfWidth", static_cast<int>(halfWidth_));
    traceShader_.setInt("uHalfHeight", static_cast<int>(halfHeight_));
    traceShader_.setInt("uFullWidth", static_cast<int>(view.width));
    traceShader_.setInt("uFullHeight", static_cast<int>(view.height));
    traceShader_.setInt("uPrevColorMaxMip",
                        static_cast<int>(ctx.getSceneColorHistoryMipCount() > 0 ? ctx.getSceneColorHistoryMipCount() - 1u : 0u));
    traceShader_.setInt("uMaxSteps", maxSteps);
    traceShader_.setInt("uFrameIndex", static_cast<int>(frameIndex_));
    traceShader_.setFloat("uNearPlane", view.nearPlane);
    traceShader_.setFloat("uFarPlane", view.farPlane);
    traceShader_.setFloat("uMaxDistance", std::max(scene.environment.ssrMaxDistance, 1.0f));
    traceShader_.setFloat("uThickness", std::max(scene.environment.ssrThickness, 0.01f));
    traceShader_.setFloat("uFadeIn", std::clamp(scene.environment.ssrFadeIn, 0.0f, 1.0f));
    traceShader_.setFloat("uMaxRoughness", maxRoughness);

    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, ctx.sceneFramebuffer().getDepthTexture());
    glActiveTexture(GL_TEXTURE1);
    glBindTexture(GL_TEXTURE_2D, ctx.getViewNormalTexture());
    glActiveTexture(GL_TEXTURE2);
    glBindTexture(GL_TEXTURE_2D, ctx.getSceneColorHistoryTexture());
    glBindImageTexture(0, ssrRawTexture_, 0, GL_FALSE, 0, GL_WRITE_ONLY, GL_RGBA16F);
    glBindImageTexture(1, ssrMetaTexture_, 0, GL_FALSE, 0, GL_WRITE_ONLY, GL_RG16F);

    traceShader_.dispatch(groupsX, groupsY, 1u);
    glMemoryBarrier(GL_SHADER_IMAGE_ACCESS_BARRIER_BIT | GL_TEXTURE_FETCH_BARRIER_BIT);

    // 2. Half-Res Bilateral Spatial + Virtual-Hit Depth-Validated Temporal Resolve
    resolveShader_.use();
    resolveShader_.setMat4("uInvProjection", invProj);
    resolveShader_.setMat4("uInvView", invView);
    resolveShader_.setMat4("uPrevViewProjection", ctx.getPrevViewProjection());
    resolveShader_.setInt("uHalfWidth", static_cast<int>(halfWidth_));
    resolveShader_.setInt("uHalfHeight", static_cast<int>(halfHeight_));
    resolveShader_.setInt("uFullWidth", static_cast<int>(view.width));
    resolveShader_.setInt("uFullHeight", static_cast<int>(view.height));
    resolveShader_.setInt("uHistoryValid", temporalValid_ ? 1 : 0);
    resolveShader_.setInt("uEnableSpatial", enableSpatial ? 1 : 0);
    resolveShader_.setFloat("uNearPlane", view.nearPlane);
    resolveShader_.setFloat("uFarPlane", view.farPlane);
    resolveShader_.setFloat("uMaxRoughness", maxRoughness);

    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, ssrRawTexture_);
    glActiveTexture(GL_TEXTURE1);
    glBindTexture(GL_TEXTURE_2D, ssrHistoryTexture_);
    glActiveTexture(GL_TEXTURE2);
    glBindTexture(GL_TEXTURE_2D, ctx.sceneFramebuffer().getDepthTexture());
    glActiveTexture(GL_TEXTURE3);
    glBindTexture(GL_TEXTURE_2D, ctx.getViewNormalTexture());
    glActiveTexture(GL_TEXTURE4);
    glBindTexture(GL_TEXTURE_2D, ssrMetaTexture_);
    glActiveTexture(GL_TEXTURE5);
    glBindTexture(GL_TEXTURE_2D, ssrPrevMetaTexture_);
    glBindImageTexture(0, ssrFinalTexture_, 0, GL_FALSE, 0, GL_WRITE_ONLY, GL_RGBA16F);

    resolveShader_.dispatch(groupsX, groupsY, 1u);
    glMemoryBarrier(GL_SHADER_IMAGE_ACCESS_BARRIER_BIT | GL_TEXTURE_FETCH_BARRIER_BIT);
    temporalValid_ = true;

    glBindImageTexture(1, 0, 0, GL_FALSE, 0, GL_READ_ONLY, GL_RG16F);
    glBindImageTexture(0, 0, 0, GL_FALSE, 0, GL_READ_ONLY, GL_RGBA16F);
    for (int unit = 5; unit >= 0; --unit)
    {
        glActiveTexture(GL_TEXTURE0 + unit);
        glBindTexture(GL_TEXTURE_2D, 0);
    }

    ctx.setActiveSsrTexture(ssrFinalTexture_);
}

void SsrPass::shutdown()
{
    traceShader_.destroy();
    resolveShader_.destroy();
    destroyTargets();
    frameIndex_ = 0;
}

// <<<< ForwardGeometryPass >>>>

namespace
{
void configurePbrSamplers(Shader &shader)
{
    shader.use();
    shader.setInt("uTexture", 0);
    shader.setInt("uShadowMap", 1);
    shader.setInt("uPointShadowMaps", 2);
    shader.setInt("uSpotShadowMaps", 3);
    shader.setInt("uAOTexture", 4);
    shader.setInt("uSSRTexture", 5);
    shader.setInt("uMetallicRoughnessTexture", 6);
    shader.setInt("uNormalMap", 7);
    shader.setInt("uBRDFLUT", 8);
    shader.setInt("uIrradianceMap", 9);
    shader.setInt("uPrefilterMap", 10);
    shader.setInt("uLTCMat", 11);
    shader.setInt("uLTCMag", 12);
    shader.setInt("uEmissiveMap", 13);
}

void drawForwardQueue(RenderContext &ctx,
                      Shader &shader,
                      const RenderScene &scene,
                      const std::vector<RenderDrawItem> &queue)
{
    for (const auto &item : queue)
    {
        if (item.renderableIndex >= scene.renderables.size())
            continue;
        const auto &renderable = scene.renderables[item.renderableIndex];
        if (!renderable.model || item.meshIndex >= renderable.model->meshes.size())
            continue;

        if (item.doubleSided)
            glDisable(GL_CULL_FACE);
        else
            glEnable(GL_CULL_FACE);

        glFrontFace(item.mirrored ? GL_CW : GL_CCW);
        shader.setMat4("model", renderable.modelMatrix);
        shader.setMat4("uNormalMatrix", renderable.normalMatrix);
        shader.setFloat("uModelHandedness", item.mirrored ? -1.0f : 1.0f);

        auto &modelMesh = renderable.model->meshes[item.meshIndex];
        if (renderable.materialOverride)
        {
            ctx.bindMaterialAsset(shader, *renderable.materialOverride, scene.project);
        }
        else if (modelMesh.materialIndex >= 0 &&
                 modelMesh.materialIndex < static_cast<int>(renderable.model->materials.size()))
        {
            ctx.bindMaterial(shader,
                             renderable.model->materials[static_cast<std::size_t>(modelMesh.materialIndex)],
                             renderable.model->textures);
        }
        else
        {
            ctx.bindDefaultMaterial(shader);
        }
        modelMesh.draw();
    }
}
} // namespace

bool ForwardGeometryPass::init(RenderContext &ctx)
{
    if (!basicShader_.load(ctx.engineResourcePath("shaders/forward/kraken_forward.glsl")))
    {
        return false;
    }

    configurePbrSamplers(basicShader_);
    return true;
}

void ForwardGeometryPass::execute(RenderContext &ctx, const RenderScene &scene, const RenderView &view)
{
    ctx.bindSceneRenderTarget();

    const bool usePrepass = ctx.depthPrepassCompleted();
    const bool msaa = ctx.activeMsaaSamples() > 1;
    glClearColor(view.clearColor.r, view.clearColor.g, view.clearColor.b, view.clearColor.a);
    if (usePrepass)
    {
        glClear(GL_COLOR_BUFFER_BIT);
        glEnable(GL_DEPTH_TEST);
        glDepthFunc(GL_EQUAL);
        glDepthMask(GL_FALSE);
    }
    else
    {
        glEnable(GL_DEPTH_TEST);
        glDepthFunc(GL_LESS);
        glDepthMask(GL_TRUE);
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    }

    basicShader_.use();
    ctx.uploadSceneUniforms(scene, view);
    basicShader_.setInt("uSkipAlphaMaskTest", (usePrepass && msaa) ? 1 : 0);
    basicShader_.setInt("uUseTiledLighting", ctx.tileCullingCompleted() ? 1 : 0);
    ctx.bindPbrGlobalTextures();
    ctx.resetMaterialBindCache();

    glDisable(GL_BLEND);

    if (scene.queues)
    {
        drawForwardQueue(ctx, basicShader_, scene, scene.queues->opaque);
    }

    glEnable(GL_CULL_FACE);
    glFrontFace(GL_CCW);
    glDepthFunc(GL_LESS);
    glDepthMask(GL_TRUE);
}

void ForwardGeometryPass::shutdown()
{
    basicShader_.destroy();
}

// <<<< SkyboxPass >>>>

bool SkyboxPass::init(RenderContext &)
{
    return true;
}

void SkyboxPass::execute(RenderContext &ctx, const RenderScene &scene, const RenderView &view)
{
    if (scene.environment.backgroundMode != BackgroundMode::Sky)
    {
        return;
    }
    ctx.skybox().draw(view.view,
                      view.projection,
                      glm::radians(scene.environment.skyRotationDegrees),
                      std::max(scene.environment.backgroundEnergy, 0.0f));
}

void SkyboxPass::shutdown()
{
}

// <<<< ForwardTransparentPass >>>>

bool ForwardTransparentPass::init(RenderContext &ctx)
{
    if (!transparentShader_.load(ctx.engineResourcePath("shaders/forward/kraken_forward.glsl")))
    {
        return false;
    }

    configurePbrSamplers(transparentShader_);
    return true;
}

void ForwardTransparentPass::execute(RenderContext &ctx, const RenderScene &scene, const RenderView &view)
{
    if (!scene.queues || scene.queues->transparent.empty())
    {
        return;
    }

    ctx.bindSceneRenderTarget();

    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_LESS);
    glDepthMask(GL_FALSE);
    glEnable(GL_BLEND);
    glBlendEquation(GL_FUNC_ADD);
    glBlendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ONE, GL_ONE_MINUS_SRC_ALPHA);

    transparentShader_.use();
    ctx.uploadSceneUniforms(scene, view);
    transparentShader_.setInt("uSkipAlphaMaskTest", 0);
    transparentShader_.setInt("uUseTiledLighting", 0);
    ctx.bindPbrGlobalTextures();
    ctx.resetMaterialBindCache();

    drawForwardQueue(ctx, transparentShader_, scene, scene.queues->transparent);

    glDisable(GL_BLEND);
    glEnable(GL_CULL_FACE);
    glFrontFace(GL_CCW);
    glDepthFunc(GL_LESS);
    glDepthMask(GL_TRUE);
}

void ForwardTransparentPass::shutdown()
{
    transparentShader_.destroy();
}

// <<<< ViewmodelPass >>>>

bool ViewmodelPass::init(RenderContext &ctx)
{
    if (!viewmodelShader_.load(ctx.engineResourcePath("shaders/forward/kraken_forward.glsl")))
    {
        return false;
    }

    configurePbrSamplers(viewmodelShader_);
    return true;
}

void ViewmodelPass::execute(RenderContext &ctx, const RenderScene &scene, const RenderView &view)
{
    if (!view.viewmodelPassActive || !scene.queues || view.width == 0 || view.height == 0)
    {
        return;
    }

    const auto &vmOpaque = scene.queues->viewmodelOpaque;
    const auto &vmTransparent = scene.queues->viewmodelTransparent;
    if (vmOpaque.empty() && vmTransparent.empty())
    {
        return;
    }

    ctx.bindSceneRenderTarget();

    // Clear depth only so viewmodels always draw in front of world geometry while depth-testing against themselves.
    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_LESS);
    glDepthMask(GL_TRUE);
    glClear(GL_DEPTH_BUFFER_BIT);

    viewmodelShader_.use();
    ctx.uploadSceneUniforms(scene, view);
    viewmodelShader_.setInt("uSkipAlphaMaskTest", 0);
    viewmodelShader_.setInt("uUseTiledLighting", 0);
    ctx.bindPbrGlobalTextures();

    // Avoid bleeding world screen-space AO/SSR onto foreground viewmodel geometry.
    glActiveTexture(GL_TEXTURE4);
    glBindTexture(GL_TEXTURE_2D, ctx.getDefaultWhiteTexture());
    glActiveTexture(GL_TEXTURE5);
    glBindTexture(GL_TEXTURE_2D, ctx.getDefaultTransparentBlackTexture());
    glActiveTexture(GL_TEXTURE0);
    ctx.resetMaterialBindCache();

    const float aspect = static_cast<float>(view.width) / static_cast<float>(view.height);
    float currentFov = -1.0f;
    float currentNear = -1.0f;

    const auto drawQueue = [&](const std::vector<RenderDrawItem> &queue) {
        for (const auto &item : queue)
        {
            if (item.renderableIndex >= scene.renderables.size())
                continue;
            const auto &renderable = scene.renderables[item.renderableIndex];
            if (!renderable.model || item.meshIndex >= renderable.model->meshes.size())
                continue;

            const float fov = std::clamp(renderable.viewmodelFov, 10.0f, 150.0f);
            const float maxNear = std::max(0.01f, view.farPlane * 0.5f);
            const float nearP = std::clamp(renderable.viewmodelNearPlane, 0.001f, maxNear);
            if (fov != currentFov || nearP != currentNear)
            {
                const float farP = std::max(view.farPlane, nearP + 1.0f);
                const glm::mat4 vmProj = glm::perspective(glm::radians(fov), aspect, nearP, farP);
                ctx.overrideSceneProjection(vmProj);
                currentFov = fov;
                currentNear = nearP;
            }

            if (item.doubleSided)
                glDisable(GL_CULL_FACE);
            else
                glEnable(GL_CULL_FACE);

            glFrontFace(item.mirrored ? GL_CW : GL_CCW);
            viewmodelShader_.setMat4("model", renderable.modelMatrix);
            viewmodelShader_.setMat4("uNormalMatrix", renderable.normalMatrix);
            viewmodelShader_.setFloat("uModelHandedness", item.mirrored ? -1.0f : 1.0f);

            auto &modelMesh = renderable.model->meshes[item.meshIndex];
            if (renderable.materialOverride)
            {
                ctx.bindMaterialAsset(viewmodelShader_, *renderable.materialOverride, scene.project);
            }
            else if (modelMesh.materialIndex >= 0 &&
                     modelMesh.materialIndex < static_cast<int>(renderable.model->materials.size()))
            {
                ctx.bindMaterial(viewmodelShader_,
                                 renderable.model->materials[static_cast<std::size_t>(modelMesh.materialIndex)],
                                 renderable.model->textures);
            }
            else
            {
                ctx.bindDefaultMaterial(viewmodelShader_);
            }
            modelMesh.draw();
        }
    };

    if (!vmOpaque.empty())
    {
        glDisable(GL_BLEND);
        glDepthMask(GL_TRUE);
        drawQueue(vmOpaque);
    }

    if (!vmTransparent.empty())
    {
        glDepthMask(GL_FALSE);
        glEnable(GL_BLEND);
        glBlendEquation(GL_FUNC_ADD);
        glBlendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
        drawQueue(vmTransparent);
    }

    ctx.overrideSceneProjection(view.projection);
    glDisable(GL_BLEND);
    glEnable(GL_CULL_FACE);
    glFrontFace(GL_CCW);
    glDepthFunc(GL_LESS);
    glDepthMask(GL_TRUE);
}

void ViewmodelPass::shutdown()
{
    viewmodelShader_.destroy();
}

// <<<< BloomPass >>>>

bool BloomPass::init(RenderContext &ctx)
{
    const std::string bloomPath = ctx.engineResourcePath("shaders/post/bloom.comp");
    if (!downsampleShader_.loadCompute(bloomPath, "#define PASS_DOWNSAMPLE"))
    {
        return false;
    }
    if (!upsampleShader_.loadCompute(bloomPath, "#define PASS_UPSAMPLE"))
    {
        return false;
    }
    return true;
}

bool BloomPass::ensureMips(unsigned int width, unsigned int height)
{
    if (width < 2 || height < 2)
    {
        return false;
    }
    if (sourceWidth_ == width && sourceHeight_ == height && !mips_.empty())
    {
        return true;
    }

    destroyMips();
    sourceWidth_ = width;
    sourceHeight_ = height;

    constexpr unsigned int kMaxBloomMips = 6;
    unsigned int mipW = std::max(1u, width / 2u);
    unsigned int mipH = std::max(1u, height / 2u);

    for (unsigned int i = 0; i < kMaxBloomMips && (mipW >= 2u && mipH >= 2u); ++i)
    {
        GLuint tex = 0;
        glGenTextures(1, &tex);
        glBindTexture(GL_TEXTURE_2D, tex);
        glTexStorage2D(GL_TEXTURE_2D, 1, GL_RGBA16F, static_cast<GLsizei>(mipW), static_cast<GLsizei>(mipH));
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        mips_.push_back({tex, mipW, mipH});

        mipW = std::max(1u, mipW / 2u);
        mipH = std::max(1u, mipH / 2u);
    }
    glBindTexture(GL_TEXTURE_2D, 0);
    return !mips_.empty();
}

void BloomPass::destroyMips()
{
    for (const BloomMip &mip : mips_)
    {
        if (mip.texture != 0)
        {
            glDeleteTextures(1, &mip.texture);
        }
    }
    mips_.clear();
    sourceWidth_ = 0;
    sourceHeight_ = 0;
}

void BloomPass::execute(RenderContext &ctx, const RenderScene &scene, const RenderView &view)
{
    ctx.resolveSceneColorIfMsaa();

    const auto &env = scene.environment;
    if (!env.glowEnabled || env.glowIntensity <= 0.0f || view.width < 2 || view.height < 2)
    {
        ctx.setActiveBloomTexture(0);
        return;
    }

    if (!ensureMips(view.width, view.height))
    {
        ctx.setActiveBloomTexture(0);
        return;
    }

    const GLuint hdrTex = ctx.sceneFramebuffer().getColorTexture();
    if (hdrTex == 0)
    {
        ctx.setActiveBloomTexture(0);
        return;
    }

    downsampleShader_.use();
    downsampleShader_.setInt("uSrcTex", 0);
    downsampleShader_.setFloat("uThreshold", std::max(env.glowThreshold, 0.0f));
    downsampleShader_.setFloat("uSoftKnee", std::clamp(env.glowSoftKnee, 0.0f, 1.0f));

    GLuint srcTex = hdrTex;
    unsigned int srcW = view.width;
    unsigned int srcH = view.height;

    for (std::size_t i = 0; i < mips_.size(); ++i)
    {
        const BloomMip &dst = mips_[i];
        downsampleShader_.setInt("uMipLevel", static_cast<int>(i));
        downsampleShader_.setVec2("uDstSize", glm::vec2(static_cast<float>(dst.width), static_cast<float>(dst.height)));
        downsampleShader_.setVec2("uSrcTexelSize",
                                  glm::vec2(1.0f / static_cast<float>(srcW), 1.0f / static_cast<float>(srcH)));

        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, srcTex);
        glBindImageTexture(0, dst.texture, 0, GL_FALSE, 0, GL_WRITE_ONLY, GL_RGBA16F);

        const GLuint groupsX = (dst.width + 7u) / 8u;
        const GLuint groupsY = (dst.height + 7u) / 8u;
        downsampleShader_.dispatch(groupsX, groupsY, 1);
        glMemoryBarrier(GL_SHADER_IMAGE_ACCESS_BARRIER_BIT | GL_TEXTURE_FETCH_BARRIER_BIT);

        srcTex = dst.texture;
        srcW = dst.width;
        srcH = dst.height;
    }

    upsampleShader_.use();
    upsampleShader_.setInt("uSrcTex", 0);
    upsampleShader_.setFloat("uFilterRadius", 1.0f);

    for (std::size_t i = mips_.size() - 1; i > 0; --i)
    {
        const BloomMip &src = mips_[i];
        const BloomMip &dst = mips_[i - 1];

        upsampleShader_.setVec2("uDstSize", glm::vec2(static_cast<float>(dst.width), static_cast<float>(dst.height)));
        upsampleShader_.setVec2("uSrcTexelSize",
                                glm::vec2(1.0f / static_cast<float>(src.width), 1.0f / static_cast<float>(src.height)));

        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, src.texture);
        glBindImageTexture(0, dst.texture, 0, GL_FALSE, 0, GL_READ_WRITE, GL_RGBA16F);

        const GLuint groupsX = (dst.width + 7u) / 8u;
        const GLuint groupsY = (dst.height + 7u) / 8u;
        upsampleShader_.dispatch(groupsX, groupsY, 1);
        glMemoryBarrier(GL_SHADER_IMAGE_ACCESS_BARRIER_BIT | GL_TEXTURE_FETCH_BARRIER_BIT);
    }

    glBindImageTexture(0, 0, 0, GL_FALSE, 0, GL_READ_ONLY, GL_RGBA16F);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, 0);

    ctx.setActiveBloomTexture(mips_[0].texture);
}

void BloomPass::shutdown()
{
    destroyMips();
    downsampleShader_.destroy();
    upsampleShader_.destroy();
}

// <<<< PostProcessPass >>>>

bool PostProcessPass::init(RenderContext &ctx)
{
    if (!postProcessShader_.load(ctx.engineResourcePath("shaders/post/postprocess.glsl")))
    {
        return false;
    }

    postProcessShader_.use();
    postProcessShader_.setInt("uHdrScene", 0);
    postProcessShader_.setInt("uBloomTex", 1);
    glGenVertexArrays(1, &fullscreenVAO_);
    return fullscreenVAO_ != 0;
}

void PostProcessPass::execute(RenderContext &ctx, const RenderScene &scene, const RenderView &view)
{
    ctx.resolveSceneColorIfMsaa();
    ctx.captureSceneColorHistory(scene, view);
    ctx.outputFramebuffer().bind();

    glDisable(GL_DEPTH_TEST);
    glDepthMask(GL_FALSE);
    glDisable(GL_CULL_FACE);
    glDisable(GL_BLEND);
    glDisable(GL_STENCIL_TEST);

    postProcessShader_.use();
    postProcessShader_.setInt("uTonemapMode", static_cast<int>(scene.environment.tonemapMode));
    postProcessShader_.setFloat("uExposure", std::max(scene.environment.tonemapExposure, 0.0f));
    postProcessShader_.setFloat("uWhitePoint", std::max(scene.environment.tonemapWhitePoint, 1.0f));
    postProcessShader_.setInt("uColorCorrectionEnabled", scene.environment.colorCorrectionEnabled ? 1 : 0);
    postProcessShader_.setFloat("uBrightness", std::max(scene.environment.colorBrightness, 0.0f));
    postProcessShader_.setFloat("uContrast", std::max(scene.environment.colorContrast, 0.0f));
    postProcessShader_.setFloat("uSaturation", std::max(scene.environment.colorSaturation, 0.0f));
    postProcessShader_.setVec3("uColorTint", glm::max(scene.environment.colorTint, glm::vec3(0.0f)));

    const GLuint bloomTex = ctx.getActiveBloomTexture();
    const float bloomIntensity = (bloomTex != 0 && scene.environment.glowEnabled) ? std::max(scene.environment.glowIntensity, 0.0f ) : 0.0f;
    postProcessShader_.setFloat("uBloomIntensity", bloomIntensity);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, ctx.sceneFramebuffer().getColorTexture());
    glActiveTexture(GL_TEXTURE1);
    glBindTexture(GL_TEXTURE_2D, bloomIntensity > 0.0f ? bloomTex : ctx.getDefaultWhiteTexture());

    glBindVertexArray(fullscreenVAO_);
    glDrawArrays(GL_TRIANGLES, 0, 3);
    glBindVertexArray(0);
    glActiveTexture(GL_TEXTURE1);
    glBindTexture(GL_TEXTURE_2D, 0);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, 0);

    // Carry scene depth/stencil into output target for editor grid, preview, and outlines.
    ctx.sceneFramebuffer().blitDepthStencilTo(ctx.outputFramebuffer());
    ctx.outputFramebuffer().bind();

    glEnable(GL_DEPTH_TEST);
    glDepthMask(GL_TRUE);
    glEnable(GL_CULL_FACE);
}

void PostProcessPass::shutdown()
{
    postProcessShader_.destroy();
    if (fullscreenVAO_ != 0)
    {
        glDeleteVertexArrays(1, &fullscreenVAO_);
        fullscreenVAO_ = 0;
    }
}

// <<<< SmaaPass >>>>

bool SmaaPass::init(RenderContext &ctx)
{
    const std::string smaaPath = ctx.engineResourcePath("shaders/post/smaa.glsl");
    if (!edgeShader_.load(smaaPath, "#define PASS_EDGES") ||
        !weightShader_.load(smaaPath, "#define PASS_WEIGHTS") ||
        !blendShader_.load(smaaPath, "#define PASS_BLEND"))
    {
        return false;
    }

    edgeShader_.use();
    edgeShader_.setInt("uColorTex", 0);

    weightShader_.use();
    weightShader_.setInt("uEdgesTex", 0);
    weightShader_.setInt("uAreaTex", 1);
    weightShader_.setInt("uSearchTex", 2);

    blendShader_.use();
    blendShader_.setInt("uColorTex", 0);
    blendShader_.setInt("uBlendTex", 1);

    loadLuts(ctx);

    glGenVertexArrays(1, &fullscreenVAO_);
    return fullscreenVAO_ != 0;
}

void SmaaPass::loadLuts(RenderContext &ctx)
{
    auto readBinaryLut = [&](const char *relativePath, std::size_t expectedBytes) -> std::vector<unsigned char> {
        std::vector<unsigned char> data(expectedBytes, 0);
        std::ifstream file(ctx.engineResourcePath(relativePath), std::ios::binary);
        if (file.is_open())
        {
            file.read(reinterpret_cast<char *>(data.data()), static_cast<std::streamsize>(expectedBytes));
        }
        return data;
    };

    const auto areaData = readBinaryLut("luts/smaa_area.bin", 160u * 560u * 2u);
    glGenTextures(1, &areaTex_);
    glBindTexture(GL_TEXTURE_2D, areaTex_);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RG8, 160, 560, 0, GL_RG, GL_UNSIGNED_BYTE, areaData.data());
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);

    const auto searchData = readBinaryLut("luts/smaa_search.bin", 64u * 16u);
    glGenTextures(1, &searchTex_);
    glBindTexture(GL_TEXTURE_2D, searchTex_);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_R8, 64, 16, 0, GL_RED, GL_UNSIGNED_BYTE, searchData.data());
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);

    glBindTexture(GL_TEXTURE_2D, 0);
}

bool SmaaPass::ensureTargets(unsigned int width, unsigned int height)
{
    if (width < 2 || height < 2)
    {
        return false;
    }
    if (width_ == width && height_ == height && edgesFbo_ != 0 && blendFbo_ != 0 && colorCopyFbo_ != 0)
    {
        return true;
    }

    destroyTargets();

    const auto makeTarget = [&](GLuint &fbo, GLuint &tex, GLint internalFormat, GLenum format) {
        glGenFramebuffers(1, &fbo);
        glGenTextures(1, &tex);
        glBindTexture(GL_TEXTURE_2D, tex);
        glTexImage2D(GL_TEXTURE_2D,
                     0,
                     internalFormat,
                     static_cast<GLsizei>(width),
                     static_cast<GLsizei>(height),
                     0,
                     format,
                     GL_UNSIGNED_BYTE,
                     nullptr);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);

        glBindFramebuffer(GL_FRAMEBUFFER, fbo);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, tex, 0);
        return glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE;
    };

    const bool ok = makeTarget(edgesFbo_, edgesTex_, GL_RG8, GL_RG) &&
                    makeTarget(blendFbo_, blendTex_, GL_RGBA8, GL_RGBA) &&
                    makeTarget(colorCopyFbo_, colorCopyTex_, GL_RGBA8, GL_RGBA);

    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glBindTexture(GL_TEXTURE_2D, 0);

    if (!ok)
    {
        destroyTargets();
        return false;
    }

    width_ = width;
    height_ = height;
    return true;
}

void SmaaPass::destroyTargets()
{
    if (edgesFbo_ != 0)
    {
        glDeleteFramebuffers(1, &edgesFbo_);
        edgesFbo_ = 0;
    }
    if (edgesTex_ != 0)
    {
        glDeleteTextures(1, &edgesTex_);
        edgesTex_ = 0;
    }
    if (blendFbo_ != 0)
    {
        glDeleteFramebuffers(1, &blendFbo_);
        blendFbo_ = 0;
    }
    if (blendTex_ != 0)
    {
        glDeleteTextures(1, &blendTex_);
        blendTex_ = 0;
    }
    if (colorCopyFbo_ != 0)
    {
        glDeleteFramebuffers(1, &colorCopyFbo_);
        colorCopyFbo_ = 0;
    }
    if (colorCopyTex_ != 0)
    {
        glDeleteTextures(1, &colorCopyTex_);
        colorCopyTex_ = 0;
    }
    width_ = 0;
    height_ = 0;
}

void SmaaPass::execute(RenderContext &ctx, const RenderScene &, const RenderView &view)
{
    if (!ctx.getConfig().rendering.smaaEnabled || view.width < 2 || view.height < 2)
    {
        return;
    }

    if (!ensureTargets(view.width, view.height))
    {
        return;
    }

    const auto w = static_cast<GLsizei>(view.width);
    const auto h = static_cast<GLsizei>(view.height);

    // Copy outputFramebuffer color into colorCopyFbo_ (leaves depth/stencil intact).
    glBindFramebuffer(GL_READ_FRAMEBUFFER, ctx.outputFramebuffer().getFbo());
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, colorCopyFbo_);
    glBlitFramebuffer(0, 0, w, h, 0, 0, w, h, GL_COLOR_BUFFER_BIT, GL_NEAREST);

    const glm::vec4 rtMetrics(1.0f / static_cast<float>(view.width),
                              1.0f / static_cast<float>(view.height),
                              static_cast<float>(view.width),
                              static_cast<float>(view.height));

    glDisable(GL_DEPTH_TEST);
    glDepthMask(GL_FALSE);
    glDisable(GL_CULL_FACE);
    glDisable(GL_BLEND);
    glDisable(GL_STENCIL_TEST);
    glViewport(0, 0, w, h);

    glBindVertexArray(fullscreenVAO_);

    // 1. Edge Detection
    glBindFramebuffer(GL_FRAMEBUFFER, edgesFbo_);
    glClearColor(0.0f, 0.0f, 0.0f, 0.0f);
    glClear(GL_COLOR_BUFFER_BIT);
    edgeShader_.use();
    edgeShader_.setVec4("uRtMetrics", rtMetrics);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, colorCopyTex_);
    glDrawArrays(GL_TRIANGLES, 0, 3);

    // 2. Blending Weight Calculation
    glBindFramebuffer(GL_FRAMEBUFFER, blendFbo_);
    glClearColor(0.0f, 0.0f, 0.0f, 0.0f);
    glClear(GL_COLOR_BUFFER_BIT);
    weightShader_.use();
    weightShader_.setVec4("uRtMetrics", rtMetrics);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, edgesTex_);
    glActiveTexture(GL_TEXTURE1);
    glBindTexture(GL_TEXTURE_2D, areaTex_);
    glActiveTexture(GL_TEXTURE2);
    glBindTexture(GL_TEXTURE_2D, searchTex_);
    glDrawArrays(GL_TRIANGLES, 0, 3);

    // 3. Neighborhood Blending back into outputFramebuffer (preserving depth/stencil)
    ctx.outputFramebuffer().bind();
    blendShader_.use();
    blendShader_.setVec4("uRtMetrics", rtMetrics);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, colorCopyTex_);
    glActiveTexture(GL_TEXTURE1);
    glBindTexture(GL_TEXTURE_2D, blendTex_);
    glDrawArrays(GL_TRIANGLES, 0, 3);

    glBindVertexArray(0);
    glActiveTexture(GL_TEXTURE2);
    glBindTexture(GL_TEXTURE_2D, 0);
    glActiveTexture(GL_TEXTURE1);
    glBindTexture(GL_TEXTURE_2D, 0);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, 0);

    glEnable(GL_DEPTH_TEST);
    glDepthMask(GL_TRUE);
    glEnable(GL_CULL_FACE);
}

void SmaaPass::shutdown()
{
    destroyTargets();
    if (areaTex_ != 0)
    {
        glDeleteTextures(1, &areaTex_);
        areaTex_ = 0;
    }
    if (searchTex_ != 0)
    {
        glDeleteTextures(1, &searchTex_);
        searchTex_ = 0;
    }
    if (fullscreenVAO_ != 0)
    {
        glDeleteVertexArrays(1, &fullscreenVAO_);
        fullscreenVAO_ = 0;
    }
    edgeShader_.destroy();
    weightShader_.destroy();
    blendShader_.destroy();
}

// <<<< EditorScenePass >>>>

bool EditorScenePass::init(RenderContext &ctx)
{
    gridShader_.load(ctx.engineResourcePath("shaders/editor/grid.glsl"));
    previewShader_.load(ctx.engineResourcePath("shaders/editor/editor_primitives.glsl"), "#define PASS_OUTLINE");
    grid_.setupGrid();
    return true;
}

void EditorScenePass::execute(RenderContext &, const RenderScene &scene, const RenderView &view)
{
    if (view.gridVisible && gridShader_.getId() != 0)
    {
        glEnable(GL_DEPTH_TEST);
        glDepthFunc(GL_LESS);
        glDepthMask(GL_FALSE);
        glDisable(GL_CULL_FACE);
        glEnable(GL_BLEND);
        glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);

        gridShader_.use();
        gridShader_.setMat4("inverseViewProjection", view.inverseViewProjection);
        gridShader_.setFloat("baseSpacing", std::max(view.gridSpacing, 0.0001f));
        gridShader_.setFloat("farDistance", view.farPlane);
        grid_.draw();

        glDisable(GL_BLEND);
        glEnable(GL_CULL_FACE);
        glDepthMask(GL_TRUE);
    }

    if (scene.preview.model && previewShader_.getId() != 0)
    {
        // Blend each pixel once, even where the preview's surfaces overlap.
        glEnable(GL_STENCIL_TEST);
        glStencilMask(0xFF);
        glClearStencil(0);
        glClear(GL_STENCIL_BUFFER_BIT);
        glStencilFunc(GL_EQUAL, 0, 0xFF);
        glStencilOp(GL_KEEP, GL_KEEP, GL_INCR);

        glDepthMask(GL_FALSE);
        glEnable(GL_BLEND);
        glBlendEquation(GL_FUNC_ADD);
        glBlendColor(0.0f, 0.0f, 0.0f, 0.38f);
        glBlendFuncSeparate(GL_CONSTANT_ALPHA, GL_ONE_MINUS_CONSTANT_ALPHA, GL_ZERO, GL_ONE);

        previewShader_.use();
        previewShader_.setVec3("outlineColor", glm::vec3(0.25f, 0.72f, 1.0f));
        previewShader_.setVec3("clipOffset", glm::vec3(0.0f));
        previewShader_.setMat4("mvp", glm::translate(view.viewProjection, scene.preview.position));
        for (auto &mesh : scene.preview.model->meshes)
        {
            mesh.draw();
        }

        glBlendColor(0.0f, 0.0f, 0.0f, 0.0f);
        glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
        glDisable(GL_BLEND);
        glDepthMask(GL_TRUE);
        glDisable(GL_STENCIL_TEST);
    }
}

void EditorScenePass::shutdown()
{
    grid_.destroy();
    gridShader_.destroy();
    previewShader_.destroy();
}

// <<<< DebugLinePass >>>>

bool DebugLinePass::init(RenderContext &ctx)
{
    lineShader_.load(ctx.engineResourcePath("shaders/editor/editor_primitives.glsl"), "#define PASS_DEBUG_LINE");
    glGenVertexArrays(1, &lineVAO_);
    glGenBuffers(1, &lineVBO_);
    glBindVertexArray(lineVAO_);
    glBindBuffer(GL_ARRAY_BUFFER, lineVBO_);
    glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(sizeof(DebugVertex) * 1000), nullptr, GL_DYNAMIC_DRAW);
    lineVboCapacity_ = static_cast<GLsizeiptr>(sizeof(DebugVertex) * 1000);

    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, static_cast<GLsizei>(sizeof(DebugVertex)), nullptr);
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1,
                          3,
                          GL_FLOAT,
                          GL_FALSE,
                          static_cast<GLsizei>(sizeof(DebugVertex)),
                          reinterpret_cast<const void *>(sizeof(glm::vec3)));

    glBindVertexArray(0);
    return true;
}

void DebugLinePass::execute(RenderContext &, const RenderScene &scene, const RenderView &view)
{
    if (!scene.debugLines || !scene.persistentLines)
    {
        return;
    }

    auto &debugLines = *scene.debugLines;
    auto &persistentLines = *scene.persistentLines;

    for (std::size_t i = 0; i < persistentLines.size();)
    {
        persistentLines[i].lifetime -= view.deltaTime;
        if (persistentLines[i].lifetime <= 0.0f)
        {
            persistentLines[i] = persistentLines.back();
            persistentLines.pop_back();
        }
        else
        {
            debugLines.push_back({persistentLines[i].start, persistentLines[i].color});
            debugLines.push_back({persistentLines[i].end, persistentLines[i].color});
            ++i;
        }
    }

    if (!debugLines.empty())
    {
        if (lineShader_.getId() != 0 && lineVAO_ != 0)
        {
            glDisable(GL_DEPTH_TEST);
            lineShader_.use();
            lineShader_.setMat4("projection", view.projection);
            lineShader_.setMat4("view", view.view);

            glBindVertexArray(lineVAO_);
            glBindBuffer(GL_ARRAY_BUFFER, lineVBO_);
            const auto bytes = static_cast<GLsizeiptr>(debugLines.size() * sizeof(DebugVertex));
            if (bytes > lineVboCapacity_)
            {
                glBufferData(GL_ARRAY_BUFFER, bytes, debugLines.data(), GL_DYNAMIC_DRAW);
                lineVboCapacity_ = bytes;
            }
            else
            {
                glBufferSubData(GL_ARRAY_BUFFER, 0, bytes, debugLines.data());
            }

            glLineWidth(3.0f);
            glDrawArrays(GL_LINES, 0, static_cast<GLsizei>(debugLines.size()));
            glLineWidth(1.0f);

            glBindVertexArray(0);
            glEnable(GL_DEPTH_TEST);
        }
        debugLines.clear();
    }
}

void DebugLinePass::shutdown()
{
    lineShader_.destroy();
    if (lineVAO_ != 0)
    {
        glDeleteVertexArrays(1, &lineVAO_);
        lineVAO_ = 0;
    }
    if (lineVBO_ != 0)
    {
        glDeleteBuffers(1, &lineVBO_);
        lineVBO_ = 0;
    }
    lineVboCapacity_ = 0;
}

// <<<< EditorOverlayPass >>>>

bool EditorOverlayPass::init(RenderContext &ctx)
{
    const std::string primsPath = ctx.engineResourcePath("shaders/editor/editor_primitives.glsl");
    outlineShader_.load(primsPath, "#define PASS_OUTLINE");

    if (overlayShader_.load(primsPath, "#define PASS_OVERLAY"))
    {
        glGenVertexArrays(1, &overlayVAO_);
        glGenBuffers(1, &overlayVBO_);
        glBindVertexArray(overlayVAO_);
        glBindBuffer(GL_ARRAY_BUFFER, overlayVBO_);

        glEnableVertexAttribArray(0);
        glVertexAttribPointer(0,
                              3,
                              GL_FLOAT,
                              GL_FALSE,
                              static_cast<GLsizei>(sizeof(OverlayVertex)),
                              reinterpret_cast<const void *>(offsetof(OverlayVertex, position)));
        glEnableVertexAttribArray(1);
        glVertexAttribPointer(1,
                              4,
                              GL_FLOAT,
                              GL_FALSE,
                              static_cast<GLsizei>(sizeof(OverlayVertex)),
                              reinterpret_cast<const void *>(offsetof(OverlayVertex, color)));

        glBindVertexArray(0);
        glBindBuffer(GL_ARRAY_BUFFER, 0);
    }

    if (billboardShader_.load(ctx.engineResourcePath("shaders/editor/editor_primitives.glsl"), "#define PASS_GIZMO_BILLBOARD"))
    {
        billboardShader_.use();
        billboardShader_.setInt("uIconAtlas", 0);
        lightGizmoAtlas_.load(ctx.engineResourcePath("images/light_gizmos.png"));

        glGenVertexArrays(1, &billboardVAO_);
        glGenBuffers(1, &billboardVBO_);
        glBindVertexArray(billboardVAO_);
        glBindBuffer(GL_ARRAY_BUFFER, billboardVBO_);

        constexpr GLsizei stride = static_cast<GLsizei>(sizeof(float) * 9);
        glEnableVertexAttribArray(0);
        glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, stride, nullptr);
        glEnableVertexAttribArray(1);
        glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, stride, reinterpret_cast<const void *>(sizeof(float) * 3));
        glEnableVertexAttribArray(2);
        glVertexAttribPointer(2, 4, GL_FLOAT, GL_FALSE, stride, reinterpret_cast<const void *>(sizeof(float) * 5));

        glBindVertexArray(0);
        glBindBuffer(GL_ARRAY_BUFFER, 0);
    }

    return true;
}

void EditorOverlayPass::execute(RenderContext &, const RenderScene &scene, const RenderView &view)
{
    drawBillboardIcons(scene.billboardIcons, view);
    drawOutlines(scene, view);
    drawOverlayTriangles(scene.overlayVertices, view);
}

void EditorOverlayPass::drawBillboardIcons(std::span<const BillboardIcon> icons, const RenderView &view)
{
    if (icons.empty() || billboardVAO_ == 0 || billboardShader_.getId() == 0 || lightGizmoAtlas_.getID() == 0)
    {
        return;
    }

    const glm::vec3 camRight{view.view[0][0], view.view[1][0], view.view[2][0]};
    const glm::vec3 camUp{view.view[0][1], view.view[1][1], view.view[2][1]};

    billboardOrder_.clear();
    billboardOrder_.reserve(icons.size());
    for (std::size_t i = 0; i < icons.size(); ++i)
    {
        const glm::vec3 d = icons[i].position - view.cameraPosition;
        billboardOrder_.emplace_back(glm::dot(d, d), i);
    }
    std::sort(billboardOrder_.begin(),
              billboardOrder_.end(),
              [](const auto &a, const auto &b) { return a.first > b.first; });

    billboardVertices_.clear();
    billboardVertices_.reserve(icons.size() * 6);

    for (const auto &[distSq, idx] : billboardOrder_)
    {
        const auto &icon = icons[idx];
        const float dist = std::sqrt(std::max(distSq, 0.0f));
        const float halfSize = std::clamp(dist * 0.045f, 0.20f, 1.0f) * std::max(icon.size, 0.1f);

        const int clampedSlot = std::clamp(icon.iconIndex, 0, 3);
        const float u0 = static_cast<float>(clampedSlot) * 0.25f;
        const float u1 = u0 + 0.25f;

        const glm::vec3 r = camRight * halfSize;
        const glm::vec3 u = camUp * halfSize;
        const glm::vec3 bl = icon.position - r - u;
        const glm::vec3 br = icon.position + r - u;
        const glm::vec3 tr = icon.position + r + u;
        const glm::vec3 tl = icon.position - r + u;

        billboardVertices_.push_back({bl, {u0, 0.0f}, icon.color});
        billboardVertices_.push_back({br, {u1, 0.0f}, icon.color});
        billboardVertices_.push_back({tr, {u1, 1.0f}, icon.color});
        billboardVertices_.push_back({bl, {u0, 0.0f}, icon.color});
        billboardVertices_.push_back({tr, {u1, 1.0f}, icon.color});
        billboardVertices_.push_back({tl, {u0, 1.0f}, icon.color});
    }

    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_LESS);
    glDepthMask(GL_FALSE);
    glDisable(GL_CULL_FACE);
    glEnable(GL_BLEND);
    glBlendEquation(GL_FUNC_ADD);
    glBlendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ONE, GL_ONE_MINUS_SRC_ALPHA);

    billboardShader_.use();
    billboardShader_.setMat4("viewProjection", view.viewProjection);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, lightGizmoAtlas_.getID());

    glBindVertexArray(billboardVAO_);
    glBindBuffer(GL_ARRAY_BUFFER, billboardVBO_);
    const auto bytes = static_cast<GLsizeiptr>(billboardVertices_.size() * sizeof(BillboardVertex));
    if (bytes > billboardVboCapacity_)
    {
        glBufferData(GL_ARRAY_BUFFER, bytes, billboardVertices_.data(), GL_STREAM_DRAW);
        billboardVboCapacity_ = bytes;
    }
    else
    {
        glBufferSubData(GL_ARRAY_BUFFER, 0, bytes, billboardVertices_.data());
    }

    glDrawArrays(GL_TRIANGLES, 0, static_cast<GLsizei>(billboardVertices_.size()));

    glBindVertexArray(0);
    glBindBuffer(GL_ARRAY_BUFFER, 0);
    glBindTexture(GL_TEXTURE_2D, 0);
    glDisable(GL_BLEND);
    glEnable(GL_CULL_FACE);
    glDepthMask(GL_TRUE);
}

void EditorOverlayPass::drawOutlines(const RenderScene &scene, const RenderView &view)
{
    outlineRenderables_.clear();
    if (scene.outlineTargets.empty() || outlineShader_.getId() == 0 || view.width == 0 || view.height == 0)
    {
        return;
    }

    for (const auto &renderable : scene.renderables)
    {
        if (!renderable.model || (view.viewmodelPassActive && renderable.isViewmodel))
        {
            continue;
        }
        if (std::find(scene.outlineTargets.begin(), scene.outlineTargets.end(), renderable.entityId) !=
            scene.outlineTargets.end())
        {
            outlineRenderables_.push_back(&renderable);
        }
    }
    if (outlineRenderables_.empty())
    {
        return;
    }

    glEnable(GL_STENCIL_TEST);
    glStencilMask(0xFF);
    glClearStencil(0);
    glClear(GL_STENCIL_BUFFER_BIT);

    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_LEQUAL);
    glDepthMask(GL_FALSE);
    glDisable(GL_BLEND);

    outlineShader_.use();
    outlineShader_.setVec3("outlineColor", glm::vec3(1.0f, 0.45f, 0.0f));

    const auto drawSelected = [&]() {
        for (const Renderable *renderable : outlineRenderables_)
        {
            glFrontFace(glm::determinant(glm::mat3(renderable->modelMatrix)) < 0.0f ? GL_CW : GL_CCW);
            outlineShader_.setMat4("mvp", view.viewProjection * renderable->modelMatrix);

            for (auto &mesh : renderable->model->meshes)
            {
                mesh.draw();
            }
        }
        glFrontFace(GL_CCW);
    };

    glStencilFunc(GL_ALWAYS, 1, 0xFF);
    glStencilOp(GL_KEEP, GL_KEEP, GL_REPLACE);
    glColorMask(GL_FALSE, GL_FALSE, GL_FALSE, GL_FALSE);

    glDisable(GL_DEPTH_TEST);
    outlineShader_.setVec3("clipOffset", glm::vec3(0.0f));
    drawSelected();
    glEnable(GL_DEPTH_TEST);

    glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
    glStencilMask(0x00);
    glStencilFunc(GL_NOTEQUAL, 1, 0xFF);
    glStencilOp(GL_KEEP, GL_KEEP, GL_KEEP);

    constexpr glm::vec2 offsets[] = {{-1.0f, -1.0f},
                                     {0.0f, -1.0f},
                                     {1.0f, -1.0f},
                                     {-1.0f, 0.0f},
                                     {1.0f, 0.0f},
                                     {-1.0f, 1.0f},
                                     {0.0f, 1.0f},
                                     {1.0f, 1.0f}};

    constexpr float thicknessPixels = 2.0f;
    const glm::vec2 pixelOffset{2.0f * thicknessPixels / static_cast<float>(view.width),
                                2.0f * thicknessPixels / static_cast<float>(view.height)};

    for (const auto &offset : offsets)
    {
        outlineShader_.setVec3("clipOffset", glm::vec3(offset * pixelOffset, 0.0f));
        drawSelected();
    }

    glStencilMask(0xFF);
    glDisable(GL_STENCIL_TEST);
    glDepthMask(GL_TRUE);
    glDepthFunc(GL_LESS);
}

void EditorOverlayPass::drawOverlayTriangles(std::span<const OverlayVertex> vertices, const RenderView &view)
{
    if (vertices.empty() || overlayVAO_ == 0 || overlayShader_.getId() == 0)
    {
        return;
    }

    const std::size_t maximum =
        std::min(static_cast<std::size_t>(std::numeric_limits<GLsizei>::max()),
                 static_cast<std::size_t>(std::numeric_limits<GLsizeiptr>::max()) / sizeof(OverlayVertex));
    if (vertices.size() % 3 != 0 || vertices.size() > maximum)
    {
        Log::Print("Invalid overlay triangle batch", "EditorOverlayPass", LogType::LOG_ERROR);
        return;
    }

    glDepthMask(GL_TRUE);
    glClearDepth(1.0);
    glClear(GL_DEPTH_BUFFER_BIT);
    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_LESS);
    glDisable(GL_CULL_FACE);
    glDisable(GL_STENCIL_TEST);
    glEnable(GL_BLEND);
    glBlendEquation(GL_FUNC_ADD);
    glBlendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ONE, GL_ONE_MINUS_SRC_ALPHA);

    overlayShader_.use();
    overlayShader_.setMat4("viewProjection", view.viewProjection);
    glBindVertexArray(overlayVAO_);
    glBindBuffer(GL_ARRAY_BUFFER, overlayVBO_);

    const auto bytes = static_cast<GLsizeiptr>(vertices.size_bytes());
    if (bytes > overlayVboCapacity_)
    {
        glBufferData(GL_ARRAY_BUFFER, bytes, vertices.data(), GL_STREAM_DRAW);
        overlayVboCapacity_ = bytes;
    }
    else
    {
        glBufferSubData(GL_ARRAY_BUFFER, 0, bytes, vertices.data());
    }

    const auto transparentTriangle = [&](std::size_t first) {
        return vertices[first].color.a < 1.0f || vertices[first + 1].color.a < 1.0f ||
               vertices[first + 2].color.a < 1.0f;
    };

    const auto drawBatch = [&](bool transparent) {
        std::size_t first = 0;
        while (first < vertices.size())
        {
            while (first < vertices.size() && transparentTriangle(first) != transparent)
            {
                first += 3;
            }

            std::size_t end = first;
            while (end < vertices.size() && transparentTriangle(end) == transparent)
            {
                end += 3;
            }

            if (end > first)
            {
                glDrawArrays(GL_TRIANGLES, static_cast<GLint>(first), static_cast<GLsizei>(end - first));
            }
            first = end;
        }
    };

    glDisable(GL_BLEND);
    drawBatch(false);

    glEnable(GL_BLEND);
    glDepthMask(GL_FALSE);
    drawBatch(true);

    glBindVertexArray(0);
    glBindBuffer(GL_ARRAY_BUFFER, 0);
    glDisable(GL_BLEND);
    glEnable(GL_CULL_FACE);
    glDepthMask(GL_TRUE);
    glEnable(GL_DEPTH_TEST);
}

void EditorOverlayPass::shutdown()
{
    outlineShader_.destroy();
    overlayShader_.destroy();
    if (overlayVAO_ != 0)
    {
        glDeleteVertexArrays(1, &overlayVAO_);
        overlayVAO_ = 0;
    }
    if (overlayVBO_ != 0)
    {
        glDeleteBuffers(1, &overlayVBO_);
        overlayVBO_ = 0;
    }
    billboardShader_.destroy();
    lightGizmoAtlas_.destroy();
    if (billboardVAO_ != 0)
    {
        glDeleteVertexArrays(1, &billboardVAO_);
        billboardVAO_ = 0;
    }
    if (billboardVBO_ != 0)
    {
        glDeleteBuffers(1, &billboardVBO_);
        billboardVBO_ = 0;
    }
    overlayVboCapacity_ = 0;
    billboardVboCapacity_ = 0;
    billboardOrder_.clear();
    billboardVertices_.clear();
    outlineRenderables_.clear();
}

// <<<< PresentPass >>>>

bool PresentPass::init(RenderContext &)
{
    return true;
}

void PresentPass::execute(RenderContext &ctx, const RenderScene &, const RenderView &view)
{
    ctx.outputFramebuffer().unbind();

    glViewport(0, 0, static_cast<GLsizei>(view.width), static_cast<GLsizei>(view.height));
    glClearColor(view.screenClearColor.r, view.screenClearColor.g, view.screenClearColor.b, view.screenClearColor.a);
    glClear(GL_COLOR_BUFFER_BIT);

    ctx.outputFramebuffer().blitToScreen(view.destX, view.destY, view.width, view.height);
}

void PresentPass::shutdown()
{
}
} // namespace Cthulhu::Rendering