#include "krakenPasses.hpp"

#include <algorithm>
#include <cstddef>
#include <limits>
#include <fstream>
#include <type_traits>

#include <ext/matrix_transform.hpp>
#include <ext/matrix_clip_space.hpp>

#include "log_utils.hpp"
#include "model.hpp"
#include "renderContext.hpp"
#include "cortaoParameters.hpp"

using KalaHeaders::KalaLog::Log;
using KalaHeaders::KalaLog::LogType;

namespace Cthulhu::Rendering
{
namespace
{
void drawRenderItem(RenderContext &ctx, Shader &shader, const RenderScene &scene, const RenderDrawItem &item, bool prepassOnly)
{
    if (item.renderableIndex >= scene.renderables.size())
        return;

    const auto &renderable = scene.renderables[item.renderableIndex];
    if (!renderable.model || item.meshIndex >= renderable.model->meshes.size())
        return;

    if (item.doubleSided)
        glDisable(GL_CULL_FACE);
    else
        glEnable(GL_CULL_FACE);

    glFrontFace(item.mirrored ? GL_CW : GL_CCW);
    shader.setMat4("model", renderable.modelMatrix);
    shader.setMat4("uNormalMatrix", renderable.normalMatrix);
    shader.setFloat("uModelHandedness", item.mirrored ? -1.0f : 1.0f);

    ctx.getMaterials().bind(shader, renderable, item.meshIndex, scene.project, prepassOnly);
    renderable.model->meshes[item.meshIndex].draw();
}

void drawRenderQueue(RenderContext &ctx, Shader &shader, const RenderScene &scene, const std::vector<RenderDrawItem> &queue, bool prepassOnly)
{
    for (const auto &item : queue)
    {
        drawRenderItem(ctx, shader, scene, item, prepassOnly);
    }
}
}

static_assert(std::is_standard_layout_v<OverlayVertex>);

// <<<< DepthPrepass >>>>

bool DepthPrepass::init(RenderContext &ctx)
{
    if (!prepassShader.load(ctx.engineResourcePath("shaders/forward/depth_prepass.glsl")))
    {
        return false;
    }

    prepassShader.use();
    prepassShader.setInt("uTexture", 0);
    prepassShader.setInt("uMetallicRoughnessTexture", 6);
    prepassShader.setInt("uNormalMap", 7);
    return true;
}

bool DepthPrepass::execute(RenderContext &ctx, const RenderScene &scene, const RenderView &view)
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

    prepassShader.use();
    ctx.uploadSceneUniforms(scene, view);
    prepassShader.setInt("uMsaaSamples", static_cast<int>(ctx.getActiveMsaaSamples()));
    ctx.getMaterials().resetBindCache();

    if (scene.queues)
    {
        drawRenderQueue(ctx, prepassShader, scene, scene.queues->opaque, true);
        
    }

    glEnable(GL_CULL_FACE);
    glFrontFace(GL_CCW);
    glActiveTexture(GL_TEXTURE0);
    ctx.resolvePrepassIfMsaa();
    return true;
}

void DepthPrepass::shutdown()
{
    prepassShader.destroy();
}

// <<<< TileLightCullPass >>>>

bool TileLightCullPass::init(RenderContext &ctx)
{
    if (!cullShader.loadCompute(ctx.engineResourcePath("shaders/forward/light_cull.comp")))
    {
        return false;
    }

    cullShader.use();
    cullShader.setInt("uDepthTexture", 0);
    return true;
}

bool TileLightCullPass::execute(RenderContext &ctx, const RenderScene &scene, const RenderView &view)
{
    if (ctx.getLights().tileCountX() == 0 || ctx.getLights().tileCountY() == 0)
    {
        return false;
    }

    ctx.uploadSceneUniforms(scene, view);

    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    cullShader.use();
    cullShader.setMat4("uInverseProjection", glm::inverse(view.projection));

    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, ctx.getSceneFramebuffer().getDepthTexture());

    cullShader.dispatch(ctx.getLights().tileCountX(), ctx.getLights().tileCountY(), 1);
    glMemoryBarrier(GL_SHADER_STORAGE_BARRIER_BIT);

    glBindTexture(GL_TEXTURE_2D, 0);
    return true;
}

void TileLightCullPass::shutdown()
{
    cullShader.destroy();
}

// <<<< AmbientOcclusionPass >>>>

bool AmbientOcclusionPass::init(RenderContext &ctx)
{
    const std::string aoPath = ctx.engineResourcePath("shaders/ao/ao.comp");
    if (!ssaoShader.loadCompute(aoPath, "#define PASS_SSAO") ||
        !blurShader.loadCompute(aoPath, "#define PASS_BILATERAL_BLUR") ||
        !aoTemporalShader.loadCompute(aoPath, "#define PASS_TEMPORAL"))
    {
        ssaoShader.destroy();
        blurShader.destroy();
        aoTemporalShader.destroy();
        return false;
    }

    ssaoShader.use();
    ssaoShader.setInt("uDepthTexture", 0);
    ssaoShader.setInt("uViewNormalTexture", 1);

    blurShader.use();
    blurShader.setInt("uInputAO", 0);
    blurShader.setInt("uDepthTexture", 1);
    blurShader.setInt("uViewNormalTexture", 2);

    aoTemporalShader.use();
    aoTemporalShader.setInt("uCurrentAO", 0);
    aoTemporalShader.setInt("uHistoryAO", 1);
    aoTemporalShader.setInt("uDepthTexture", 2);

    return true;
}

bool AmbientOcclusionPass::ensureAoTargets(unsigned int width, unsigned int height)
{
    if (width == 0 || height == 0)
    {
        return false;
    }
    if (aoRawTexture != 0 && aoBlurTempTexture != 0 && aoFinalTexture != 0 && aoHistoryTexture != 0 &&
        aoWidth == width && aoHeight == height)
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

    aoRawTexture = createR8Tex(GL_NEAREST, true);
    aoBlurTempTexture = createRG16FTex(GL_NEAREST);
    aoFinalTexture = createRG16FTex(GL_LINEAR);
    aoHistoryTexture = createRG16FTex(GL_LINEAR);
    if (aoRawTexture == 0 || aoBlurTempTexture == 0 || aoFinalTexture == 0 || aoHistoryTexture == 0)
    {
        destroyAoTargets();
        return false;
    }

    aoWidth = width;
    aoHeight = height;
    return true;
}

