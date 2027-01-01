#pragma once

#include "krakenPasses.hpp"
namespace Cthulhu::Rendering 
{
struct FrameOutputs
{
    bool depthPrepassCompleted = false;
    bool tileCullingCompleted = false;
    GLuint aoTexture = 0;
    GLuint ssrTexture = 0;
    GLuint bloomTexture = 0;
    bool ssrHistoryValid = false;
};

class KrakenPipeline
{
    public:
        KrakenPipeline() = default;
        ~KrakenPipeline() = default;

        KrakenPipeline(const KrakenPipeline &) = delete;
        KrakenPipeline &operator=(const KrakenPipeline &) = delete;
        KrakenPipeline(KrakenPipeline &&) = delete;
        KrakenPipeline &operator=(KrakenPipeline &&) = delete;

        bool init(RenderContext &ctx);
        void execute(RenderContext & ctx, const RenderScene &scene, const RenderView &view);
        void shutdown();

        [[nodiscard]] bool isInitialized() const noexcept
        {
            return initialized;
        }

        void setDepthPrepassEnabled(bool enabled) noexcept
        {
            depthPrepassEnabled = enabled;
        }

        void setViewmodelPassEnabled(bool enabled) noexcept
        {
            viewmodelPassEnabled = enabled;
        }

        [[nodiscard]] const FrameOutputs &lastFrame() const noexcept
        {
            return lastFrameOutputs;
        }

    private:
        DepthPrepass depthPrepass{};
        TileLightCullPass tileLightCull{};
        AmbientOcclusionPass ambientOcclusion{};
        SsrPass ssr{};
        ForwardGeometryPass forwardGeometry{};
        BloomPass bloom{}; 
        PostProcessPass postProcess{};
        SmaaPass smaa{};
        EditorScenePass editorScene{};
        DebugLinePass debugLine{};
        EditorOverlayPass editorOverlay{};
        
        bool depthPrepassEnabled = true;
        bool viewmodelPassEnabled = true;
        bool initialized = false;
        FrameOutputs lastFrameOutputs{};
};

}