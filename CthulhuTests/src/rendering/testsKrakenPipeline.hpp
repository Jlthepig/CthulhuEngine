#pragma once

#include <array>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include <ext/matrix_clip_space.hpp>
#include <ext/matrix_transform.hpp>

#include "../testCommon.hpp"
#include "krakenPipeline.hpp"
#include "model.hpp"
#include "pathEncoding.hpp"
#include "renderContext.hpp"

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

    // KP6: Live Renderer uses KrakenPipeline with the 9 expected passes in order.
    {
        const auto &livePipeline = engine.getRenderer().getPipeline();
        const std::vector<std::string_view> expectedPasses = {
            "ShadowPass",
            "DepthPrepass",
            "ForwardGeometryPass",
            "SkyboxPass",
            "ForwardTransparentPass",
            "PostProcessPass",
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
}
} // namespace Cthulhu::Validation