bool AmbientOcclusionPass::ensureCortaoResources(RenderContext &ctx)
{
    if (cortaoShadersLoaded && cortaoOccluderLutTex != 0 && cortaoParamsUBO != 0)
    {
        return true;
    }

    if (!cortaoShadersLoaded)
    {
        const std::string prepassPath = ctx.engineResourcePath("shaders/ao/cortao/cortao_prepass.comp");
        const std::string mainPath = ctx.engineResourcePath("shaders/ao/cortao/cortao_main.comp");
        const std::string filterPath = ctx.engineResourcePath("shaders/ao/cortao/cortao_filter.comp");

        if (!cortaoPrepassShader.loadCompute(prepassPath) ||
            !cortaoMainShaders[0].loadCompute(mainPath, "#define CORTAO_SAMPLE_COUNT 6") ||
            !cortaoMainShaders[1].loadCompute(mainPath, "#define CORTAO_SAMPLE_COUNT 12") ||
            !cortaoMainShaders[2].loadCompute(mainPath, "#define CORTAO_SAMPLE_COUNT 16") ||
            !cortaoFilterShader.loadCompute(filterPath))
        {
            cortaoPrepassShader.destroy();
            for (auto &shader : cortaoMainShaders)
                shader.destroy();
            cortaoFilterShader.destroy();
            Log::Print("FAILED TO LOAD CORTAO COMPUTE SHADERS", "AmbientOcclusionPass", LogType::LOG_ERROR);
            return false;
        }

        cortaoPrepassShader.use();
        cortaoPrepassShader.setInt("uDepthBuffer", 0);
        cortaoPrepassShader.setInt("uNormalBuffer", 1);

        for (auto &shader : cortaoMainShaders)
        {
            shader.use();
            shader.setInt("uPackedDataBuffer", 0);
            shader.setInt("uNormalBuffer", 1);
            shader.setInt("uOccluderLUT", 2);
        }

        cortaoFilterShader.use();
        cortaoFilterShader.setInt("uPackedDataBuffer", 0);
        cortaoFilterShader.setInt("uRawAO", 1);

        cortaoShadersLoaded = true;
    }

    if (cortaoOccluderLutTex == 0)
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

        glGenTextures(1, &cortaoOccluderLutTex);
        glBindTexture(GL_TEXTURE_3D, cortaoOccluderLutTex);
        glTexImage3D(GL_TEXTURE_3D, 0, GL_R16UI, lutW, lutH, lutD, 0, GL_RED_INTEGER, GL_UNSIGNED_SHORT, lutData.data());
        glTexParameteri(GL_TEXTURE_3D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_3D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_3D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_3D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_3D, GL_TEXTURE_WRAP_R, GL_CLAMP_TO_EDGE);
        glBindTexture(GL_TEXTURE_3D, 0);
    }

    if (cortaoParamsUBO == 0)
    {
        constexpr GLsizeiptr maxSize = static_cast<GLsizeiptr>(
            std::max({sizeof(CORTAO::CORTAOPrepassParameters),
                      sizeof(CORTAO::CORTAOMainPassParameters),
                      sizeof(CORTAO::CORTAOFilterPassParameters)}));
        glGenBuffers(1, &cortaoParamsUBO);
        glBindBuffer(GL_UNIFORM_BUFFER, cortaoParamsUBO);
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
    if (cortaoPackedDataTex != 0 && cortaoPackedWidth == width && cortaoPackedHeight == height)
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

    glGenTextures(1, &cortaoPackedDataTex);
    glBindTexture(GL_TEXTURE_2D, cortaoPackedDataTex);
    glTexStorage2D(GL_TEXTURE_2D, static_cast<GLsizei>(mips), GL_R32UI,
                   static_cast<GLsizei>(width), static_cast<GLsizei>(height));
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST_MIPMAP_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_BORDER);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_BORDER);
    const GLuint zeroBorder[4] = {0u, 0u, 0u, 0u};
    glTexParameterIuiv(GL_TEXTURE_2D, GL_TEXTURE_BORDER_COLOR, zeroBorder);
    glBindTexture(GL_TEXTURE_2D, 0);

    cortaoPackedWidth = width;
    cortaoPackedHeight = height;
    cortaoMipCount = mips;
    return cortaoPackedDataTex != 0;
}

