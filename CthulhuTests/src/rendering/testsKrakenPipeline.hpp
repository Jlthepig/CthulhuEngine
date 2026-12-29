#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include <ext/matrix_clip_space.hpp>
#include <ext/matrix_transform.hpp>

#include "../testCommon.hpp"
#include "assetType.hpp"
#include "krakenPipeline.hpp"
#include "model.hpp"
#include "pathEncoding.hpp"
#include "renderContext.hpp"
#include "session.hpp"

namespace Cthulhu::Validation
{
namespace
{
class MockRenderPass final : public Rendering::RenderPass
{
  public:
    MockRenderPass(std::string passName, std::vector<std::string> &trace, bool failInit = false)
        : name_(std::move(passName)), trace_(trace), failInit_(failInit)
    {
    }

    [[nodiscard]] std::string_view name() const noexcept override
    {
        return name_;
    }

    bool init(Rendering::RenderContext &) override
    {
        trace_.push_back("init:" + name_);
        return !failInit_;
    }

    void execute(Rendering::RenderContext &, const Rendering::RenderScene &, const Rendering::RenderView &) override
    {
        trace_.push_back("exec:" + name_);
    }

    void shutdown() override
    {
        trace_.push_back("shutdown:" + name_);
    }

  private:
    std::string name_;
    std::vector<std::string> &trace_;
    bool failInit_ = false;
};
} // namespace

inline void validateKrakenPipeline(Engine &engine, Results &r)
{
    // KP1: Registration, null guard, lookup, indexing.
    {
        std::vector<std::string> trace;
        Rendering::KrakenPipeline pipeline;
        pipeline.addPass(nullptr);
        pipeline.addPass(std::make_unique<MockRenderPass>("First", trace));
        pipeline.addPass(std::make_unique<MockRenderPass>("Second", trace));

        check(r,
              pipeline.passCount() == 2 && pipeline.passAt(0) != nullptr && pipeline.passAt(0)->name() == "First" &&
                  pipeline.passAt(1) != nullptr && pipeline.passAt(1)->name() == "Second" &&
                  pipeline.passAt(2) == nullptr && pipeline.findPass("Second") == pipeline.passAt(1) &&
                  pipeline.findPass("Missing") == nullptr,
              "KP1 pipeline registration, lookup, and bounds checks");
    }

    // KP2: Init order, execute order, enable/disable toggle.
    {
        std::vector<std::string> trace;
        Rendering::KrakenPipeline pipeline;
        Rendering::RenderContext dummyCtx;
        Rendering::RenderScene dummyScene{};
        Rendering::RenderView dummyView{};

        pipeline.addPass(std::make_unique<MockRenderPass>("Alpha", trace));
        pipeline.addPass(std::make_unique<MockRenderPass>("Beta", trace));
        pipeline.addPass(std::make_unique<MockRenderPass>("Gamma", trace));

        const bool inited = pipeline.init(dummyCtx);
        pipeline.execute(dummyCtx, dummyScene, dummyView);

        pipeline.findPass("Beta")->setEnabled(false);
        pipeline.execute(dummyCtx, dummyScene, dummyView);

        pipeline.findPass("Beta")->setEnabled(true);
        pipeline.execute(dummyCtx, dummyScene, dummyView);

        const std::vector<std::string> expected = {
            "init:Alpha", "init:Beta",  "init:Gamma",
            "exec:Alpha", "exec:Beta",  "exec:Gamma",
            "exec:Alpha", "exec:Gamma",
            "exec:Alpha", "exec:Beta",  "exec:Gamma",
        };
        check(r, inited && pipeline.isInitialized() && trace == expected, "KP2 init order, execute order, and pass toggle");

        // KP4: Reverse-order shutdown and idempotence.
        trace.clear();
        pipeline.shutdown();
        pipeline.shutdown();
        const std::vector<std::string> expectedShutdown = {"shutdown:Gamma", "shutdown:Beta", "shutdown:Alpha"};
        check(r,
              !pipeline.isInitialized() && pipeline.passCount() == 0 && trace == expectedShutdown,
              "KP4 reverse-order idempotent shutdown");
    }

    // KP3: Init failure rolls back only previously initialized passes in reverse order.
    {
        std::vector<std::string> trace;
        Rendering::KrakenPipeline pipeline;
        Rendering::RenderContext dummyCtx;

        pipeline.addPass(std::make_unique<MockRenderPass>("One", trace));
        pipeline.addPass(std::make_unique<MockRenderPass>("Two", trace));
        pipeline.addPass(std::make_unique<MockRenderPass>("Three", trace, true));
        pipeline.addPass(std::make_unique<MockRenderPass>("Four", trace));

        const bool inited = pipeline.init(dummyCtx);
        const std::vector<std::string> expected = {
            "init:One",
            "init:Two",
            "init:Three",
            "shutdown:Two",
            "shutdown:One",
        };
        check(r, !inited && !pipeline.isInitialized() && trace == expected, "KP3 init failure rolls back initialized passes");
    }

    // KP5: RenderView::updateDerived and transformAABB.
    {
        Rendering::RenderView view{};
        view.cameraPosition = glm::vec3(0.0f, 0.0f, 5.0f);
        view.view = glm::lookAt(view.cameraPosition, glm::vec3(0.0f), glm::vec3(0.0f, 1.0f, 0.0f));
        view.projection = glm::perspective(glm::radians(60.0f), 16.0f / 9.0f, 0.1f, 100.0f);
        view.updateDerived();

        const glm::mat4 identityCheck = view.viewProjection * view.inverseViewProjection;
        const bool inverseOk = std::abs(identityCheck[0][0] - 1.0f) < 1e-4f &&
                               std::abs(identityCheck[3][3] - 1.0f) < 1e-4f &&
                               std::abs(identityCheck[0][3]) < 1e-4f;
        const bool frustumInFront = view.frustum.testAABB(glm::vec3(-0.5f), glm::vec3(0.5f));
        const bool frustumBehind = view.frustum.testAABB(glm::vec3(-0.5f, -0.5f, 10.0f), glm::vec3(0.5f, 0.5f, 12.0f));

        const glm::mat4 transform =
            glm::scale(glm::translate(glm::mat4(1.0f), glm::vec3(10.0f, -2.0f, 3.0f)), glm::vec3(-2.0f, 3.0f, 1.0f));
        const Scene::AABB worldBox = Rendering::transformAABB({glm::vec3(-1.0f), glm::vec3(1.0f)}, transform);
        const bool aabbOk = std::abs(worldBox.min.x - 8.0f) < 1e-4f && std::abs(worldBox.max.x - 12.0f) < 1e-4f &&
                            std::abs(worldBox.min.y - (-5.0f)) < 1e-4f && std::abs(worldBox.max.y - 1.0f) < 1e-4f &&
                            std::abs(worldBox.min.z - 2.0f) < 1e-4f && std::abs(worldBox.max.z - 4.0f) < 1e-4f;

        check(r, inverseOk && frustumInFront && !frustumBehind && aabbOk, "KP5 RenderView derived matrices, frustum, and transformAABB");
    }

    // KP6: Live Renderer uses KrakenPipeline with the 16 expected passes in order.
    {
        const auto &livePipeline = engine.getRenderer().getPipeline();
        const std::vector<std::string_view> expectedPasses = {
            "ShadowPass",
            "DepthPrepass",
            "TileLightCullPass",
            "AmbientOcclusionPass",
            "SsrPass",
            "ForwardGeometryPass",
            "SkyboxPass",
            "ForwardTransparentPass",
            "ViewmodelPass",
            "BloomPass",
            "PostProcessPass",
            "SmaaPass",
            "EditorScenePass",
            "DebugLinePass",
            "EditorOverlayPass",
            "PresentPass",
        };
        bool orderMatches = livePipeline.isInitialized() && livePipeline.passCount() == expectedPasses.size();
        for (std::size_t i = 0; orderMatches && i < expectedPasses.size(); ++i)
        {
            const auto *pass = livePipeline.passAt(i);
            orderMatches = (pass != nullptr && pass->name() == expectedPasses[i] && pass->isEnabled());
        }
        check(r, orderMatches, "KP6 live Renderer KrakenPipeline passes match expected order");
    }

    // KP7: HDR GL_RGBA16F framebuffer + sampleable GL_DEPTH24_STENCIL8 texture + resize preservation.
    {
        Rendering::Framebuffer hdr;
        const bool badZero = !hdr.create(0, 32);
        const bool created = hdr.create(64, 32);
        GLint colorFmt = 0;
        GLint depthFmt = 0;
        GLint depthW = 0;
        GLint depthH = 0;
        if (created)
        {
            glBindTexture(GL_TEXTURE_2D, hdr.getColorTexture());
            glGetTexLevelParameteriv(GL_TEXTURE_2D, 0, GL_TEXTURE_INTERNAL_FORMAT, &colorFmt);
            glBindTexture(GL_TEXTURE_2D, hdr.getDepthTexture());
            glGetTexLevelParameteriv(GL_TEXTURE_2D, 0, GL_TEXTURE_INTERNAL_FORMAT, &depthFmt);
            glGetTexLevelParameteriv(GL_TEXTURE_2D, 0, GL_TEXTURE_WIDTH, &depthW);
            glGetTexLevelParameteriv(GL_TEXTURE_2D, 0, GL_TEXTURE_HEIGHT, &depthH);
            glBindTexture(GL_TEXTURE_2D, 0);
        }
        const bool resized = created && hdr.resize(128, 64);
        GLint resizedColorFmt = 0;
        GLint resizedDepthW = 0;
        GLint resizedDepthH = 0;
        if (resized)
        {
            glBindTexture(GL_TEXTURE_2D, hdr.getColorTexture());
            glGetTexLevelParameteriv(GL_TEXTURE_2D, 0, GL_TEXTURE_INTERNAL_FORMAT, &resizedColorFmt);
            glBindTexture(GL_TEXTURE_2D, hdr.getDepthTexture());
            glGetTexLevelParameteriv(GL_TEXTURE_2D, 0, GL_TEXTURE_WIDTH, &resizedDepthW);
            glGetTexLevelParameteriv(GL_TEXTURE_2D, 0, GL_TEXTURE_HEIGHT, &resizedDepthH);
            glBindTexture(GL_TEXTURE_2D, 0);
        }
        const bool hdrValid = badZero && created && hdr.getColorFormat() == GL_RGBA16F &&
                              hdr.getColorTexture() != 0 && hdr.getDepthTexture() != 0 &&
                              colorFmt == GL_RGBA16F && depthFmt == GL_DEPTH24_STENCIL8 &&
                              depthW == 64 && depthH == 32 && resized && resizedColorFmt == GL_RGBA16F &&
                              resizedDepthW == 128 && resizedDepthH == 64;
        hdr.destroy();
        Rendering::Framebuffer ldr;
        const bool ldrCreated = ldr.create(32, 32, GL_RGBA8, false);
        const bool ldrValid = ldrCreated && ldr.getColorFormat() == GL_RGBA8 && ldr.getDepthTexture() == 0;
        ldr.destroy();
        check(r,
              hdrValid && ldrValid && hdr.getColorTexture() == 0 && hdr.getDepthTexture() == 0 && hdr.getWidth() == 0,
              "KP7 HDR RGBA16F + sampleable DEPTH24_STENCIL8 framebuffer & resize");
    }

    // KP8: Shader::loadCompute compiles, dispatches on GPU, and writes SSBO data.
    {
        const auto *project = engine.getProject();
        const auto compPath = project ? project->resolveResourcePath("res://.cthulhu/validation_compute.comp")
                                      : std::nullopt;
        bool computeOk = false;
        if (compPath)
        {
            {
                std::ofstream out(*compPath, std::ios::trunc);
                out << "#version 430 core\n"
                    << "layout(local_size_x = 16, local_size_y = 1, local_size_z = 1) in;\n"
                    << "layout(std430, binding = 0) buffer OutBuf { uint values[]; };\n"
                    << "void main() {\n"
                    << "    uint idx = gl_GlobalInvocationID.x;\n"
                    << "    values[idx] = idx * 3u + 7u;\n"
                    << "}\n";
            }
            Rendering::Shader missingShader;
            const bool rejectedMissing = !missingShader.loadCompute(Utils::pathToUtf8(compPath->parent_path() / "missing.comp"));
            Rendering::Shader computeShader;
            const bool loaded = computeShader.loadCompute(Utils::pathToUtf8(*compPath));
            const bool rejectedReload = loaded && !computeShader.loadCompute(Utils::pathToUtf8(*compPath));
            GLuint ssbo = 0;
            std::array<std::uint32_t, 16> readback{};
            if (loaded)
            {
                glGenBuffers(1, &ssbo);
                glBindBuffer(GL_SHADER_STORAGE_BUFFER, ssbo);
                glBufferData(GL_SHADER_STORAGE_BUFFER, static_cast<GLsizeiptr>(sizeof(readback)), readback.data(), GL_DYNAMIC_READ);
                glBindBufferBase(GL_SHADER_STORAGE_BUFFER, 0, ssbo);
                computeShader.use();
                computeShader.dispatch(1, 1, 1);
                glMemoryBarrier(GL_SHADER_STORAGE_BARRIER_BIT);
                glGetBufferSubData(GL_SHADER_STORAGE_BUFFER, 0, static_cast<GLsizeiptr>(sizeof(readback)), readback.data());
                glBindBufferBase(GL_SHADER_STORAGE_BUFFER, 0, 0);
                glBindBuffer(GL_SHADER_STORAGE_BUFFER, 0);
                glUseProgram(0);
                glDeleteBuffers(1, &ssbo);
            }
            computeShader.destroy();
            const bool destroyedClean = computeShader.getId() == 0;
            bool valuesMatch = loaded;
            for (std::uint32_t i = 0; valuesMatch && i < readback.size(); ++i)
            {
                valuesMatch = (readback[i] == i * 3u + 7u);
            }
            computeOk = rejectedMissing && loaded && rejectedReload && valuesMatch && destroyedClean;
            std::error_code ec;
            std::filesystem::remove(*compPath, ec);
        }
        check(r, computeOk, "KP8 Shader::loadCompute GPU dispatch & SSBO readback");
    }

    // KP9: HDR target preserves radiance > 1.0 without [0, 1] clamping.
    {
        Rendering::Framebuffer hdr;
        bool unclamped = false;
        if (hdr.create(4, 4, GL_RGBA16F, false))
        {
            hdr.bind();
            glClearColor(4.5f, 2.25f, 0.5f, 1.0f);
            glClear(GL_COLOR_BUFFER_BIT);
            float pixel[4]{};
            glReadPixels(0, 0, 1, 1, GL_RGBA, GL_FLOAT, pixel);
            hdr.unbind();
            glClearColor(0.0f, 0.0f, 0.0f, 1.0f);
            unclamped = std::abs(pixel[0] - 4.5f) < 0.05f && std::abs(pixel[1] - 2.25f) < 0.05f;
        }
        hdr.destroy();
        check(r, unclamped, "KP9 HDR RGBA16F preserves values above 1.0");
    }

    // KP10: DepthPrepass populates GL_RGBA16F view-space normals + depth and supports fallback when disabled.
    {
        const auto &liveCtx = engine.getRenderer().getContext();
        GLint normalFmt = 0;
        if (liveCtx.getViewNormalTexture() != 0)
        {
            glBindTexture(GL_TEXTURE_2D, liveCtx.getViewNormalTexture());
            glGetTexLevelParameteriv(GL_TEXTURE_2D, 0, GL_TEXTURE_INTERNAL_FORMAT, &normalFmt);
            glBindTexture(GL_TEXTURE_2D, 0);
        }
        engine.refreshSceneTransforms();
        engine.render();
        const bool prepassRan =
            liveCtx.depthPrepassCompleted() && liveCtx.getPrepassFbo() != 0 && normalFmt == GL_RGBA16F;
        bool validNormalFound = false;
        const unsigned int w = liveCtx.sceneFramebuffer().getWidth();
        const unsigned int h = liveCtx.sceneFramebuffer().getHeight();
        if (prepassRan && w > 0 && h > 0)
        {
            std::vector<float> normalPixels(static_cast<std::size_t>(w) * h * 4, 0.0f);
            glBindFramebuffer(GL_READ_FRAMEBUFFER, liveCtx.getPrepassFbo());
            glReadPixels(0,
                         0,
                         static_cast<GLsizei>(w),
                         static_cast<GLsizei>(h),
                         GL_RGBA,
                         GL_FLOAT,
                         normalPixels.data());
            glBindFramebuffer(GL_READ_FRAMEBUFFER, 0);
            for (std::size_t i = 0; i + 3 < normalPixels.size(); i += 4)
            {
                const float nx = normalPixels[i + 0];
                const float ny = normalPixels[i + 1];
                const float nz = normalPixels[i + 2];
                const float rough = normalPixels[i + 3];
                const float len = std::sqrt(nx * nx + ny * ny + nz * nz);
                if (len > 0.9f && len < 1.1f && rough >= 0.039f && rough <= 1.01f)
                {
                    validNormalFound = true;
                    break;
                }
            }
        }
        auto *prepass = engine.getRenderer().getPipeline().findPass("DepthPrepass");
        bool fallbackOk = false;
        if (prepass)
        {
            prepass->setEnabled(false);
            engine.render();
            fallbackOk = !liveCtx.depthPrepassCompleted();
            prepass->setEnabled(true);
            engine.render();
            fallbackOk = fallbackOk && liveCtx.depthPrepassCompleted();
        }
        check(r,
              prepassRan && validNormalFound && fallbackOk,
              "KP10 DepthPrepass writes GL_RGBA16F view-space normals/roughness & supports fallback");
    }

    // KP11: buildRenderQueues frustum-culls, sorts Opaque front-to-back, and sorts Transparent back-to-front.
    {
        Rendering::RenderView view{};
        view.cameraPosition = glm::vec3(0.0f, 0.0f, 0.0f);
        view.view = glm::lookAt(view.cameraPosition,
                                glm::vec3(0.0f, 0.0f, -1.0f),
                                glm::vec3(0.0f, 1.0f, 0.0f));
        view.projection = glm::perspective(glm::radians(60.0f), 16.0f / 9.0f, 0.1f, 100.0f);
        view.updateDerived();
        auto makeDummyModel = [](Rendering::AlphaMode mode, bool doubleSided) {
            Rendering::Model m;
            Rendering::Material mat{};
            mat.alphaMode = mode;
            mat.doubleSided = doubleSided;
            m.materials.push_back(mat);
            Rendering::Mesh mesh;
            mesh.materialIndex = 0;
            m.meshes.push_back(std::move(mesh));
            return m;
        };
        Rendering::Model mOpaqueNear = makeDummyModel(Rendering::AlphaMode::Opaque, false);
        Rendering::Model mOpaqueFar = makeDummyModel(Rendering::AlphaMode::Opaque, false);
        Rendering::Model mMaskedMid = makeDummyModel(Rendering::AlphaMode::Mask, true);
        Rendering::Model mBlendNear = makeDummyModel(Rendering::AlphaMode::Blend, false);
        Rendering::Model mBlendFar = makeDummyModel(Rendering::AlphaMode::Blend, true);
        Rendering::Model mBehindCam = makeDummyModel(Rendering::AlphaMode::Opaque, false);
        auto makeRenderable = [](Rendering::Model &model, float z, float scaleX = 1.0f) {
            Rendering::Renderable r{};
            r.model = &model;
            r.modelMatrix = glm::scale(glm::translate(glm::mat4(1.0f), glm::vec3(0.0f, 0.0f, z)),
                                       glm::vec3(scaleX, 1.0f, 1.0f));
            r.boundsMin = glm::vec3(-0.5f);
            r.boundsMax = glm::vec3(0.5f);
            return r;
        };
        // Intentionally unsorted input order:
        // 0: opaque far (-12), 1: blend near (-4), 2: behind (+8), 3: masked mid (-6), 4: blend far (-10), 5: opaque near (-3, mirrored)
        const std::vector<Rendering::Renderable> renderables = {
            makeRenderable(mOpaqueFar, -12.0f),
            makeRenderable(mBlendNear, -4.0f),
            makeRenderable(mBehindCam, 8.0f),
            makeRenderable(mMaskedMid, -6.0f),
            makeRenderable(mBlendFar, -10.0f),
            makeRenderable(mOpaqueNear, -3.0f, -1.0f),
        };
        Rendering::RenderQueues queues;
        Rendering::buildRenderQueues(renderables, view, queues);
        const bool opaqueOk = queues.opaque.size() == 3 && queues.opaque[0].renderableIndex == 5 &&
                              queues.opaque[0].mirrored && !queues.opaque[0].alphaMasked &&
                              queues.opaque[1].renderableIndex == 3 && queues.opaque[1].alphaMasked &&
                              queues.opaque[1].doubleSided && queues.opaque[2].renderableIndex == 0;
        const bool transparentOk = queues.transparent.size() == 2 && queues.transparent[0].renderableIndex == 4 &&
                                   queues.transparent[0].doubleSided && queues.transparent[1].renderableIndex == 1 &&
                                   !queues.transparent[1].doubleSided;
        check(r,
              opaqueOk && transparentOk,
              "KP11 buildRenderQueues culls and sorts opaque front-to-back & transparent back-to-front");
    }

    // KP12: Kraken Tiled Forward+ culls 120 Point + 32 Spot dynamic lights (152 total, no uniform cap).
    {
        auto &renderer = engine.getRenderer();
        const auto &liveCtx = renderer.getContext();
        const auto *activeScene = engine.getActiveScene();
        const auto savedPoints = activeScene ? activeScene->getPointLights() : std::vector<Rendering::PointLight>{};
        std::vector<Rendering::PointLight> stressPoints;
        stressPoints.reserve(120);
        // 60 in-view lights placed in front of the active camera
        const glm::vec3 camPos = engine.getCamera() ? engine.getCamera()->getPosition() : glm::vec3(0.0f);
        const glm::vec3 camFront =
            engine.getCamera() ? engine.getCamera()->getFront() : glm::vec3(0.0f, 0.0f, -1.0f);
        for (int i = 0; i < 60; ++i)
        {
            Rendering::PointLight pl{};
            pl.position = camPos + camFront * (3.0f + static_cast<float>(i % 10) * 0.6f) +
                          glm::vec3(static_cast<float>((i % 5) - 2) * 0.5f, 0.5f, 0.0f);
            pl.color = glm::vec3(0.9f, 0.6f, 0.3f);
            pl.intensity = 2.0f;
            pl.radius = 6.0f;
            stressPoints.push_back(pl);
        }
        // 60 out-of-frustum lights far behind the camera (must be culled from every tile)
        for (int i = 0; i < 60; ++i)
        {
            Rendering::PointLight pl{};
            pl.position = camPos - camFront * 500.0f;
            pl.radius = 4.0f;
            stressPoints.push_back(pl);
        }
        std::vector<Rendering::SpotLight> stressSpots;
        stressSpots.reserve(32);
        for (int i = 0; i < 16; ++i)
        {
            Rendering::SpotLight sl{};
            sl.position = camPos + camFront * 4.0f + glm::vec3(static_cast<float>(i % 4 - 2) * 0.4f, 1.5f, 0.0f);
            sl.direction = glm::vec3(0.0f, -1.0f, 0.0f);
            sl.color = glm::vec3(0.4f, 0.8f, 1.0f);
            sl.intensity = 5.0f;
            sl.range = 10.0f;
            stressSpots.push_back(sl);
        }
        for (int i = 0; i < 16; ++i)
        {
            Rendering::SpotLight sl{};
            sl.position = camPos - camFront * 500.0f;
            sl.direction = -camFront;
            sl.range = 6.0f;
            stressSpots.push_back(sl);
        }
        renderer.setPointLights(stressPoints);
        renderer.setSpotLights(stressSpots);
        engine.refreshSceneTransforms();
        engine.render();
        const unsigned int w = liveCtx.sceneFramebuffer().getWidth();
        const unsigned int h = liveCtx.sceneFramebuffer().getHeight();
        const unsigned int expectedTX = (w + Rendering::KRAKEN_TILE_SIZE - 1u) / Rendering::KRAKEN_TILE_SIZE;
        const unsigned int expectedTY = (h + Rendering::KRAKEN_TILE_SIZE - 1u) / Rendering::KRAKEN_TILE_SIZE;
        const std::size_t totalTiles = static_cast<std::size_t>(liveCtx.tileCountX()) * liveCtx.tileCountY();
        bool ssboCheckOk = false;
        if (liveCtx.tileCullingCompleted() && totalTiles > 0 && liveCtx.getTilePointLightsSSBO() != 0 &&
            liveCtx.getTileSpotLightsSSBO() != 0)
        {
            std::vector<Rendering::TileLightListGPU> pointTiles(totalTiles);
            std::vector<Rendering::TileLightListGPU> spotTiles(totalTiles);
            glBindBuffer(GL_SHADER_STORAGE_BUFFER, liveCtx.getTilePointLightsSSBO());
            glGetBufferSubData(GL_SHADER_STORAGE_BUFFER,
                               0,
                               static_cast<GLsizeiptr>(totalTiles * sizeof(Rendering::TileLightListGPU)),
                               pointTiles.data());
            glBindBuffer(GL_SHADER_STORAGE_BUFFER, liveCtx.getTileSpotLightsSSBO());
            glGetBufferSubData(GL_SHADER_STORAGE_BUFFER,
                               0,
                               static_cast<GLsizeiptr>(totalTiles * sizeof(Rendering::TileLightListGPU)),
                               spotTiles.data());
            glBindBuffer(GL_SHADER_STORAGE_BUFFER, 0);
            std::size_t visiblePointAssignments = 0;
            std::size_t visibleSpotAssignments = 0;
            bool leakedBehindCam = false;
            bool countsBounded = true;
            for (const auto &tile : pointTiles)
            {
                if (tile.count > Rendering::KRAKEN_MAX_LIGHTS_PER_TILE)
                {
                    countsBounded = false;
                    break;
                }
                visiblePointAssignments += tile.count;
                for (uint32_t j = 0; j < tile.count; ++j)
                {
                    if (tile.indices[j] >= 60u)
                        leakedBehindCam = true;
                }
            }
            for (const auto &tile : spotTiles)
            {
                if (tile.count > Rendering::KRAKEN_MAX_LIGHTS_PER_TILE)
                {
                    countsBounded = false;
                    break;
                }
                visibleSpotAssignments += tile.count;
                for (uint32_t j = 0; j < tile.count; ++j)
                {
                    if (tile.indices[j] >= 16u)
                        leakedBehindCam = true;
                }
            }
            ssboCheckOk = countsBounded && !leakedBehindCam && visiblePointAssignments > 0 &&
                          visibleSpotAssignments > 0;
        }
        // Restore original scene lights cleanly
        renderer.setPointLights(savedPoints);
        renderer.setSpotLights({});
        check(r,
              liveCtx.activePointLightCount() == 120 && liveCtx.activeSpotLightCount() == 32 &&
                  liveCtx.tileCountX() == expectedTX && liveCtx.tileCountY() == expectedTY && ssboCheckOk,
              "KP12 Kraken Tiled Forward+ culls 120 Point + 32 Spot lights on GPU with zero uniform cap");
    }

    // KP13: Rectangular LTC Area Lights — 64x64 RGBA32F LUTs + tiled bounding-sphere GPU culling.
    {
        auto &renderer = engine.getRenderer();
        const auto &liveCtx = renderer.getContext();
        GLint matFmt = 0, matW = 0, matH = 0;
        GLint magFmt = 0, magW = 0, magH = 0;
        if (liveCtx.getLtcMatTexture() != 0 && liveCtx.getLtcMagTexture() != 0)
        {
            glBindTexture(GL_TEXTURE_2D, liveCtx.getLtcMatTexture());
            glGetTexLevelParameteriv(GL_TEXTURE_2D, 0, GL_TEXTURE_INTERNAL_FORMAT, &matFmt);
            glGetTexLevelParameteriv(GL_TEXTURE_2D, 0, GL_TEXTURE_WIDTH, &matW);
            glGetTexLevelParameteriv(GL_TEXTURE_2D, 0, GL_TEXTURE_HEIGHT, &matH);
            glBindTexture(GL_TEXTURE_2D, liveCtx.getLtcMagTexture());
            glGetTexLevelParameteriv(GL_TEXTURE_2D, 0, GL_TEXTURE_INTERNAL_FORMAT, &magFmt);
            glGetTexLevelParameteriv(GL_TEXTURE_2D, 0, GL_TEXTURE_WIDTH, &magW);
            glGetTexLevelParameteriv(GL_TEXTURE_2D, 0, GL_TEXTURE_HEIGHT, &magH);
            glBindTexture(GL_TEXTURE_2D, 0);
        }
        const bool lutsOk = matFmt == GL_RGBA32F && matW == 64 && matH == 64 && magFmt == GL_RGBA32F &&
                            magW == 64 && magH == 64;
        const glm::vec3 camPos = engine.getCamera() ? engine.getCamera()->getPosition() : glm::vec3(0.0f);
        const glm::vec3 camFront =
            engine.getCamera() ? engine.getCamera()->getFront() : glm::vec3(0.0f, 0.0f, -1.0f);
        std::vector<Rendering::AreaLight> stressAreas;
        stressAreas.reserve(40);
        for (int i = 0; i < 20; ++i)
        {
            Rendering::AreaLight al{};
            al.position = camPos + camFront * (3.5f + static_cast<float>(i % 5) * 0.8f) +
                              glm::vec3(0.0f, 1.8f, 0.0f);
            al.right = glm::vec3(1.0f, 0.0f, 0.0f);
            al.up = glm::vec3(0.0f, 0.0f, 1.0f);
            al.width = 2.4f;
            al.height = 0.8f;
            al.range = 8.0f;
            al.intensity = 6.0f;
            al.twoSided = (i % 2 == 0);
            stressAreas.push_back(al);
        }
        for (int i = 0; i < 20; ++i)
        {
            Rendering::AreaLight al{};
            al.position = camPos - camFront * 500.0f;
            al.range = 5.0f;
            stressAreas.push_back(al);
        }
        renderer.setAreaLights(stressAreas);
        engine.refreshSceneTransforms();
        engine.render();
        const std::size_t totalTiles = static_cast<std::size_t>(liveCtx.tileCountX()) * liveCtx.tileCountY();
        bool areaCullOk = false;
        if (liveCtx.tileCullingCompleted() && totalTiles > 0 && liveCtx.getTileAreaLightsSSBO() != 0)
        {
            std::vector<Rendering::TileLightListGPU> areaTiles(totalTiles);
            glBindBuffer(GL_SHADER_STORAGE_BUFFER, liveCtx.getTileAreaLightsSSBO());
            glGetBufferSubData(GL_SHADER_STORAGE_BUFFER,
                               0,
                               static_cast<GLsizeiptr>(totalTiles * sizeof(Rendering::TileLightListGPU)),
                               areaTiles.data());
            glBindBuffer(GL_SHADER_STORAGE_BUFFER, 0);
            std::size_t visibleAssignments = 0;
            bool leakedBehindCam = false;
            bool countsBounded = true;
            for (const auto &tile : areaTiles)
            {
                if (tile.count > Rendering::KRAKEN_MAX_LIGHTS_PER_TILE)
                {
                    countsBounded = false;
                    break;
                }
                visibleAssignments += tile.count;
                for (uint32_t j = 0; j < tile.count; ++j)
                {
                    if (tile.indices[j] >= 20u)
                        leakedBehindCam = true;
                }
            }
            areaCullOk = countsBounded && !leakedBehindCam && visibleAssignments > 0;
        }
        renderer.setAreaLights({});
        check(r,
              lutsOk && liveCtx.activeAreaLightCount() == 40 && areaCullOk,
              "KP13 Rectangular LTC Area Lights LUTs and GPU tile culling");
    }

    // KP14: 4b.8 Prebuilt light components, Scribe placeLight undo/redo/save/reopen, and live Kraken sync.
    {
        const auto previousMode = engine.getWorldMode();
        engine.setWorldMode(WorldMode::Edit);
        const bool createdScene = engine.createEmptyScene("V_Lights4b8");
        bool lightsOk = false;
        if (createdScene)
        {
            Scribe::Session session(engine);
            const auto d = session.placeLight(Scribe::LightEntityKind::Directional, {0.0f, 4.0f, 0.0f});
            const auto p = session.placeLight(Scribe::LightEntityKind::Point, {1.0f, 2.0f, -2.0f});
            const auto s = session.placeLight(Scribe::LightEntityKind::Spot, {-1.0f, 3.0f, -2.0f});
            const auto a = session.placeLight(Scribe::LightEntityKind::Area, {0.0f, 3.5f, -3.0f});
            const bool placedAll = d.ok() && p.ok() && s.ok() && a.ok();
            engine.refreshSceneTransforms();
            engine.render();
            const auto &liveCtx = engine.getRenderer().getContext();
            const bool syncedLive = liveCtx.activePointLightCount() >= 1 && liveCtx.activeSpotLightCount() == 1 &&
                                    liveCtx.activeAreaLightCount() == 1;
            const bool undoArea = session.undo();
            engine.refreshSceneTransforms();
            engine.render();
            const bool removedAreaLive = undoArea && liveCtx.activeAreaLightCount() == 0;
            const bool redoArea = session.redo();
            constexpr std::string_view tempLightScene = "res://.cthulhu/validation_lights_4b8.scene";
            const bool saved = redoArea && session.saveAs(tempLightScene).ok();
            const bool reopened = saved && engine.loadScene(tempLightScene);
            bool roundTripped = false;
            if (reopened && engine.getActiveScene())
            {
                auto &w = engine.getActiveScene()->getWorld();
                roundTripped = w.count<CS::DirectionalLightComponent>() == 1 &&
                               w.count<CS::PointLightComponent>() == 1 &&
                               w.count<CS::SpotLightComponent>() == 1 &&
                               w.count<CS::AreaLightComponent>() == 1;
            }
            if (const auto *proj = engine.getProject())
            {
                if (const auto resolved = proj->resolveResourcePath(tempLightScene))
                {
                    std::error_code ec;
                    std::filesystem::remove(*resolved, ec);
                }
            }
            lightsOk = placedAll && syncedLive && removedAreaLive && roundTripped;
        }
        engine.setWorldMode(previousMode);
        check(r,
              lightsOk,
              "KP14 Prebuilt light components, Scribe placeLight undo/redo, persistence, and live Kraken sync");
    }

    // KP15: 4b.9 SceneEnvironment component, Project Settings fallback, undo/redo, persistence, and live Kraken sync.
    {
        const auto previousMode = engine.getWorldMode();
        engine.setWorldMode(WorldMode::Edit);
        const bool createdScene = engine.createEmptyScene("V_Env4b9");
        bool envOk = false;
        if (createdScene)
        {
            auto &renderer = engine.getRenderer();
            engine.refreshSceneTransforms();
            engine.render();
            const auto expectedFallback = Rendering::makeFallbackEnvironment(renderer.getConfig().rendering);
            const bool fallbackOk =
                !renderer.hasSceneEnvironment() && renderer.getSceneEnvironment() == expectedFallback;
            Scribe::Session session(engine);
            const auto placed = session.placeSceneEnvironment();
            const bool edited =
                placed.ok() &&
                session.setField(placed.id,
                                 "SceneEnvironment",
                                 "backgroundMode",
                                 CS::FieldValue{static_cast<int>(Rendering::BackgroundMode::CustomColor)})
                    .ok() &&
                session.setField(placed.id,
                                 "SceneEnvironment",
                                 "backgroundColor",
                                 CS::FieldValue{glm::vec3(0.08f, 0.12f, 0.22f)})
                    .ok() &&
                session.setField(placed.id, "SceneEnvironment", "fogEnabled", CS::FieldValue{true}).ok() &&
                session.setField(placed.id, "SceneEnvironment", "fogStart", CS::FieldValue{4.5f}).ok() &&
                session.setField(placed.id, "SceneEnvironment", "fogHeight", CS::FieldValue{2.0f}).ok() &&
                session.setField(placed.id, "SceneEnvironment", "fogSunScatter", CS::FieldValue{0.6f}).ok() &&
                session.setField(placed.id, "SceneEnvironment", "fogSkyAffect", CS::FieldValue{0.75f}).ok() &&
                session.setField(placed.id,
                                 "SceneEnvironment",
                                 "tonemapMode",
                                 CS::FieldValue{static_cast<int>(Rendering::TonemapMode::AgX)})
                    .ok() &&
                session.setField(placed.id, "SceneEnvironment", "tonemapExposure", CS::FieldValue{1.35f}).ok();
            session.endMerge();
            engine.refreshSceneTransforms();
            engine.render();
            const auto &liveEnv = renderer.getSceneEnvironment();
            const bool syncedLive = renderer.hasSceneEnvironment() &&
                                    liveEnv.backgroundMode == Rendering::BackgroundMode::CustomColor &&
                                    std::fabs(liveEnv.backgroundColor.b - 0.22f) < 1e-4f && liveEnv.fogEnabled &&
                                    std::fabs(liveEnv.fogStart - 4.5f) < 1e-4f &&
                                    std::fabs(liveEnv.fogHeight - 2.0f) < 1e-4f &&
                                    std::fabs(liveEnv.fogSunScatter - 0.6f) < 1e-4f &&
                                    std::fabs(liveEnv.fogSkyAffect - 0.75f) < 1e-4f &&
                                    liveEnv.tonemapMode == Rendering::TonemapMode::AgX &&
                                    std::fabs(liveEnv.tonemapExposure - 1.35f) < 1e-4f;
            // Undo edits + creation -> falls back to Project Settings defaults
            while (session.canUndo())
            {
                (void)session.undo();
            }
            engine.refreshSceneTransforms();
            engine.render();
            const bool restoredFallback =
                !renderer.hasSceneEnvironment() && renderer.getSceneEnvironment() == expectedFallback;
            // Redo all -> save & reopen -> verify round-trip
            while (session.canRedo())
            {
                (void)session.redo();
            }
            constexpr std::string_view tempEnvScene = "res://.cthulhu/validation_env_4b9.scene";
            const bool saved = session.saveAs(tempEnvScene).ok();
            const bool reopened = saved && engine.loadScene(tempEnvScene);
            bool roundTripped = false;
            if (reopened && engine.getActiveScene())
            {
                engine.refreshSceneTransforms();
                engine.render();
                const auto &reloaded = renderer.getSceneEnvironment();
                roundTripped = engine.getActiveScene()->getWorld().count<CS::SceneEnvironmentComponent>() == 1 &&
                               reloaded.backgroundMode == Rendering::BackgroundMode::CustomColor &&
                               reloaded.fogEnabled && std::fabs(reloaded.fogStart - 4.5f) < 1e-4f &&
                               std::fabs(reloaded.fogHeight - 2.0f) < 1e-4f &&
                               std::fabs(reloaded.fogSunScatter - 0.6f) < 1e-4f &&
                               std::fabs(reloaded.fogSkyAffect - 0.75f) < 1e-4f &&
                               reloaded.tonemapMode == Rendering::TonemapMode::AgX &&
                               std::fabs(reloaded.tonemapExposure - 1.35f) < 1e-4f;
            }
            if (const auto *proj = engine.getProject())
            {
                if (const auto resolved = proj->resolveResourcePath(tempEnvScene))
                {
                    std::error_code ec;
                    std::filesystem::remove(*resolved, ec);
                }
            }
            envOk = fallbackOk && edited && syncedLive && restoredFallback && roundTripped;
        }
        engine.setWorldMode(previousMode);
        (void)engine.loadScene("res://assets/scenes/test.scene");
        check(r,
              envOk,
              "KP15 SceneEnvironment component, Project Settings fallback, undo/redo, persistence, and live sync");
    }

    // KP16: 4b.10 Authorable Skybox & dynamic IBL — texture assets, live HDR reload + irradiance rebuild,
    // steady-frame zero reload, rotation/ambient sync, and fallback to default Test2.hdr.
    {
        const bool typeCheck = Assets::getAssetType("res://assets/sky/sunset.HDR") == Assets::AssetType::Texture &&
                               Assets::getAssetType("res://assets/tex/albedo.png") == Assets::AssetType::Texture &&
                               Assets::getAssetType("res://assets/tex/photo.jpeg") == Assets::AssetType::Texture;
        const auto previousMode = engine.getWorldMode();
        engine.setWorldMode(WorldMode::Edit);
        bool iblOk = false;
        constexpr std::string_view tempHdrRes = "res://.cthulhu/validation_red_sky_4b10.hdr";
        std::optional<std::filesystem::path> tempHdrDisk;
        if (const auto *proj = engine.getProject())
        {
            tempHdrDisk = proj->resolveResourcePath(tempHdrRes);
        }
        if (tempHdrDisk && engine.createEmptyScene("V_SkyIBL4b10"))
        {
            {
                std::ofstream out(*tempHdrDisk, std::ios::binary | std::ios::trunc);
                const char header[] = "#?RADIANCE\nFORMAT=32-bit_rle_rgbe\n\n-Y 2 +X 4\n";
                out.write(header, static_cast<std::streamsize>(sizeof(header) - 1));
                const unsigned char redRgbe[4] = {200, 0, 0, 131};
                for (int i = 0; i < 8; ++i)
                {
                    out.write(reinterpret_cast<const char *>(redRgbe), 4);
                }
            }
            auto &renderer = engine.getRenderer();
            const auto &liveCtx = renderer.getContext();
            engine.refreshSceneTransforms();
            engine.render();
            const std::uint64_t reloadsBefore = liveCtx.skybox().getReloadCount();
            Scribe::Session session(engine);
            const auto placed = session.placeSceneEnvironment();
            const bool edited =
                placed.ok() &&
                session.setField(placed.id, "SceneEnvironment", "skyTexturePath", CS::FieldValue{std::string(tempHdrRes)})
                    .ok() &&
                session.setField(placed.id, "SceneEnvironment", "skyRotationDegrees", CS::FieldValue{90.0f}).ok() &&
                session.setField(placed.id, "SceneEnvironment", "backgroundEnergy", CS::FieldValue{1.5f}).ok() &&
                session.setField(placed.id, "SceneEnvironment", "ambientSkyMix", CS::FieldValue{0.65f}).ok();
            session.endMerge();
            engine.refreshSceneTransforms();
            engine.render();
            const std::uint64_t reloadsAfterCustom = liveCtx.skybox().getReloadCount();
            engine.render();
            const bool noRedundantReload = liveCtx.skybox().getReloadCount() == reloadsAfterCustom;
            float faceTexels[32 * 32 * 3] = {};
            glBindTexture(GL_TEXTURE_CUBE_MAP, liveCtx.skybox().getIrradianceMap());
            glGetTexImage(GL_TEXTURE_CUBE_MAP_POSITIVE_X, 0, GL_RGB, GL_FLOAT, faceTexels);
            glBindTexture(GL_TEXTURE_CUBE_MAP, 0);
            const bool irradianceIsRed = faceTexels[0] > 1.0f && faceTexels[0] > faceTexels[1] * 5.0f &&
                                         faceTexels[0] > faceTexels[2] * 5.0f;
            const bool cleared =
                session.setField(placed.id, "SceneEnvironment", "skyTexturePath", CS::FieldValue{std::string{}}).ok();
            engine.refreshSceneTransforms();
            engine.render();
            const bool revertedToDefault = cleared && liveCtx.skybox().getReloadCount() == reloadsAfterCustom + 1 &&
                                           liveCtx.skybox().getActiveHdrPath().filename() == "Test2.hdr";
            std::error_code ec;
            std::filesystem::remove(*tempHdrDisk, ec);
            iblOk = edited && (reloadsAfterCustom == reloadsBefore + 1) && noRedundantReload && irradianceIsRed &&
                    revertedToDefault;
        }
        engine.setWorldMode(previousMode);
        (void)engine.loadScene("res://assets/scenes/test.scene");
        check(r,
              typeCheck && iblOk,
              "KP16 Authorable Skybox & dynamic IBL reload, irradiance rebuild, and default fallback");
    }

    // KP17: 4b.11 Cascaded Shadow Maps — GL_TEXTURE_2D_ARRAY depth32f + hardware PCF compare,
    // strictly increasing PSSM splits, rotation-invariant texel sizes, live Project Settings rebuild, and castShadows toggle.
    {
        auto &renderer = engine.getRenderer();
        const auto &liveCtx = renderer.getContext();
        const auto savedSettings = renderer.getConfig().rendering;
        engine.refreshSceneTransforms();
        engine.render();
        const auto &sm = liveCtx.shadowMap();
        GLint texFmt = 0, texW = 0, texH = 0, texDepth = 0, cmpMode = 0;
        glBindTexture(GL_TEXTURE_2D_ARRAY, sm.getDepthMap());
        glGetTexLevelParameteriv(GL_TEXTURE_2D_ARRAY, 0, GL_TEXTURE_INTERNAL_FORMAT, &texFmt);
        glGetTexLevelParameteriv(GL_TEXTURE_2D_ARRAY, 0, GL_TEXTURE_WIDTH, &texW);
        glGetTexLevelParameteriv(GL_TEXTURE_2D_ARRAY, 0, GL_TEXTURE_HEIGHT, &texH);
        glGetTexLevelParameteriv(GL_TEXTURE_2D_ARRAY, 0, GL_TEXTURE_DEPTH, &texDepth);
        glGetTexParameteriv(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_COMPARE_MODE, &cmpMode);
        glBindTexture(GL_TEXTURE_2D_ARRAY, 0);
        const bool texOk = texFmt == GL_DEPTH_COMPONENT32F &&
                           texW == static_cast<GLint>(savedSettings.directionalShadowResolution) &&
                           texH == static_cast<GLint>(savedSettings.directionalShadowResolution) &&
                           texDepth == static_cast<GLint>(savedSettings.directionalShadowCascades) &&
                           cmpMode == GL_COMPARE_REF_TO_TEXTURE;
        const glm::vec4 splits = sm.getCascadeSplits();
        const glm::vec4 texelSizesBefore = sm.getCascadeTexelSizes();
        bool splitsMonotonic = splits.x > 0.0f && texelSizesBefore.x > 0.0f;
        for (unsigned int i = 1; i < sm.getCascadeCount(); ++i)
        {
            if (!(splits[static_cast<glm::length_t>(i)] > splits[static_cast<glm::length_t>(i - 1)]) ||
                !(texelSizesBefore[static_cast<glm::length_t>(i)] > 0.0f))
            {
                splitsMonotonic = false;
            }
        }
        bool rotationStable = true;
        if (auto *cam = engine.getCamera())
        {
            cam->processMouse(120.0f, -40.0f);
            engine.render();
            const glm::vec4 texelSizesAfter = sm.getCascadeTexelSizes();
            for (unsigned int i = 0; i < sm.getCascadeCount(); ++i)
            {
                if (std::fabs(texelSizesAfter[static_cast<glm::length_t>(i)] -
                              texelSizesBefore[static_cast<glm::length_t>(i)]) > 1e-4f)
                {
                    rotationStable = false;
                }
            }
            cam->processMouse(-120.0f, 40.0f);
        }
        auto resizedSettings = savedSettings;
        resizedSettings.directionalShadowResolution = 1024;
        resizedSettings.directionalShadowCascades = 3;
        renderer.setRenderingSettings(resizedSettings);
        engine.render();
        GLint newW = 0, newDepth = 0;
        glBindTexture(GL_TEXTURE_2D_ARRAY, sm.getDepthMap());
        glGetTexLevelParameteriv(GL_TEXTURE_2D_ARRAY, 0, GL_TEXTURE_WIDTH, &newW);
        glGetTexLevelParameteriv(GL_TEXTURE_2D_ARRAY, 0, GL_TEXTURE_DEPTH, &newDepth);
        glBindTexture(GL_TEXTURE_2D_ARRAY, 0);
        const bool reconfiguredOk = newW == 1024 && newDepth == 3 && sm.getCascadeCount() == 3;
        Rendering::DirectionalLight unshadowedSun{};
        unshadowedSun.castShadows = false;
        renderer.setDirectionalLight(unshadowedSun);
        engine.render();
        renderer.setRenderingSettings(savedSettings);
        (void)engine.loadScene("res://assets/scenes/test.scene");
        check(r,
              texOk && splitsMonotonic && rotationStable && reconfiguredOk,
              "KP17 Cascaded Shadow Maps array texture, PSSM splits, rotation stability, and live Project Settings resize");
    }

    // KP18: Spot & Point shadow polish (castShadows filtering, 8-light budget cap, SpotLightShadowMap array, live resize)
    {
        auto &renderer = engine.getRenderer();
        auto &ctx = renderer.getContext();
        const auto savedSettings = ctx.getConfig().rendering;
        auto localSettings = savedSettings;
        localSettings.localShadowResolution = 512;
        renderer.setRenderingSettings(localSettings);

        std::vector<Rendering::PointLight> pts;
        for (int i = 0; i < 12; ++i)
        {
            Rendering::PointLight pl{};
            pl.position = glm::vec3(static_cast<float>(i) * 1.5f, 2.0f, 0.0f);
            pl.intensity = 4.0f;
            pl.radius = 8.0f;
            pl.castShadows = (i % 2 == 0); // 6 shadowing, 6 non-shadowing
            pts.push_back(pl);
        }
        std::vector<Rendering::SpotLight> spots;
        for (int i = 0; i < 10; ++i)
        {
            Rendering::SpotLight sl{};
            sl.position = glm::vec3(static_cast<float>(i) * 1.5f, 4.0f, 2.0f);
            sl.direction = glm::vec3(0.0f, -1.0f, 0.0f);
            sl.intensity = 6.0f;
            sl.range = 12.0f;
            sl.castShadows = true; // 10 requested -> capped at 8
            spots.push_back(sl);
        }

        renderer.setPointLights(pts);
        renderer.setSpotLights(spots);
        engine.render();

        const bool filterAndCapOk = ctx.activePointShadowCount() == 6 &&
                                    ctx.pointShadowLightIndices().size() == 6 &&
                                    ctx.activeSpotShadowCount() == Rendering::KRAKEN_MAX_SPOT_SHADOWS &&
                                    ctx.spotShadowLightIndices().size() == Rendering::KRAKEN_MAX_SPOT_SHADOWS;

        const auto &psm = ctx.pointShadowMap();
        const auto &ssm = ctx.spotShadowMap();
        GLint spotW = 0, spotDepth = 0, spotCmpMode = 0;
        glBindTexture(GL_TEXTURE_2D_ARRAY, ssm.getDepthMap());
        glGetTexLevelParameteriv(GL_TEXTURE_2D_ARRAY, 0, GL_TEXTURE_WIDTH, &spotW);
        glGetTexLevelParameteriv(GL_TEXTURE_2D_ARRAY, 0, GL_TEXTURE_DEPTH, &spotDepth);
        glGetTexParameteriv(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_COMPARE_MODE, &spotCmpMode);
        glBindTexture(GL_TEXTURE_2D_ARRAY, 0);

        const bool texturesOk = psm.getResolution() == 512 &&
                                ssm.getResolution() == 512 &&
                                spotW == 512 &&
                                spotDepth == static_cast<GLint>(Rendering::KRAKEN_MAX_SPOT_SHADOWS) &&
                                spotCmpMode == GL_COMPARE_REF_TO_TEXTURE;

        localSettings.localShadowResolution = 1024;
        renderer.setRenderingSettings(localSettings);
        engine.render();
        GLint resizedSpotW = 0;
        glBindTexture(GL_TEXTURE_2D_ARRAY, ssm.getDepthMap());
        glGetTexLevelParameteriv(GL_TEXTURE_2D_ARRAY, 0, GL_TEXTURE_WIDTH, &resizedSpotW);
        glBindTexture(GL_TEXTURE_2D_ARRAY, 0);
        const bool resizeOk = psm.getResolution() == 1024 && ssm.getResolution() == 1024 && resizedSpotW == 1024;

        renderer.setRenderingSettings(savedSettings);
        (void)engine.loadScene("res://assets/scenes/test.scene");
        check(r,
              filterAndCapOk && texturesOk && resizeOk,
              "KP18 Spot & Point shadow castShadows filtering, 8-light budget cap, hardware PCF array, and live resize");
    }

        // KP19: AmbientOcclusionPass (Regular SSAO + bilateral blur, CORTAO, and Off fallback)
    {
        auto &renderer = engine.getRenderer();
        const auto &ctx = renderer.getContext();
        const auto savedSettings = ctx.getConfig().rendering;

        auto readAoStats = [](GLuint tex) -> std::pair<float, float> {
            GLint w = 0, h = 0;
            glBindTexture(GL_TEXTURE_2D, tex);
            glGetTexLevelParameteriv(GL_TEXTURE_2D, 0, GL_TEXTURE_WIDTH, &w);
            glGetTexLevelParameteriv(GL_TEXTURE_2D, 0, GL_TEXTURE_HEIGHT, &h);
            if (w <= 0 || h <= 0)
            {
                glBindTexture(GL_TEXTURE_2D, 0);
                return {1.0f, 1.0f};
            }
            std::vector<unsigned char> pixels(static_cast<std::size_t>(w * h), 255);
            glGetTexImage(GL_TEXTURE_2D, 0, GL_RED, GL_UNSIGNED_BYTE, pixels.data());
            glBindTexture(GL_TEXTURE_2D, 0);
            unsigned char minV = 255, maxV = 0;
            for (unsigned char v : pixels)
            {
                minV = std::min(minV, v);
                maxV = std::max(maxV, v);
            }
            return {static_cast<float>(minV) / 255.0f, static_cast<float>(maxV) / 255.0f};
        };

        // 1. Off -> falls back to default white texture
        auto s = savedSettings;
        s.ssaoQuality = Project::EffectQuality::Off;
        renderer.setRenderingSettings(s);
        engine.render();
        const bool offOk = ctx.getActiveAOTexture() == ctx.getDefaultWhiteTexture();

        // 2. Regular SSAO (Medium)
        s.aoTechnique = Project::AmbientOcclusionTechnique::SSAO;
        s.ssaoQuality = Project::EffectQuality::Medium;
        renderer.setRenderingSettings(s);
        engine.render();
        const GLuint ssaoTex = ctx.getActiveAOTexture();
        const auto [ssaoMin, ssaoMax] = readAoStats(ssaoTex);
        const bool ssaoOk = ssaoTex != 0 && ssaoTex != ctx.getDefaultWhiteTexture() &&
                            ssaoMin < 0.98f && ssaoMax >= 0.98f;

        // 3. CORTAO (Medium)
        s.aoTechnique = Project::AmbientOcclusionTechnique::CORTAO;
        s.ssaoQuality = Project::EffectQuality::Medium;
        renderer.setRenderingSettings(s);
        engine.render();
        const GLuint cortaoTex = ctx.getActiveAOTexture();
        const auto [cortaoMin, cortaoMax] = readAoStats(cortaoTex);
        const bool cortaoOk = cortaoTex != 0 && cortaoTex != ctx.getDefaultWhiteTexture() &&
                              cortaoMin < 0.98f && cortaoMax >= 0.98f;

        renderer.setRenderingSettings(savedSettings);
        (void)engine.loadScene("res://assets/scenes/test.scene");
        check(r,
              offOk && ssaoOk && cortaoOk,
              "KP19 AmbientOcclusionPass executes SSAO + bilateral blur, CORTAO, and Off fallback");
    }

    // KP20: 4b.15 Tonemapping (Linear, AgX, ACES, PBR Neutral), Exposure, and Analytical Height/Distance Fog.
    {
        auto &renderer = engine.getRenderer();
        const bool defaultLinear = Rendering::SceneEnvironmentSettings{}.tonemapMode == Rendering::TonemapMode::Linear;
        auto sampleOutputCenterRgb = [&]() -> glm::vec3 {
            const GLuint tex = renderer.getContext().outputFramebuffer().getColorTexture();
            GLint w = 0, h = 0;
            glBindTexture(GL_TEXTURE_2D, tex);
            glGetTexLevelParameteriv(GL_TEXTURE_2D, 0, GL_TEXTURE_WIDTH, &w);
            glGetTexLevelParameteriv(GL_TEXTURE_2D, 0, GL_TEXTURE_HEIGHT, &h);
            if (w <= 0 || h <= 0)
            {
                glBindTexture(GL_TEXTURE_2D, 0);
                return glm::vec3(0.0f);
            }
            std::vector<unsigned char> pixels(static_cast<std::size_t>(w) * static_cast<std::size_t>(h) * 4u, 0);
            glGetTexImage(GL_TEXTURE_2D, 0, GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());
            glBindTexture(GL_TEXTURE_2D, 0);
            const std::size_t idx =
                (static_cast<std::size_t>(h / 2) * static_cast<std::size_t>(w) + static_cast<std::size_t>(w / 2)) * 4u;
            return glm::vec3(pixels[idx], pixels[idx + 1], pixels[idx + 2]) / 255.0f;
        };

        const auto previousMode = engine.getWorldMode();
        engine.setWorldMode(WorldMode::Edit);
        const bool createdScene = engine.createEmptyScene("V_TonemapFog4b15");
        bool tonemapOk = false;
        bool fogOk = false;
        if (createdScene && engine.getActiveScene())
        {
            Scribe::Session session(engine);
            const auto placed = session.placeSceneEnvironment();
            if (placed.ok())
            {
                (void)session.setField(placed.id, "SceneEnvironment", "glowEnabled", CS::FieldValue{false});
                (void)session.setField(placed.id,
                                       "SceneEnvironment",
                                       "backgroundMode",
                                       CS::FieldValue{static_cast<int>(Rendering::BackgroundMode::CustomColor)});
                (void)session.setField(placed.id,
                                       "SceneEnvironment",
                                       "backgroundColor",
                                       CS::FieldValue{glm::vec3(1.0f, 0.5f, 0.25f)});
                (void)session.setField(placed.id, "SceneEnvironment", "backgroundEnergy", CS::FieldValue{2.0f});
                (void)session.setField(placed.id, "SceneEnvironment", "fogEnabled", CS::FieldValue{false});
                (void)session.setField(placed.id, "SceneEnvironment", "tonemapWhitePoint", CS::FieldValue{6.0f});

                auto renderMode = [&](Rendering::TonemapMode mode, float exposure) -> glm::vec3 {
                    (void)session.setField(placed.id,
                                           "SceneEnvironment",
                                           "tonemapMode",
                                           CS::FieldValue{static_cast<int>(mode)});
                    (void)session.setField(placed.id, "SceneEnvironment", "tonemapExposure", CS::FieldValue{exposure});
                    engine.refreshSceneTransforms();
                    engine.render();
                    return sampleOutputCenterRgb();
                };

                const glm::vec3 linLow = renderMode(Rendering::TonemapMode::Linear, 0.25f);
                const glm::vec3 linHigh = renderMode(Rendering::TonemapMode::Linear, 1.0f);
                const glm::vec3 agxOut = renderMode(Rendering::TonemapMode::AgX, 1.0f);
                const glm::vec3 acesOut = renderMode(Rendering::TonemapMode::ACES, 1.0f);
                const glm::vec3 pbrOut = renderMode(Rendering::TonemapMode::PBRNeutral, 1.0f);

                const bool exposureOk = linHigh.r > linLow.r + 0.1f;
                const bool modesDistinct = glm::length(linHigh - agxOut) > 0.02f &&
                                           glm::length(linHigh - acesOut) > 0.02f &&
                                           glm::length(agxOut - acesOut) > 0.01f &&
                                           glm::length(pbrOut - acesOut) > 0.01f;

                // Verify Color Correction (saturation 0 -> neutral grey)
                (void)session.setField(placed.id,
                                       "SceneEnvironment",
                                       "tonemapMode",
                                       CS::FieldValue{static_cast<int>(Rendering::TonemapMode::Linear)});
                (void)session.setField(placed.id, "SceneEnvironment", "tonemapExposure", CS::FieldValue{0.5f});
                (void)session.setField(placed.id, "SceneEnvironment", "colorCorrectionEnabled", CS::FieldValue{true});
                (void)session.setField(placed.id, "SceneEnvironment", "colorSaturation", CS::FieldValue{0.0f});
                engine.refreshSceneTransforms();
                engine.render();
                const glm::vec3 ccDesat = sampleOutputCenterRgb();
                const bool ccOk = std::fabs(ccDesat.r - ccDesat.g) < 0.02f && std::fabs(ccDesat.g - ccDesat.b) < 0.02f;
                (void)session.setField(placed.id, "SceneEnvironment", "colorCorrectionEnabled", CS::FieldValue{false});

                tonemapOk = exposureOk && modesDistinct && ccOk;

                // Verify skybox horizon fog shifts output toward fogColor when enabled
                (void)session.setField(placed.id,
                                       "SceneEnvironment",
                                       "backgroundMode",
                                       CS::FieldValue{static_cast<int>(Rendering::BackgroundMode::Sky)});
                (void)session.setField(placed.id,
                                       "SceneEnvironment",
                                       "tonemapMode",
                                       CS::FieldValue{static_cast<int>(Rendering::TonemapMode::Linear)});
                (void)session.setField(placed.id, "SceneEnvironment", "tonemapExposure", CS::FieldValue{1.0f});
                (void)session.setField(placed.id, "SceneEnvironment", "fogEnabled", CS::FieldValue{false});
                engine.refreshSceneTransforms();
                engine.render();
                const glm::vec3 skyNoFog = sampleOutputCenterRgb();

                (void)session.setField(placed.id, "SceneEnvironment", "fogEnabled", CS::FieldValue{true});
                (void)session.setField(placed.id,
                                       "SceneEnvironment",
                                       "fogColor",
                                       CS::FieldValue{glm::vec3(0.05f, 0.9f, 0.1f)});
                (void)session.setField(placed.id, "SceneEnvironment", "fogDensity", CS::FieldValue{0.25f});
                (void)session.setField(placed.id, "SceneEnvironment", "fogHeightFalloff", CS::FieldValue{0.0f});
                (void)session.setField(placed.id, "SceneEnvironment", "fogSkyAffect", CS::FieldValue{1.0f});
                engine.refreshSceneTransforms();
                engine.render();
                const glm::vec3 skyWithFog = sampleOutputCenterRgb();

                fogOk = glm::length(skyWithFog - skyNoFog) > 0.05f && skyWithFog.g > skyWithFog.r;
            }
        }
        const bool glClean = glGetError() == GL_NO_ERROR;
        engine.setWorldMode(previousMode);
        (void)engine.loadScene("res://assets/scenes/test.scene");
        check(r,
              defaultLinear && tonemapOk && fogOk && glClean,
              "KP20 Tonemap modes (Linear/AgX/ACES/PBRNeutral), Exposure, and Scene Fog pipeline");
    }

    // KP21: 4b.16 Glow / Bloom pass (mip-chain downsample + tent upsample + PostProcess composite).
    {
        auto &renderer = engine.getRenderer();
        auto sampleOutputCenterRgb = [&]() -> glm::vec3 {
            const GLuint tex = renderer.getContext().outputFramebuffer().getColorTexture();
            GLint w = 0, h = 0;
            glBindTexture(GL_TEXTURE_2D, tex);
            glGetTexLevelParameteriv(GL_TEXTURE_2D, 0, GL_TEXTURE_WIDTH, &w);
            glGetTexLevelParameteriv(GL_TEXTURE_2D, 0, GL_TEXTURE_HEIGHT, &h);
            if (w <= 0 || h <= 0)
            {
                glBindTexture(GL_TEXTURE_2D, 0);
                return glm::vec3(0.0f);
            }
            std::vector<unsigned char> pixels(static_cast<std::size_t>(w) * static_cast<std::size_t>(h) * 4u, 0);
            glGetTexImage(GL_TEXTURE_2D, 0, GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());
            glBindTexture(GL_TEXTURE_2D, 0);
            const std::size_t idx =
                (static_cast<std::size_t>(h / 2) * static_cast<std::size_t>(w) + static_cast<std::size_t>(w / 2)) * 4u;
            return glm::vec3(pixels[idx], pixels[idx + 1], pixels[idx + 2]) / 255.0f;
        };
        const auto previousMode = engine.getWorldMode();
        engine.setWorldMode(WorldMode::Edit);
        const bool createdScene = engine.createEmptyScene("V_Bloom4b16");
        bool bloomOk = false;
        if (createdScene && engine.getActiveScene())
        {
            Scribe::Session session(engine);
            const auto placed = session.placeSceneEnvironment();
            if (placed.ok())
            {
                (void)session.setField(placed.id,
                                       "SceneEnvironment",
                                       "backgroundMode",
                                       CS::FieldValue{static_cast<int>(Rendering::BackgroundMode::CustomColor)});
                (void)session.setField(placed.id,
                                       "SceneEnvironment",
                                       "backgroundColor",
                                       CS::FieldValue{glm::vec3(1.0f, 0.4f, 0.1f)});
                (void)session.setField(placed.id, "SceneEnvironment", "backgroundEnergy", CS::FieldValue{3.0f});
                (void)session.setField(placed.id,
                                       "SceneEnvironment",
                                       "tonemapMode",
                                       CS::FieldValue{static_cast<int>(Rendering::TonemapMode::ACES)});
                (void)session.setField(placed.id, "SceneEnvironment", "tonemapExposure", CS::FieldValue{0.4f});
                (void)session.setField(placed.id, "SceneEnvironment", "fogEnabled", CS::FieldValue{false});
                // 1. Disabled -> no active bloom texture
                (void)session.setField(placed.id, "SceneEnvironment", "glowEnabled", CS::FieldValue{false});
                engine.refreshSceneTransforms();
                engine.render();
                const bool offTexOk = renderer.getContext().getActiveBloomTexture() == 0;
                const glm::vec3 noBloomRgb = sampleOutputCenterRgb();
                // 2. Enabled with threshold 1.0 -> active bloom texture created & brightens HDR output
                (void)session.setField(placed.id, "SceneEnvironment", "glowEnabled", CS::FieldValue{true});
                (void)session.setField(placed.id, "SceneEnvironment", "glowThreshold", CS::FieldValue{1.0f});
                (void)session.setField(placed.id, "SceneEnvironment", "glowIntensity", CS::FieldValue{0.8f});
                (void)session.setField(placed.id, "SceneEnvironment", "glowSoftKnee", CS::FieldValue{0.5f});
                engine.refreshSceneTransforms();
                engine.render();
                const bool onTexOk = renderer.getContext().getActiveBloomTexture() != 0;
                const glm::vec3 withBloomRgb = sampleOutputCenterRgb();
                bloomOk = offTexOk && onTexOk && (withBloomRgb.r > noBloomRgb.r + 0.02f);
            }
        }
        const bool glClean = glGetError() == GL_NO_ERROR;
        engine.setWorldMode(previousMode);
        (void)engine.loadScene("res://assets/scenes/test.scene");
        check(r, bloomOk && glClean, "KP21 BloomPass mip-chain downsample/upsample and PostProcess composite");
    }

    // KP22: Live AA mode switches (independent SMAA toggle + MSAA 2x/4x/8x/16x) resize targets cleanly without GL errors.
    {
        auto &renderer = engine.getRenderer();
        const Project::ProjectRenderingSettings originalSettings = renderer.getConfig().rendering;
        struct AaCase
        {
            bool smaa;
            Project::MsaaMode msaa;
            unsigned int requestedSamples;
        };
        const std::array<AaCase, 7> cases{{
            {false, Project::MsaaMode::Off, 1},
            {true, Project::MsaaMode::Off, 1},
            {false, Project::MsaaMode::MSAA2x, 2},
            {false, Project::MsaaMode::MSAA4x, 4},
            {true, Project::MsaaMode::MSAA4x, 4},
            {false, Project::MsaaMode::MSAA16x, 16},
            {true, Project::MsaaMode::MSAA16x, 16},
        }};

        GLint maxSamples = 1;
        GLint maxColorSamples = 1;
        GLint maxDepthSamples = 1;
        glGetIntegerv(GL_MAX_SAMPLES, &maxSamples);
        glGetIntegerv(GL_MAX_COLOR_TEXTURE_SAMPLES, &maxColorSamples);
        glGetIntegerv(GL_MAX_DEPTH_TEXTURE_SAMPLES, &maxDepthSamples);
        const GLint supportedSamples = std::max(1, std::min({maxSamples, maxColorSamples, maxDepthSamples}));

        const auto consumeGlErrors = [] {
            bool clean = true;
            while (glGetError() != GL_NO_ERROR)
                clean = false;
            return clean;
        };
        (void)consumeGlErrors();

        bool sampleCountsOk = true;
        bool glClean = true;
        Project::ProjectRenderingSettings settings = originalSettings;
        for (const auto &c : cases)
        {
            settings.smaaEnabled = c.smaa;
            settings.msaaMode = c.msaa;
            renderer.setRenderingSettings(settings);
            engine.render();

            const unsigned int activeSamples = renderer.getContext().activeMsaaSamples();
            const unsigned int expectedSamples =
                static_cast<unsigned int>(std::min(static_cast<GLint>(c.requestedSamples), supportedSamples));
            sampleCountsOk = sampleCountsOk && activeSamples == expectedSamples &&
                             activeSamples <= static_cast<unsigned int>(maxSamples);
            glClean = consumeGlErrors() && glClean;
        }

        renderer.setRenderingSettings(originalSettings);
        engine.render();
        glClean = consumeGlErrors() && glClean;
        check(r,
              sampleCountsOk && glClean,
              "KP22 live AA mode switches clamp MSAA samples and remain GL-error-free");
    }

    // KP23: Half-res Hi-Z SSR executes across Off/Low/Medium/High, toggles cleanly, and coexists with MSAA+SMAA.
    {
        auto &renderer = engine.getRenderer();
        const Project::ProjectRenderingSettings originalSettings = renderer.getConfig().rendering;
        const auto consumeGlErrors = [] {
            bool clean = true;
            while (glGetError() != GL_NO_ERROR)
                clean = false;
            return clean;
        };
        (void)consumeGlErrors();

        bool ssrOk = true;
        bool glClean = true;
        Project::ProjectRenderingSettings settings = originalSettings;
        const GLuint defaultSsrTex = renderer.getContext().getDefaultTransparentBlackTexture();

        // Off -> falls back to default transparent-black texture and invalidates history.
        settings.ssrQuality = Project::EffectQuality::Off;
        renderer.setRenderingSettings(settings);
        engine.render();
        ssrOk = ssrOk && (renderer.getContext().getActiveSsrTexture() == defaultSsrTex) &&
                !renderer.getContext().isSceneColorHistoryValid();
        glClean = consumeGlErrors() && glClean;

        // Low / Medium / High -> Frame 1 populates HDR history, Frame 2 traces half-res SSR.
        constexpr std::array<Project::EffectQuality, 3> qualities{
            Project::EffectQuality::Low,
            Project::EffectQuality::Medium,
            Project::EffectQuality::High,
        };
        for (const auto quality : qualities)
        {
            settings.ssrQuality = quality;
            renderer.setRenderingSettings(settings);
            engine.render();
            engine.render();
            const GLuint ssrTex = renderer.getContext().getActiveSsrTexture();
            ssrOk = ssrOk && (ssrTex != 0) && (ssrTex != defaultSsrTex) &&
                    renderer.getContext().isSceneColorHistoryValid();
            glClean = consumeGlErrors() && glClean;
        }

        // Coexistence with MSAA 4x + SMAA.
        settings.ssrQuality = Project::EffectQuality::Medium;
        settings.smaaEnabled = true;
        settings.msaaMode = Project::MsaaMode::MSAA4x;
        renderer.setRenderingSettings(settings);
        engine.render();
        engine.render();
        ssrOk = ssrOk && (renderer.getContext().getActiveSsrTexture() != defaultSsrTex);
        glClean = consumeGlErrors() && glClean;

        renderer.setRenderingSettings(originalSettings);
        engine.render();
        glClean = consumeGlErrors() && glClean;
        check(r,
              ssrOk && glClean,
              "KP23 half-res Hi-Z SSR runs across Off/Low/Medium/High and coexists with MSAA+SMAA");
    }

    // KP24: 4b.20 FPS ViewmodelPass — ViewmodelComponent descriptor, subtree inheritance, queue routing, depth override, and GL cleanliness.
    {
        namespace CS = Cthulhu::Scene;
        const auto consumeGlErrors = [] {
            bool clean = true;
            while (glGetError() != GL_NO_ERROR)
                clean = false;
            return clean;
        };
        (void)consumeGlErrors();

        // 1. Unit check: buildRenderQueues routes viewmodels to viewmodelOpaque only when viewmodelPassActive is true,
        //    and does not cull close viewmodels against the world frustum's near plane.
        bool queueRoutingOk = false;
        {
            Rendering::Model dummyModel{};
            dummyModel.meshes.emplace_back();
            dummyModel.materials.emplace_back();
            dummyModel.meshes[0].materialIndex = 0;

            Rendering::Renderable worldBox{};
            worldBox.model = &dummyModel;
            worldBox.modelMatrix = glm::translate(glm::mat4(1.0f), glm::vec3(0.0f, 0.0f, -5.0f));
            worldBox.boundsMin = glm::vec3(-0.5f);
            worldBox.boundsMax = glm::vec3(0.5f);

            Rendering::Renderable closeVm{};
            closeVm.model = &dummyModel;
            // Closer than world nearPlane (0.1), so world frustum would cull it if it weren't routed to ViewmodelPass.
            closeVm.modelMatrix = glm::translate(glm::mat4(1.0f), glm::vec3(0.0f, 0.0f, -0.04f));
            closeVm.boundsMin = glm::vec3(-0.01f);
            closeVm.boundsMax = glm::vec3(0.01f);
            closeVm.isViewmodel = true;
            closeVm.viewmodelFov = 55.0f;
            closeVm.viewmodelNearPlane = 0.01f;

            const std::vector<Rendering::Renderable> list{worldBox, closeVm};
            Rendering::RenderView testView{};
            testView.cameraPosition = glm::vec3(0.0f);
            testView.view = glm::lookAt(glm::vec3(0.0f), glm::vec3(0.0f, 0.0f, -1.0f), glm::vec3(0.0f, 1.0f, 0.0f));
            testView.projection = glm::perspective(glm::radians(90.0f), 16.0f / 9.0f, 0.1f, 100.0f);
            testView.updateDerived();

            Rendering::RenderQueues editQueues{};
            testView.viewmodelPassActive = false;
            Rendering::buildRenderQueues(list, testView, editQueues);

            Rendering::RenderQueues playQueues{};
            testView.viewmodelPassActive = true;
            Rendering::buildRenderQueues(list, testView, playQueues);

            queueRoutingOk = editQueues.viewmodelOpaque.empty() && editQueues.opaque.size() == 1 &&
                             playQueues.opaque.size() == 1 && playQueues.viewmodelOpaque.size() == 1 &&
                             playQueues.viewmodelOpaque[0].renderableIndex == 1;
        }

        // 2. Integration check: ViewmodelComponent descriptor + Scribe edit/undo + subtree inheritance + live Play render.
        const WorldMode previousMode = engine.getWorldMode();
        engine.setWorldMode(WorldMode::Edit);
        const bool created = engine.createEmptyScene("kp24_viewmodel");
        bool descriptorOk = false;
        bool depthOverrideOk = false;
        if (created)
        {
            Scribe::Session session(engine);
            const auto camRes = session.createEntity("PlayerCam");
            const auto wallRes = session.createEntity("Wall");
            const auto vmRootRes = session.createEntity("ViewmodelRoot");
            const auto vmChildRes = session.createEntity("WeaponMesh");

            const bool setupOk =
                camRes.ok() && wallRes.ok() && vmRootRes.ok() && vmChildRes.ok() &&
                session.addComponent(camRes.id, "Camera").ok() &&
                session.setField(camRes.id, "Camera", "primary", CS::FieldValue{true}).ok() &&
                session.setField(camRes.id, "Camera", "fov", CS::FieldValue{90.0f}).ok() &&
                session.addComponent(wallRes.id, "Mesh").ok() &&
                session.setField(wallRes.id, "Mesh", "modelPath", CS::FieldValue{std::string("res://assets/models/Floor.glb")}).ok() &&
                session.setField(wallRes.id, "Transform", "position", CS::FieldValue{glm::vec3(0.0f, 0.0f, -1.5f)}).ok() &&
                session.setField(wallRes.id, "Transform", "rotation", CS::FieldValue{glm::vec3(1.5707963f, 0.0f, 0.0f)}).ok() &&
                session.setField(wallRes.id, "Transform", "scale", CS::FieldValue{glm::vec3(4.0f, 4.0f, 4.0f)}).ok() &&
                session.addComponent(vmRootRes.id, "Viewmodel").ok() &&
                session.setField(vmRootRes.id, "Viewmodel", "fov", CS::FieldValue{55.0f}).ok() &&
                session.setField(vmRootRes.id, "Viewmodel", "nearPlane", CS::FieldValue{0.01f}).ok() &&
                session.reparentEntity(vmChildRes.id, vmRootRes.id).ok() &&
                session.addComponent(vmChildRes.id, "Mesh").ok() &&
                session.setField(vmChildRes.id, "Mesh", "modelPath", CS::FieldValue{std::string("res://assets/models/DamagedHelmet.glb")}).ok() &&
                // Place weapon child behind the wall in world Z so only ViewmodelPass depth clear can reveal it.
                session.setField(vmChildRes.id, "Transform", "position", CS::FieldValue{glm::vec3(0.0f, 0.0f, -2.5f)}).ok();

            if (setupOk && engine.getActiveScene())
            {
                auto vmEntity = engine.getActiveScene()->findEntity(vmRootRes.id);
                const auto *vmComp = vmEntity ? vmEntity->try_get<CS::ViewmodelComponent>() : nullptr;
                descriptorOk = vmComp != nullptr && std::abs(vmComp->fov - 55.0f) < 1e-3f &&
                               std::abs(vmComp->nearPlane - 0.01f) < 1e-4f;

                // Switch to Play so game camera activates ViewmodelPass.
                engine.setWorldMode(WorldMode::Play);
                engine.refreshSceneTransforms();

                auto &renderer = engine.getRenderer();
                auto *vmPass = renderer.getPipeline().findPass("ViewmodelPass");

                const auto sampleCenterRgb = [&]() -> glm::vec3 {
                    const GLuint tex = renderer.getContext().outputFramebuffer().getColorTexture();
                    GLint w = 0, h = 0;
                    glBindTexture(GL_TEXTURE_2D, tex);
                    glGetTexLevelParameteriv(GL_TEXTURE_2D, 0, GL_TEXTURE_WIDTH, &w);
                    glGetTexLevelParameteriv(GL_TEXTURE_2D, 0, GL_TEXTURE_HEIGHT, &h);
                    if (w <= 0 || h <= 0)
                    {
                        glBindTexture(GL_TEXTURE_2D, 0);
                        return glm::vec3(0.0f);
                    }
                    std::vector<unsigned char> pixels(static_cast<std::size_t>(w) * static_cast<std::size_t>(h) * 4u, 0);
                    glGetTexImage(GL_TEXTURE_2D, 0, GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());
                    glBindTexture(GL_TEXTURE_2D, 0);
                    const std::size_t idx =
                        (static_cast<std::size_t>(h / 2) * static_cast<std::size_t>(w) + static_cast<std::size_t>(w / 2)) * 4u;
                    return glm::vec3(pixels[idx], pixels[idx + 1], pixels[idx + 2]) / 255.0f;
                };

                if (vmPass)
                {
                    vmPass->setEnabled(false);
                    engine.render();
                    const glm::vec3 wallOnlyRgb = sampleCenterRgb();

                    vmPass->setEnabled(true);
                    engine.render();
                    const glm::vec3 withViewmodelRgb = sampleCenterRgb();

                    const float diff = glm::length(withViewmodelRgb - wallOnlyRgb);
                    depthOverrideOk = diff > 0.02f;
                }
            }
        }

        const bool glClean = consumeGlErrors();
        engine.setWorldMode(previousMode);
        (void)engine.loadScene("res://assets/scenes/test.scene");
        check(r,
              queueRoutingOk && descriptorOk && depthOverrideOk && glClean,
              "KP24 ViewmodelPass subtree inheritance, queue routing, depth override, and GL cleanliness");
    }
}
} // namespace Cthulhu::Validation