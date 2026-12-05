#pragma once

#include <cstddef>
#include <memory>
#include <string_view>
#include <vector>

#include "renderPass.hpp"

namespace Cthulhu::Rendering 
{
class KrakenPipeline
{
    public:
        KrakenPipeline() = default;
        ~KrakenPipeline() = default;

        KrakenPipeline(const KrakenPipeline &) = delete;
        KrakenPipeline &operator=(const KrakenPipeline & ) = delete;
        KrakenPipeline(const KrakenPipeline &&) = delete;
        KrakenPipeline &operator=(const KrakenPipeline && ) = delete;

        void addPass(std::unique_ptr<RenderPass> pass);
        bool init(RenderContext &ctx);
        void execute(RenderContext & ctx, const RenderScene &scene, const RenderView &view);
        void shutdown();

        [[nodiscard]] RenderPass *findPass(std::string_view passName) const noexcept;
        [[nodiscard]] std::size_t passCount() const noexcept;
        [[nodiscard]] RenderPass *passAt(std::size_t index) const noexcept;
        [[nodiscard]] bool isInitialized() const noexcept;

    private:
        std::vector<std::unique_ptr<RenderPass>> passes_{};
        bool initialized_ = false;
};

}