GLuint AmbientOcclusionPass::execute(RenderContext &ctx, const RenderScene &scene, const RenderView &view, bool depthPrepassCompleted)
{
    const auto &rendering = ctx.getConfig().rendering;
    if (rendering.ssaoQuality == Project::EffectQuality::Off ||
        !scene.environment.ssaoEnabled ||
        !depthPrepassCompleted ||
        view.width == 0 || view.height == 0)
    {
        aoHistoryValid = false;
        return 0;
    }

    if (!ensureAoTargets(view.width, view.height))
    {
        return 0;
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
        cfg.mipCount = cortaoMipCount;
        ++cortaoFrameIndex;
        cfg.randomSeed = cortaoFrameIndex * 1664525u + 1013904223u;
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
        glBindBuffer(GL_UNIFORM_BUFFER, cortaoParamsUBO);
        glBufferSubData(GL_UNIFORM_BUFFER, 0, static_cast<GLsizeiptr>(sizeof(preParams)), &preParams);
        glBindBufferBase(GL_UNIFORM_BUFFER, 7, cortaoParamsUBO);

        cortaoPrepassShader.use();
        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, ctx.getSceneFramebuffer().getDepthTexture());
        glActiveTexture(GL_TEXTURE1);
        glBindTexture(GL_TEXTURE_2D, ctx.getViewNormalTexture());
        for (unsigned int mip = 0; mip < 8; ++mip)
        {
            const GLint bindMip = static_cast<GLint>(std::min(mip, cortaoMipCount - 1));
            glBindImageTexture(mip, cortaoPackedDataTex, bindMip, GL_FALSE, 0, GL_WRITE_ONLY, GL_R32UI);
        }
        cortaoPrepassShader.dispatch((view.width + 7u) / 8u, (view.height + 7u) / 8u, 1u);
        glMemoryBarrier(GL_SHADER_IMAGE_ACCESS_BARRIER_BIT | GL_TEXTURE_FETCH_BARRIER_BIT);

        // 2. CORTAO Main Pass (16x16 workgroups) -> traces 16 rays via 3D LUT into aoRawTexture
        CORTAO::CORTAOMainPassParameters mainParams{};
        CORTAO::populateMainPassParameters(cfg, &mainParams);
        glBindBuffer(GL_UNIFORM_BUFFER, cortaoParamsUBO);
        glBufferSubData(GL_UNIFORM_BUFFER, 0, static_cast<GLsizeiptr>(sizeof(mainParams)), &mainParams);

        const std::size_t qualIdx = std::clamp<std::size_t>(
            static_cast<std::size_t>(rendering.ssaoQuality) - 1u, 0u, 2u);
        Shader &mainShader = cortaoMainShaders[qualIdx];
        mainShader.use();
        mainShader.setFloat("uAoIntensity", scene.environment.ssaoIntensity);

        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, cortaoPackedDataTex);
        glActiveTexture(GL_TEXTURE1);
        glBindTexture(GL_TEXTURE_2D, ctx.getViewNormalTexture());
        glActiveTexture(GL_TEXTURE2);
        glBindTexture(GL_TEXTURE_3D, cortaoOccluderLutTex);
        glBindImageTexture(0, aoRawTexture, 0, GL_FALSE, 0, GL_WRITE_ONLY, GL_R8);

        mainShader.dispatch((view.width + 15u) / 16u, (view.height + 15u) / 16u, 1u);
        glMemoryBarrier(GL_SHADER_IMAGE_ACCESS_BARRIER_BIT | GL_TEXTURE_FETCH_BARRIER_BIT);

        // 3. CORTAO 13-tap Edge-Aware Filter Pass (8x8 threads, each covering 2x2 pixels = 16x16 tile)
        CORTAO::CORTAOFilterPassParameters filterParams{};
        CORTAO::populateFilterPassParameters(cfg, &filterParams);
        glBindBuffer(GL_UNIFORM_BUFFER, cortaoParamsUBO);
        glBufferSubData(GL_UNIFORM_BUFFER, 0, static_cast<GLsizeiptr>(sizeof(filterParams)), &filterParams);
        glBindBuffer(GL_UNIFORM_BUFFER, 0);

        cortaoFilterShader.use();
        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, cortaoPackedDataTex);
        glActiveTexture(GL_TEXTURE1);
        glBindTexture(GL_TEXTURE_2D, aoRawTexture);
        glBindImageTexture(0, aoBlurTempTexture, 0, GL_FALSE, 0, GL_WRITE_ONLY, GL_RG16F);

        cortaoFilterShader.dispatch((view.width + 15u) / 16u, (view.height + 15u) / 16u, 1u);
        glMemoryBarrier(GL_SHADER_IMAGE_ACCESS_BARRIER_BIT | GL_TEXTURE_FETCH_BARRIER_BIT);

        // 4. Temporal AO accumulation (ping-pong aoHistoryTexture <-> aoFinalTexture)
        if (aoHistoryValid)
        {
            std::swap(aoHistoryTexture, aoFinalTexture);
        }
        const GLuint temporalGroupsX = (view.width + 15u) / 16u;
        const GLuint temporalGroupsY = (view.height + 15u) / 16u;
        aoTemporalShader.use();
        aoTemporalShader.setMat4("uInvViewProjection", view.inverseViewProjection);
        aoTemporalShader.setMat4("uPrevViewProjection", prevViewProjection);
        aoTemporalShader.setInt("uScreenWidth", static_cast<int>(view.width));
        aoTemporalShader.setInt("uScreenHeight", static_cast<int>(view.height));
        aoTemporalShader.setInt("uHistoryValid", aoHistoryValid ? 1 : 0);
        aoTemporalShader.setFloat("uNearPlane", view.nearPlane);
        aoTemporalShader.setFloat("uFarPlane", view.farPlane);
        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, aoBlurTempTexture);
        glActiveTexture(GL_TEXTURE1);
        glBindTexture(GL_TEXTURE_2D, aoHistoryTexture);
        glActiveTexture(GL_TEXTURE2);
        glBindTexture(GL_TEXTURE_2D, ctx.getSceneFramebuffer().getDepthTexture());
        glBindImageTexture(0, aoFinalTexture, 0, GL_FALSE, 0, GL_WRITE_ONLY, GL_RG16F);
        aoTemporalShader.dispatch(temporalGroupsX, temporalGroupsY, 1u);
        glMemoryBarrier(GL_SHADER_IMAGE_ACCESS_BARRIER_BIT | GL_TEXTURE_FETCH_BARRIER_BIT);
        prevViewProjection = view.viewProjection;
        aoHistoryValid = true;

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
        aoHistoryValid = false;
        // Regular SSAO + Separable Bilateral Blur
        const int sampleCount = (rendering.ssaoQuality == Project::EffectQuality::Low)    ? 16
                              : (rendering.ssaoQuality == Project::EffectQuality::High)   ? 64
                                                                                           : 32;
        const GLuint groupsX = (view.width + 15u) / 16u;
        const GLuint groupsY = (view.height + 15u) / 16u;

        // 1. SSAO hemisphere pass
        ssaoShader.use();
        ssaoShader.setMat4("uProjection", view.projection);
        ssaoShader.setMat4("uInverseProjection", glm::inverse(view.projection));
        ssaoShader.setInt("uScreenWidth", static_cast<int>(view.width));
        ssaoShader.setInt("uScreenHeight", static_cast<int>(view.height));
        ssaoShader.setInt("uSampleCount", sampleCount);
        ssaoShader.setFloat("uRadius", scene.environment.ssaoRadius);
        ssaoShader.setFloat("uBias", scene.environment.ssaoBias);
        ssaoShader.setFloat("uIntensity", scene.environment.ssaoIntensity);

        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, ctx.getSceneFramebuffer().getDepthTexture());
        glActiveTexture(GL_TEXTURE1);
        glBindTexture(GL_TEXTURE_2D, ctx.getViewNormalTexture());
        glBindImageTexture(0, aoRawTexture, 0, GL_FALSE, 0, GL_WRITE_ONLY, GL_R8);

        ssaoShader.dispatch(groupsX, groupsY, 1u);
        glMemoryBarrier(GL_SHADER_IMAGE_ACCESS_BARRIER_BIT | GL_TEXTURE_FETCH_BARRIER_BIT);

        // 2. Separable Bilateral Blur (Horizontal -> Vertical)
        blurShader.use();
        blurShader.setInt("uScreenWidth", static_cast<int>(view.width));
        blurShader.setInt("uScreenHeight", static_cast<int>(view.height));
        blurShader.setFloat("uNearPlane", view.nearPlane);
        blurShader.setFloat("uFarPlane", view.farPlane);

        glActiveTexture(GL_TEXTURE1);
        glBindTexture(GL_TEXTURE_2D, ctx.getSceneFramebuffer().getDepthTexture());
        glActiveTexture(GL_TEXTURE2);
        glBindTexture(GL_TEXTURE_2D, ctx.getViewNormalTexture());

        // Horizontal: aoRawTexture -> aoBlurTempTexture
        glUniform2i(glGetUniformLocation(blurShader.getId(), "uDirection"), 1, 0);
        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, aoRawTexture);
        glBindImageTexture(0, aoBlurTempTexture, 0, GL_FALSE, 0, GL_WRITE_ONLY, GL_RG16F);
        blurShader.dispatch(groupsX, groupsY, 1u);
        glMemoryBarrier(GL_SHADER_IMAGE_ACCESS_BARRIER_BIT | GL_TEXTURE_FETCH_BARRIER_BIT);

        // Vertical: aoBlurTempTexture -> aoFinalTexture
        glUniform2i(glGetUniformLocation(blurShader.getId(), "uDirection"), 0, 1);
        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, aoBlurTempTexture);
        glBindImageTexture(0, aoFinalTexture, 0, GL_FALSE, 0, GL_WRITE_ONLY, GL_RG16F);
        blurShader.dispatch(groupsX, groupsY, 1u);
        glMemoryBarrier(GL_SHADER_IMAGE_ACCESS_BARRIER_BIT | GL_TEXTURE_FETCH_BARRIER_BIT);

        glActiveTexture(GL_TEXTURE2);
        glBindTexture(GL_TEXTURE_2D, 0);
        glActiveTexture(GL_TEXTURE1);
        glBindTexture(GL_TEXTURE_2D, 0);
        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, 0);
    }

    return aoFinalTexture;
}

void AmbientOcclusionPass::destroyAoTargets()
{
    if (aoRawTexture != 0)
    {
        glDeleteTextures(1, &aoRawTexture);
        aoRawTexture = 0;
    }
    if (aoBlurTempTexture != 0)
    {
        glDeleteTextures(1, &aoBlurTempTexture);
        aoBlurTempTexture = 0;
    }
    if (aoFinalTexture != 0)
    {
        glDeleteTextures(1, &aoFinalTexture);
        aoFinalTexture = 0;
    }
    if (aoHistoryTexture != 0)
    {
        glDeleteTextures(1, &aoHistoryTexture);
        aoHistoryTexture = 0;
    }
    aoHistoryValid = false;
    aoWidth = 0;
    aoHeight = 0;
}

void AmbientOcclusionPass::destroyCortaoTargets()
{
    if (cortaoPackedDataTex != 0)
    {
        glDeleteTextures(1, &cortaoPackedDataTex);
        cortaoPackedDataTex = 0;
    }
    cortaoPackedWidth = 0;
    cortaoPackedHeight = 0;
    cortaoMipCount = 0;
}

