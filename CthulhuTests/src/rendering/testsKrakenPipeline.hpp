#pragma once

#include <cmath>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include <ext/matrix_clip_space.hpp>
#include <ext/matrix_transform.hpp>

#include "../testCommon.hpp"
#include "krakenPipeline.hpp"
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

    // KP6: Live Renderer uses KrakenPipeline with the 7 expected passes in order.
    {
        const auto &livePipeline = engine.getRenderer().getPipeline();
        const std::vector<std::string_view> expectedPasses = {
            "ShadowPass",
            "ForwardGeometryPass",
            "SkyboxPass",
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
}
} // namespace Cthulhu::Validation