void AmbientOcclusionPass::shutdown()
{
    ssaoShader.destroy();
    blurShader.destroy();
    aoTemporalShader.destroy();
    aoHistoryValid = false;
    cortaoFrameIndex = 0;
    cortaoPrepassShader.destroy();
    for (auto &shader : cortaoMainShaders)
    {
        shader.destroy();
    }
    cortaoFilterShader.destroy();
    cortaoShadersLoaded = false;

    destroyAoTargets();
    destroyCortaoTargets();

    if (cortaoOccluderLutTex != 0)
    {
        glDeleteTextures(1, &cortaoOccluderLutTex);
        cortaoOccluderLutTex = 0;
    }
    if (cortaoParamsUBO != 0)
    {
        glDeleteBuffers(1, &cortaoParamsUBO);
        cortaoParamsUBO = 0;
    }
}

// <<<< SsrPass >>>>

bool SsrPass::init(RenderContext &ctx)
{
    const std::string ssrPath = ctx.engineResourcePath("shaders/post/ssr.comp");
    if (!traceShader.loadCompute(ssrPath, "#define PASS_TRACE") ||
        !resolveShader.loadCompute(ssrPath, "#define PASS_RESOLVE"))
    {
        shutdown();
        return false;
    }

    traceShader.use();
    traceShader.setInt("uFullDepth", 0);
    traceShader.setInt("uViewNormalRoughness", 1);
    traceShader.setInt("uPrevHdrColor", 2);

    resolveShader.use();
    resolveShader.setInt("uSsrRaw", 0);
    resolveShader.setInt("uSsrHistory", 1);
    resolveShader.setInt("uFullDepth", 2);
    resolveShader.setInt("uViewNormalRoughness", 3);
    resolveShader.setInt("uSsrMeta", 4);
    resolveShader.setInt("uSsrPrevMeta", 5);
    return true;
}

bool SsrPass::ensureTargets(unsigned int fullWidth, unsigned int fullHeight)
{
    const unsigned int halfW = std::max(1u, fullWidth / 2u);
    const unsigned int halfH = std::max(1u, fullHeight / 2u);
    if (ssrRawTexture != 0 && halfWidth == halfW && halfHeight == halfH)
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

    makeHalfTex(ssrRawTexture, GL_RGBA16F, GL_LINEAR);
    makeHalfTex(ssrFinalTexture, GL_RGBA16F, GL_LINEAR);
    makeHalfTex(ssrHistoryTexture, GL_RGBA16F, GL_LINEAR);
    makeHalfTex(ssrMetaTexture, GL_RG16F, GL_NEAREST);
    makeHalfTex(ssrPrevMetaTexture, GL_RG16F, GL_NEAREST);
    glBindTexture(GL_TEXTURE_2D, 0);

    halfWidth = halfW;
    halfHeight = halfH;
    temporalValid = false;
    return ssrRawTexture != 0 && ssrFinalTexture != 0 && ssrHistoryTexture != 0 &&
           ssrMetaTexture != 0 && ssrPrevMetaTexture != 0;
}

bool SsrPass::ensureHistory(unsigned int width, unsigned int height)
{
    if (width == 0 || height == 0)
    {
        return false;
    }
    if (historyColorTex != 0 && historyWidth == width && historyHeight == height)
    {
        return true;
    }

    destroyHistory();

    unsigned int mipCount = 1;
    unsigned int maxDim = std::max(width, height);
    while (maxDim > 1u && mipCount < 6u)
    {
        maxDim >>= 1u;
        ++mipCount;
    }

    glGenTextures(1, &historyColorTex);
    if (historyColorTex == 0)
    {
        return false;
    }
    glBindTexture(GL_TEXTURE_2D, historyColorTex);
    glTexStorage2D(GL_TEXTURE_2D,
                   static_cast<GLsizei>(mipCount),
                   GL_RGBA16F,
                   static_cast<GLsizei>(width),
                   static_cast<GLsizei>(height));
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glBindTexture(GL_TEXTURE_2D, 0);

    historyWidth = width;
    historyHeight = height;
    historyMipCount = mipCount;
    historyValid = false;
    return true;
}

void SsrPass::destroyHistory()
{
    if (historyColorTex != 0)
    {
        glDeleteTextures(1, &historyColorTex);
        historyColorTex = 0;
    }
    historyWidth = 0;
    historyHeight = 0;
    historyMipCount = 0;
    historyValid = false;
}

void SsrPass::captureSceneColorHistory(RenderContext &ctx, const RenderScene &scene, const RenderView &view)
{
    const bool ssrActive = (ctx.getConfig().rendering.ssrQuality != Project::EffectQuality::Off) &&
                           scene.environment.ssrEnabled;
    if (!ssrActive || view.width < 2 || view.height < 2)
    {
        historyValid = false;
        return;
    }

    const GLuint srcTex = ctx.getSceneFramebuffer().getColorTexture();
    if (srcTex == 0 || !ensureHistory(view.width, view.height))
    {
        historyValid = false;
        return;
    }

    glCopyImageSubData(srcTex,
                       GL_TEXTURE_2D,
                       0,
                       0,
                       0,
                       0,
                       historyColorTex,
                       GL_TEXTURE_2D,
                       0,
                       0,
                       0,
                       0,
                       static_cast<GLsizei>(view.width),
                       static_cast<GLsizei>(view.height),
                       1);
    glBindTexture(GL_TEXTURE_2D, historyColorTex);
    glGenerateMipmap(GL_TEXTURE_2D);
    glBindTexture(GL_TEXTURE_2D, 0);

    prevViewProjection = view.viewProjection;
    historyValid = true;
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
    delTex(ssrRawTexture);
    delTex(ssrMetaTexture);
    delTex(ssrPrevMetaTexture);
    delTex(ssrFinalTexture);
    delTex(ssrHistoryTexture);
    halfWidth = 0;
    halfHeight = 0;
    temporalValid = false;
}

GLuint SsrPass::execute(RenderContext &ctx, const RenderScene &scene, const RenderView &view, bool depthPrepassCompleted)
{
    if (historyWidth != view.width || historyHeight != view.height)
    {
        historyValid = false;
    }

    const auto quality = ctx.getConfig().rendering.ssrQuality;
    if (quality == Project::EffectQuality::Off ||
        !scene.environment.ssrEnabled ||
        !depthPrepassCompleted ||
        !isHistoryValid() ||
        view.width < 2 || view.height < 2)
    {
        temporalValid = false;
        return 0;
    }

    if (!ensureTargets(view.width, view.height))
    {
        return 0;
    }

    glBindFramebuffer(GL_FRAMEBUFFER, 0);

    const int maxSteps = (quality == Project::EffectQuality::Low)    ? 32
                       : (quality == Project::EffectQuality::High)   ? 96
                                                                     : 64;
    const float maxRoughness = (quality == Project::EffectQuality::Low)  ? 0.55f
                             : (quality == Project::EffectQuality::High) ? 0.85f
                                                                         : 0.70f;
    const bool enableSpatial = quality != Project::EffectQuality::Low;

    if (temporalValid)
    {
        std::swap(ssrPrevMetaTexture, ssrMetaTexture);
        std::swap(ssrHistoryTexture, ssrFinalTexture);
    }

    const glm::mat4 invProj = glm::inverse(view.projection);
    const glm::mat4 invView = glm::inverse(view.view);
    const GLuint groupsX = (halfWidth + 7u) / 8u;
    const GLuint groupsY = (halfHeight + 7u) / 8u;

    // 1. Half-Res Perspective-Correct DDA Trace
    ++frameIndex;
    traceShader.use();
    traceShader.setMat4("uProjection", view.projection);
    traceShader.setMat4("uInvProjection", invProj);
    traceShader.setMat4("uInvView", invView);
    traceShader.setMat4("uPrevViewProjection", prevViewProjection);
    traceShader.setInt("uHalfWidth", static_cast<int>(halfWidth));
    traceShader.setInt("uHalfHeight", static_cast<int>(halfHeight));
    traceShader.setInt("uFullWidth", static_cast<int>(view.width));
    traceShader.setInt("uFullHeight", static_cast<int>(view.height));
    traceShader.setInt("uPrevColorMaxMip",
                        static_cast<int>(historyMipCount > 0 ? historyMipCount - 1u : 0u));
    traceShader.setInt("uMaxSteps", maxSteps);
    traceShader.setInt("uFrameIndex", static_cast<int>(frameIndex));
    traceShader.setFloat("uNearPlane", view.nearPlane);
    traceShader.setFloat("uFarPlane", view.farPlane);
    traceShader.setFloat("uMaxDistance", std::max(scene.environment.ssrMaxDistance, 1.0f));
    traceShader.setFloat("uThickness", std::max(scene.environment.ssrThickness, 0.01f));
    traceShader.setFloat("uFadeIn", std::clamp(scene.environment.ssrFadeIn, 0.0f, 1.0f));
    traceShader.setFloat("uMaxRoughness", maxRoughness);

    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, ctx.getSceneFramebuffer().getDepthTexture());
    glActiveTexture(GL_TEXTURE1);
    glBindTexture(GL_TEXTURE_2D, ctx.getViewNormalTexture());
    glActiveTexture(GL_TEXTURE2);
    glBindTexture(GL_TEXTURE_2D, historyColorTex);
    glBindImageTexture(0, ssrRawTexture, 0, GL_FALSE, 0, GL_WRITE_ONLY, GL_RGBA16F);
    glBindImageTexture(1, ssrMetaTexture, 0, GL_FALSE, 0, GL_WRITE_ONLY, GL_RG16F);

    traceShader.dispatch(groupsX, groupsY, 1u);
    glMemoryBarrier(GL_SHADER_IMAGE_ACCESS_BARRIER_BIT | GL_TEXTURE_FETCH_BARRIER_BIT);

    // 2. Half-Res Bilateral Spatial + Virtual-Hit Depth-Validated Temporal Resolve
    resolveShader.use();
    resolveShader.setMat4("uInvProjection", invProj);
    resolveShader.setMat4("uInvView", invView);
    resolveShader.setMat4("uPrevViewProjection", prevViewProjection);
    resolveShader.setInt("uHalfWidth", static_cast<int>(halfWidth));
    resolveShader.setInt("uHalfHeight", static_cast<int>(halfHeight));
    resolveShader.setInt("uFullWidth", static_cast<int>(view.width));
    resolveShader.setInt("uFullHeight", static_cast<int>(view.height));
    resolveShader.setInt("uHistoryValid", temporalValid ? 1 : 0);
    resolveShader.setInt("uEnableSpatial", enableSpatial ? 1 : 0);
    resolveShader.setFloat("uNearPlane", view.nearPlane);
    resolveShader.setFloat("uFarPlane", view.farPlane);
    resolveShader.setFloat("uMaxRoughness", maxRoughness);

    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, ssrRawTexture);
    glActiveTexture(GL_TEXTURE1);
    glBindTexture(GL_TEXTURE_2D, ssrHistoryTexture);
    glActiveTexture(GL_TEXTURE2);
    glBindTexture(GL_TEXTURE_2D, ctx.getSceneFramebuffer().getDepthTexture());
    glActiveTexture(GL_TEXTURE3);
    glBindTexture(GL_TEXTURE_2D, ctx.getViewNormalTexture());
    glActiveTexture(GL_TEXTURE4);
    glBindTexture(GL_TEXTURE_2D, ssrMetaTexture);
    glActiveTexture(GL_TEXTURE5);
    glBindTexture(GL_TEXTURE_2D, ssrPrevMetaTexture);
    glBindImageTexture(0, ssrFinalTexture, 0, GL_FALSE, 0, GL_WRITE_ONLY, GL_RGBA16F);

    resolveShader.dispatch(groupsX, groupsY, 1u);
    glMemoryBarrier(GL_SHADER_IMAGE_ACCESS_BARRIER_BIT | GL_TEXTURE_FETCH_BARRIER_BIT);
    temporalValid = true;

    glBindImageTexture(1, 0, 0, GL_FALSE, 0, GL_READ_ONLY, GL_RG16F);
    glBindImageTexture(0, 0, 0, GL_FALSE, 0, GL_READ_ONLY, GL_RGBA16F);
    for (int unit = 5; unit >= 0; --unit)
    {
        glActiveTexture(GL_TEXTURE0 + unit);
        glBindTexture(GL_TEXTURE_2D, 0);
    }

    return ssrFinalTexture;
}

void SsrPass::shutdown()
{
    traceShader.destroy();
    resolveShader.destroy();
    destroyTargets();
    destroyHistory();
    frameIndex = 0;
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
} // namespace

bool ForwardGeometryPass::init(RenderContext &ctx)
{
    if (!forwardShader.load(ctx.engineResourcePath("shaders/forward/kraken_forward.glsl")))
    {
        return false;
    }

    configurePbrSamplers(forwardShader);
    return true;
}

void ForwardGeometryPass::executeOpaque(RenderContext &ctx, const RenderScene &scene, const RenderView &view,
                                        bool depthPrepassCompleted, bool tileCullingCompleted,
                                        GLuint aoTexture, GLuint ssrTexture)
{
    ctx.bindSceneRenderTarget();

    const bool usePrepass = depthPrepassCompleted;
    const bool msaa = ctx.getActiveMsaaSamples() > 1;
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

    forwardShader.use();
    ctx.uploadSceneUniforms(scene, view, tileCullingCompleted);
    forwardShader.setInt("uSkipAlphaMaskTest", (usePrepass && msaa) ? 1 : 0);
    forwardShader.setInt("uUseTiledLighting", tileCullingCompleted ? 1 : 0);
    ctx.bindPbrGlobalTextures(aoTexture, ssrTexture);
    ctx.getMaterials().resetBindCache();

    glDisable(GL_BLEND);

    if (scene.queues)
    {
        drawRenderQueue(ctx, forwardShader, scene, scene.queues->opaque, false);
    }

    glEnable(GL_CULL_FACE);
    glFrontFace(GL_CCW);
    glDepthFunc(GL_LESS);
    glDepthMask(GL_TRUE);
}

void ForwardGeometryPass::shutdown()
{
    forwardShader.destroy();
}

// <<<< ForwardTransparentPass >>>>

void ForwardGeometryPass::executeTransparent(RenderContext &ctx, const RenderScene &scene, const RenderView &view,
                                              GLuint aoTexture, GLuint ssrTexture)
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

    forwardShader.use();
    ctx.uploadSceneUniforms(scene, view);
    forwardShader.setInt("uSkipAlphaMaskTest", 0);
    forwardShader.setInt("uUseTiledLighting", 0);
    ctx.bindPbrGlobalTextures(aoTexture, ssrTexture);
    ctx.getMaterials().resetBindCache();

    drawRenderQueue(ctx, forwardShader, scene, scene.queues->transparent, false);

    glDisable(GL_BLEND);
    glEnable(GL_CULL_FACE);
    glFrontFace(GL_CCW);
    glDepthFunc(GL_LESS);
    glDepthMask(GL_TRUE);
}

// <<<< ViewmodelPass >>>>

void ForwardGeometryPass::executeViewmodel(RenderContext &ctx, const RenderScene &scene, const RenderView &view)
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

    forwardShader.use();
    ctx.uploadSceneUniforms(scene, view);
    forwardShader.setInt("uSkipAlphaMaskTest", 0);
    forwardShader.setInt("uUseTiledLighting", 0);
    ctx.bindPbrGlobalTextures(0, 0);
    glActiveTexture(GL_TEXTURE0);
    ctx.getMaterials().resetBindCache();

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

            drawRenderItem(ctx, forwardShader, scene, item, false);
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

// <<<< BloomPass >>>>

bool BloomPass::init(RenderContext &ctx)
{
    const std::string bloomPath = ctx.engineResourcePath("shaders/post/bloom.comp");
    if (!downsampleShader.loadCompute(bloomPath, "#define PASS_DOWNSAMPLE"))
    {
        return false;
    }
    if (!upsampleShader.loadCompute(bloomPath, "#define PASS_UPSAMPLE"))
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
    if (sourceWidth == width && sourceHeight == height && !mips.empty())
    {
        return true;
    }

    destroyMips();
    sourceWidth = width;
    sourceHeight = height;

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
        mips.push_back({tex, mipW, mipH});

        mipW = std::max(1u, mipW / 2u);
        mipH = std::max(1u, mipH / 2u);
    }
    glBindTexture(GL_TEXTURE_2D, 0);
    return !mips.empty();
}

void BloomPass::destroyMips()
{
    for (const BloomMip &mip : mips)
    {
        if (mip.texture != 0)
        {
            glDeleteTextures(1, &mip.texture);
        }
    }
    mips.clear();
    sourceWidth = 0;
    sourceHeight = 0;
}

GLuint BloomPass::execute(RenderContext &ctx, const RenderScene &scene, const RenderView &view)
{
    const auto &env = scene.environment;
    if (!env.glowEnabled || env.glowIntensity <= 0.0f || view.width < 2 || view.height < 2)
    {
        return 0;
    }

    if (!ensureMips(view.width, view.height))
    {
        return 0;
    }

    const GLuint hdrTex = ctx.getSceneFramebuffer().getColorTexture();
    if (hdrTex == 0)
    {
        return 0;
    }

    downsampleShader.use();
    downsampleShader.setInt("uSrcTex", 0);
    downsampleShader.setFloat("uThreshold", std::max(env.glowThreshold, 0.0f));
    downsampleShader.setFloat("uSoftKnee", std::clamp(env.glowSoftKnee, 0.0f, 1.0f));

    GLuint srcTex = hdrTex;
    unsigned int srcW = view.width;
    unsigned int srcH = view.height;

    for (std::size_t i = 0; i < mips.size(); ++i)
    {
        const BloomMip &dst = mips[i];
        downsampleShader.setInt("uMipLevel", static_cast<int>(i));
        downsampleShader.setVec2("uDstSize", glm::vec2(static_cast<float>(dst.width), static_cast<float>(dst.height)));
        downsampleShader.setVec2("uSrcTexelSize",
                                  glm::vec2(1.0f / static_cast<float>(srcW), 1.0f / static_cast<float>(srcH)));

        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, srcTex);
        glBindImageTexture(0, dst.texture, 0, GL_FALSE, 0, GL_WRITE_ONLY, GL_RGBA16F);

        const GLuint groupsX = (dst.width + 7u) / 8u;
        const GLuint groupsY = (dst.height + 7u) / 8u;
        downsampleShader.dispatch(groupsX, groupsY, 1);
        glMemoryBarrier(GL_SHADER_IMAGE_ACCESS_BARRIER_BIT | GL_TEXTURE_FETCH_BARRIER_BIT);

        srcTex = dst.texture;
        srcW = dst.width;
        srcH = dst.height;
    }

    upsampleShader.use();
    upsampleShader.setInt("uSrcTex", 0);
    upsampleShader.setFloat("uFilterRadius", 1.0f);

    for (std::size_t i = mips.size() - 1; i > 0; --i)
    {
        const BloomMip &src = mips[i];
        const BloomMip &dst = mips[i - 1];

        upsampleShader.setVec2("uDstSize", glm::vec2(static_cast<float>(dst.width), static_cast<float>(dst.height)));
        upsampleShader.setVec2("uSrcTexelSize",
                                glm::vec2(1.0f / static_cast<float>(src.width), 1.0f / static_cast<float>(src.height)));

        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, src.texture);
        glBindImageTexture(0, dst.texture, 0, GL_FALSE, 0, GL_READ_WRITE, GL_RGBA16F);

        const GLuint groupsX = (dst.width + 7u) / 8u;
        const GLuint groupsY = (dst.height + 7u) / 8u;
        upsampleShader.dispatch(groupsX, groupsY, 1);
        glMemoryBarrier(GL_SHADER_IMAGE_ACCESS_BARRIER_BIT | GL_TEXTURE_FETCH_BARRIER_BIT);
    }

    glBindImageTexture(0, 0, 0, GL_FALSE, 0, GL_READ_ONLY, GL_RGBA16F);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, 0);

    return mips[0].texture;
}

void BloomPass::shutdown()
{
    destroyMips();
    downsampleShader.destroy();
    upsampleShader.destroy();
}

// <<<< PostProcessPass >>>>

bool PostProcessPass::init(RenderContext &ctx)
{
    if (!postProcessShader.load(ctx.engineResourcePath("shaders/post/postprocess.glsl")))
    {
        return false;
    }

    postProcessShader.use();
    postProcessShader.setInt("uHdrScene", 0);
    postProcessShader.setInt("uBloomTex", 1);
    return true;
}

void PostProcessPass::execute(RenderContext &ctx, const RenderScene &scene, const RenderView &, GLuint bloomTexture)
{
    ctx.getOutputFramebuffer().bind();

    glDisable(GL_DEPTH_TEST);
    glDepthMask(GL_FALSE);
    glDisable(GL_CULL_FACE);
    glDisable(GL_BLEND);
    glDisable(GL_STENCIL_TEST);

    postProcessShader.use();
    postProcessShader.setInt("uTonemapMode", static_cast<int>(scene.environment.tonemapMode));
    postProcessShader.setFloat("uExposure", std::max(scene.environment.tonemapExposure, 0.0f));
    postProcessShader.setFloat("uWhitePoint", std::max(scene.environment.tonemapWhitePoint, 1.0f));
    postProcessShader.setInt("uColorCorrectionEnabled", scene.environment.colorCorrectionEnabled ? 1 : 0);
    postProcessShader.setFloat("uBrightness", std::max(scene.environment.colorBrightness, 0.0f));
    postProcessShader.setFloat("uContrast", std::max(scene.environment.colorContrast, 0.0f));
    postProcessShader.setFloat("uSaturation", std::max(scene.environment.colorSaturation, 0.0f));
    postProcessShader.setVec3("uColorTint", glm::max(scene.environment.colorTint, glm::vec3(0.0f)));

    const float bloomIntensity = (bloomTexture != 0 && scene.environment.glowEnabled) ? std::max(scene.environment.glowIntensity, 0.0f ) : 0.0f;
    postProcessShader.setFloat("uBloomIntensity", bloomIntensity);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, ctx.getSceneFramebuffer().getColorTexture());
    glActiveTexture(GL_TEXTURE1);
    glBindTexture(GL_TEXTURE_2D, bloomIntensity > 0.0f ? bloomTexture : ctx.getDefaultWhiteTexture());

    ctx.drawFullscreenTriangle();
    glActiveTexture(GL_TEXTURE1);
    glBindTexture(GL_TEXTURE_2D, 0);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, 0);

    // Carry scene depth/stencil into output target for editor grid, preview, and outlines.
    ctx.getSceneFramebuffer().blitDepthStencilTo(ctx.getOutputFramebuffer());
    ctx.getOutputFramebuffer().bind();

    glEnable(GL_DEPTH_TEST);
    glDepthMask(GL_TRUE);
    glEnable(GL_CULL_FACE);
}

void PostProcessPass::shutdown()
{
    postProcessShader.destroy();
}

// <<<< SmaaPass >>>>

bool SmaaPass::init(RenderContext &ctx)
{
    const std::string smaaPath = ctx.engineResourcePath("shaders/post/smaa.glsl");
    if (!edgeShader.load(smaaPath, "#define PASS_EDGES") ||
        !weightShader.load(smaaPath, "#define PASS_WEIGHTS") ||
        !blendShader.load(smaaPath, "#define PASS_BLEND"))
    {
        return false;
    }

    edgeShader.use();
    edgeShader.setInt("uColorTex", 0);

    weightShader.use();
    weightShader.setInt("uEdgesTex", 0);
    weightShader.setInt("uAreaTex", 1);
    weightShader.setInt("uSearchTex", 2);

    blendShader.use();
    blendShader.setInt("uColorTex", 0);
    blendShader.setInt("uBlendTex", 1);

    loadLuts(ctx);
    return true;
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
    glGenTextures(1, &areaTex);
    glBindTexture(GL_TEXTURE_2D, areaTex);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RG8, 160, 560, 0, GL_RG, GL_UNSIGNED_BYTE, areaData.data());
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);

    const auto searchData = readBinaryLut("luts/smaa_search.bin", 64u * 16u);
    glGenTextures(1, &searchTex);
    glBindTexture(GL_TEXTURE_2D, searchTex);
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
    const auto ensureBuffer = [&](Framebuffer &fb, GLenum format) {
        return fb.getFbo() == 0 ? fb.create(width, height, format, false) : fb.resize(width, height);
    };
    if (!ensureBuffer(edgesBuffer, GL_RG8) || !ensureBuffer(blendBuffer, GL_RGBA8) ||
        !ensureBuffer(colorCopyBuffer, GL_RGBA8))
    {
        destroyTargets();
        return false;
    }
    return true;
}

void SmaaPass::destroyTargets()
{
    edgesBuffer.destroy();
    blendBuffer.destroy();
    colorCopyBuffer.destroy();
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

    // Copy outputFramebuffer color into colorCopyBuffer (leaves depth/stencil intact).
    glBindFramebuffer(GL_READ_FRAMEBUFFER, ctx.getOutputFramebuffer().getFbo());
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, colorCopyBuffer.getFbo());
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

    // 1. Edge Detection
    edgesBuffer.bind();
    glClearColor(0.0f, 0.0f, 0.0f, 0.0f);
    glClear(GL_COLOR_BUFFER_BIT);
    edgeShader.use();
    edgeShader.setVec4("uRtMetrics", rtMetrics);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, colorCopyBuffer.getColorTexture());
    ctx.drawFullscreenTriangle();

    // 2. Blending Weight Calculation
    blendBuffer.bind();
    glClearColor(0.0f, 0.0f, 0.0f, 0.0f);
    glClear(GL_COLOR_BUFFER_BIT);
    weightShader.use();
    weightShader.setVec4("uRtMetrics", rtMetrics);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, edgesBuffer.getColorTexture());
    glActiveTexture(GL_TEXTURE1);
    glBindTexture(GL_TEXTURE_2D, areaTex);
    glActiveTexture(GL_TEXTURE2);
    glBindTexture(GL_TEXTURE_2D, searchTex);
    ctx.drawFullscreenTriangle();

    // 3. Neighborhood Blending back into outputFramebuffer (preserving depth/stencil)
    ctx.getOutputFramebuffer().bind();
    blendShader.use();
    blendShader.setVec4("uRtMetrics", rtMetrics);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, colorCopyBuffer.getColorTexture());
    glActiveTexture(GL_TEXTURE1);
    glBindTexture(GL_TEXTURE_2D, blendBuffer.getColorTexture());
    ctx.drawFullscreenTriangle();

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
    if (areaTex != 0)
    {
        glDeleteTextures(1, &areaTex);
        areaTex = 0;
    }
    if (searchTex != 0)
    {
        glDeleteTextures(1, &searchTex);
        searchTex = 0;
    }
    edgeShader.destroy();
    weightShader.destroy();
    blendShader.destroy();
}

// <<<< EditorScenePass >>>>

bool EditorScenePass::init(RenderContext &ctx)
{
    gridShader.load(ctx.engineResourcePath("shaders/editor/grid.glsl"));
    return true;
}

void EditorScenePass::execute(RenderContext &ctx, const RenderScene &scene, const RenderView &view, Shader &outlineShader)
{
    if (view.gridVisible && gridShader.getId() != 0)
    {
        glEnable(GL_DEPTH_TEST);
        glDepthFunc(GL_LESS);
        glDepthMask(GL_FALSE);
        glDisable(GL_CULL_FACE);
        glEnable(GL_BLEND);
        glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);

        gridShader.use();
        gridShader.setMat4("inverseViewProjection", view.inverseViewProjection);
        gridShader.setFloat("baseSpacing", std::max(view.gridSpacing, 0.0001f));
        gridShader.setFloat("farDistance", view.farPlane);
        ctx.drawFullscreenTriangle();

        glDisable(GL_BLEND);
        glEnable(GL_CULL_FACE);
        glDepthMask(GL_TRUE);
    }

    if (scene.preview.model && outlineShader.getId() != 0)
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

        outlineShader.use();
        outlineShader.setVec3("outlineColor", glm::vec3(0.25f, 0.72f, 1.0f));
        outlineShader.setVec3("clipOffset", glm::vec3(0.0f));
        outlineShader.setMat4("mvp", glm::translate(view.viewProjection, scene.preview.position));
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
    gridShader.destroy();
}

// <<<< DebugLinePass >>>>

bool DebugLinePass::init(RenderContext &ctx)
{
    lineShader.load(ctx.engineResourcePath("shaders/editor/editor_primitives.glsl"), "#define PASS_DEBUG_LINE");
    glGenVertexArrays(1, &lineVAO);
    glGenBuffers(1, &lineVBO);
    glBindVertexArray(lineVAO);
    glBindBuffer(GL_ARRAY_BUFFER, lineVBO);
    glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(sizeof(DebugVertex) * 1000), nullptr, GL_DYNAMIC_DRAW);
    lineVboCapacity = static_cast<GLsizeiptr>(sizeof(DebugVertex) * 1000);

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
        if (lineShader.getId() != 0 && lineVAO != 0)
        {
            glDisable(GL_DEPTH_TEST);
            lineShader.use();
            lineShader.setMat4("projection", view.projection);
            lineShader.setMat4("view", view.view);

            glBindVertexArray(lineVAO);
            glBindBuffer(GL_ARRAY_BUFFER, lineVBO);
            const auto bytes = static_cast<GLsizeiptr>(debugLines.size() * sizeof(DebugVertex));
            if (bytes > lineVboCapacity)
            {
                glBufferData(GL_ARRAY_BUFFER, bytes, debugLines.data(), GL_DYNAMIC_DRAW);
                lineVboCapacity = bytes;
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
    lineShader.destroy();
    if (lineVAO != 0)
    {
        glDeleteVertexArrays(1, &lineVAO);
        lineVAO = 0;
    }
    if (lineVBO != 0)
    {
        glDeleteBuffers(1, &lineVBO);
        lineVBO = 0;
    }
    lineVboCapacity = 0;
}

// <<<< EditorOverlayPass >>>>

bool EditorOverlayPass::init(RenderContext &ctx)
{
    const std::string primsPath = ctx.engineResourcePath("shaders/editor/editor_primitives.glsl");
    outlineShader.load(primsPath, "#define PASS_OUTLINE");

    if (overlayShader.load(primsPath, "#define PASS_OVERLAY"))
    {
        glGenVertexArrays(1, &overlayVAO);
        glGenBuffers(1, &overlayVBO);
        glBindVertexArray(overlayVAO);
        glBindBuffer(GL_ARRAY_BUFFER, overlayVBO);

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

    if (billboardShader.load(ctx.engineResourcePath("shaders/editor/editor_primitives.glsl"), "#define PASS_GIZMO_BILLBOARD"))
    {
        billboardShader.use();
        billboardShader.setInt("uIconAtlas", 0);
        lightGizmoAtlas.load(ctx.engineResourcePath("images/light_gizmos.png"));

        glGenVertexArrays(1, &billboardVAO);
        glGenBuffers(1, &billboardVBO);
        glBindVertexArray(billboardVAO);
        glBindBuffer(GL_ARRAY_BUFFER, billboardVBO);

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
    if (icons.empty() || billboardVAO == 0 || billboardShader.getId() == 0 || lightGizmoAtlas.getID() == 0)
    {
        return;
    }

    const glm::vec3 camRight{view.view[0][0], view.view[1][0], view.view[2][0]};
    const glm::vec3 camUp{view.view[0][1], view.view[1][1], view.view[2][1]};

    billboardOrder.clear();
    billboardOrder.reserve(icons.size());
    for (std::size_t i = 0; i < icons.size(); ++i)
    {
        const glm::vec3 d = icons[i].position - view.cameraPosition;
        billboardOrder.emplace_back(glm::dot(d, d), i);
    }
    std::sort(billboardOrder.begin(),
              billboardOrder.end(),
              [](const auto &a, const auto &b) { return a.first > b.first; });

    billboardVertices.clear();
    billboardVertices.reserve(icons.size() * 6);

    for (const auto &[distSq, idx] : billboardOrder)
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

        billboardVertices.push_back({bl, {u0, 0.0f}, icon.color});
        billboardVertices.push_back({br, {u1, 0.0f}, icon.color});
        billboardVertices.push_back({tr, {u1, 1.0f}, icon.color});
        billboardVertices.push_back({bl, {u0, 0.0f}, icon.color});
        billboardVertices.push_back({tr, {u1, 1.0f}, icon.color});
        billboardVertices.push_back({tl, {u0, 1.0f}, icon.color});
    }

    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_LESS);
    glDepthMask(GL_FALSE);
    glDisable(GL_CULL_FACE);
    glEnable(GL_BLEND);
    glBlendEquation(GL_FUNC_ADD);
    glBlendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ONE, GL_ONE_MINUS_SRC_ALPHA);

    billboardShader.use();
    billboardShader.setMat4("viewProjection", view.viewProjection);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, lightGizmoAtlas.getID());

    glBindVertexArray(billboardVAO);
    glBindBuffer(GL_ARRAY_BUFFER, billboardVBO);
    const auto bytes = static_cast<GLsizeiptr>(billboardVertices.size() * sizeof(BillboardVertex));
    if (bytes > billboardVboCapacity)
    {
        glBufferData(GL_ARRAY_BUFFER, bytes, billboardVertices.data(), GL_STREAM_DRAW);
        billboardVboCapacity = bytes;
    }
    else
    {
        glBufferSubData(GL_ARRAY_BUFFER, 0, bytes, billboardVertices.data());
    }

    glDrawArrays(GL_TRIANGLES, 0, static_cast<GLsizei>(billboardVertices.size()));

    glBindVertexArray(0);
    glBindBuffer(GL_ARRAY_BUFFER, 0);
    glBindTexture(GL_TEXTURE_2D, 0);
    glDisable(GL_BLEND);
    glEnable(GL_CULL_FACE);
    glDepthMask(GL_TRUE);
}

void EditorOverlayPass::drawOutlines(const RenderScene &scene, const RenderView &view)
{
    outlineRenderables.clear();
    if (scene.outlineTargets.empty() || outlineShader.getId() == 0 || view.width == 0 || view.height == 0)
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
            outlineRenderables.push_back(&renderable);
        }
    }
    if (outlineRenderables.empty())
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

    outlineShader.use();
    outlineShader.setVec3("outlineColor", glm::vec3(1.0f, 0.45f, 0.0f));

    const auto drawSelected = [&]() {
        for (const Renderable *renderable : outlineRenderables)
        {
            glFrontFace(glm::determinant(glm::mat3(renderable->modelMatrix)) < 0.0f ? GL_CW : GL_CCW);
            outlineShader.setMat4("mvp", view.viewProjection * renderable->modelMatrix);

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
    outlineShader.setVec3("clipOffset", glm::vec3(0.0f));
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
        outlineShader.setVec3("clipOffset", glm::vec3(offset * pixelOffset, 0.0f));
        drawSelected();
    }

    glStencilMask(0xFF);
    glDisable(GL_STENCIL_TEST);
    glDepthMask(GL_TRUE);
    glDepthFunc(GL_LESS);
}

void EditorOverlayPass::drawOverlayTriangles(std::span<const OverlayVertex> vertices, const RenderView &view)
{
    if (vertices.empty() || overlayVAO == 0 || overlayShader.getId() == 0)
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

    overlayShader.use();
    overlayShader.setMat4("viewProjection", view.viewProjection);
    glBindVertexArray(overlayVAO);
    glBindBuffer(GL_ARRAY_BUFFER, overlayVBO);

    const auto bytes = static_cast<GLsizeiptr>(vertices.size_bytes());
    if (bytes > overlayVboCapacity)
    {
        glBufferData(GL_ARRAY_BUFFER, bytes, vertices.data(), GL_STREAM_DRAW);
        overlayVboCapacity = bytes;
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
    outlineShader.destroy();
    overlayShader.destroy();
    if (overlayVAO != 0)
    {
        glDeleteVertexArrays(1, &overlayVAO);
        overlayVAO = 0;
    }
    if (overlayVBO != 0)
    {
        glDeleteBuffers(1, &overlayVBO);
        overlayVBO = 0;
    }
    billboardShader.destroy();
    lightGizmoAtlas.destroy();
    if (billboardVAO != 0)
    {
        glDeleteVertexArrays(1, &billboardVAO);
        billboardVAO = 0;
    }
    if (billboardVBO != 0)
    {
        glDeleteBuffers(1, &billboardVBO);
        billboardVBO = 0;
    }
    overlayVboCapacity = 0;
    billboardVboCapacity = 0;
    billboardOrder.clear();
    billboardVertices.clear();
    outlineRenderables.clear();
}
} // namespace Cthulhu::Rendering