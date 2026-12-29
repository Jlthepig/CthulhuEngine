#pragma once

#include <cstddef>
#include <cstdint>
#include <utility>
#include <vector>

#include <glad.h>

#include "grid.hpp"
#include "renderPass.hpp"
#include "sceneUniforms.hpp"
#include "shader.hpp"
#include "texture.hpp"

namespace Cthulhu::Rendering
{
class ShadowPass final : public RenderPass
{
  public:
    [[nodiscard]] std::string_view name() const noexcept override
    {
        return "ShadowPass";
    }
    bool init(RenderContext &ctx) override;
    void execute(RenderContext &ctx, const RenderScene &scene, const RenderView &view) override;
    void shutdown() override;

  private:
    struct CachedShadowCaster
    {
      const Renderable *renderable = nullptr;
      Scene::AABB worldBounds{};
      bool mirrored = false;
      std::uint64_t geometryHash = 0;
    };

    std::vector<CachedShadowCaster> cachedCasters_{};
    std::vector<std::size_t> intersectingIndices_{};
    std::array<std::uint64_t, KRAKEN_MAX_POINT_SHADOWS> cachedPointHashes_{};
    std::array<std::uint64_t, KRAKEN_MAX_SPOT_SHADOWS> cachedSpotHashes_{};
};

class DepthPrepass final : public RenderPass
{
  public:
    [[nodiscard]] std::string_view name() const noexcept override
    {
        return "DepthPrepass";
    }
    bool init(RenderContext &ctx) override;
    void execute(RenderContext &ctx, const RenderScene &scene, const RenderView &view) override;
    void shutdown() override;

  private:
    Shader prepassShader_{};
};

class TileLightCullPass final : public RenderPass
{
  public:
    [[nodiscard]] std::string_view name() const noexcept override
    {
        return "TileLightCullPass";
    }
    bool init(RenderContext &ctx) override;
    void execute(RenderContext &ctx, const RenderScene &scene, const RenderView &view) override;
    void shutdown() override;

  private:
    Shader cullShader_{};
};

class AmbientOcclusionPass final : public RenderPass
{
  public:
    [[nodiscard]] std::string_view name() const noexcept override
    {
        return "AmbientOcclusionPass";
    }
    bool init(RenderContext &ctx) override;
    void execute(RenderContext &ctx, const RenderScene &scene, const RenderView &view) override;
    void shutdown() override;

  private:
    bool ensureAoTargets(unsigned int width, unsigned int height);
    bool ensureCortaoTargets(unsigned int width, unsigned int height);
    bool ensureCortaoResources(RenderContext &ctx);
    void destroyAoTargets();
    void destroyCortaoTargets();

    // Regular SSAO + bilateral blur
    Shader ssaoShader_{};
    Shader blurShader_{};
    Shader aoTemporalShader_{};

    // CORTAO (prepass + Low/Med/High sample permutations + 13-tap edge-aware filter)
    Shader cortaoPrepassShader_{};
    std::array<Shader, 3> cortaoMainShaders_{}; // 0=Low(6), 1=Med(12), 2=High(16)
    Shader cortaoFilterShader_{};
    bool cortaoShadersLoaded_ = false;

    GLuint aoRawTexture_ = 0;
    GLuint aoBlurTempTexture_ = 0;
    GLuint aoFinalTexture_ = 0;
    GLuint aoHistoryTexture_ = 0;
    unsigned int aoWidth_ = 0;
    unsigned int aoHeight_ = 0;
    glm::mat4 prevViewProjection_{1.0f};
    bool aoHistoryValid_ = false;
    std::uint32_t cortaoFrameIndex_ = 0;

    GLuint cortaoPackedDataTex_ = 0;
    unsigned int cortaoPackedWidth_ = 0;
    unsigned int cortaoPackedHeight_ = 0;
    unsigned int cortaoMipCount_ = 0;

    GLuint cortaoOccluderLutTex_ = 0;
    GLuint cortaoParamsUBO_ = 0;
};

class SsrPass final : public RenderPass
{
  public:
    [[nodiscard]] std::string_view name() const noexcept override
    {
        return "SsrPass";
    }
    bool init(RenderContext &ctx) override;
    void execute(RenderContext &ctx, const RenderScene &scene, const RenderView &view) override;
    void shutdown() override;

  private:
    bool ensureTargets(unsigned int fullWidth, unsigned int fullHeight);
    void destroyTargets();

    Shader traceShader_{};
    Shader resolveShader_{};

    GLuint ssrRawTexture_ = 0;
    GLuint ssrMetaTexture_ = 0;     // RG16F: r = hitDist, g = linearDepth
    GLuint ssrPrevMetaTexture_ = 0; // RG16F: previous frame linearDepth for disocclusion
    GLuint ssrFinalTexture_ = 0;
    GLuint ssrHistoryTexture_ = 0;

    unsigned int halfWidth_ = 0;
    unsigned int halfHeight_ = 0;
    bool temporalValid_ = false;
    std::uint32_t frameIndex_ = 0;
};
class ForwardGeometryPass final : public RenderPass
{
  public:
    [[nodiscard]] std::string_view name() const noexcept override
    {
        return "ForwardGeometryPass";
    }
    bool init(RenderContext &ctx) override;
    void execute(RenderContext &ctx, const RenderScene &scene, const RenderView &view) override;
    void shutdown() override;

  private:
    Shader basicShader_{};
};

class SkyboxPass final : public RenderPass
{
  public:
    [[nodiscard]] std::string_view name() const noexcept override
    {
        return "SkyboxPass";
    }
    bool init(RenderContext &ctx) override;
    void execute(RenderContext &ctx, const RenderScene &scene, const RenderView &view) override;
    void shutdown() override;
};

class ForwardTransparentPass final : public RenderPass
{
  public:
    [[nodiscard]] std::string_view name() const noexcept override
    {
        return "ForwardTransparentPass";
    }
    bool init(RenderContext &ctx) override;
    void execute(RenderContext &ctx, const RenderScene &scene, const RenderView &view) override;
    void shutdown() override;

  private:
    Shader transparentShader_{};
};

class ViewmodelPass final : public RenderPass
{
  public:
    [[nodiscard]] std::string_view name() const noexcept override
    {
        return "ViewmodelPass";
    }
    bool init(RenderContext &ctx) override;
    void execute(RenderContext &ctx, const RenderScene &scene, const RenderView &view) override;
    void shutdown() override;

  private:
    Shader viewmodelShader_{};
};

class BloomPass final : public RenderPass
{
  public:
    [[nodiscard]] std::string_view name() const noexcept override
    {
        return "BloomPass";
    }
    bool init(RenderContext &ctx) override;
    void execute(RenderContext &ctx, const RenderScene &scene, const RenderView &view) override;
    void shutdown() override;

  private:
    struct BloomMip
    {
        GLuint texture = 0;
        unsigned int width = 0;
        unsigned int height = 0;
    };

    bool ensureMips(unsigned int width, unsigned int height);
    void destroyMips();

    Shader downsampleShader_{};
    Shader upsampleShader_{};
    std::vector<BloomMip> mips_{};
    unsigned int sourceWidth_ = 0;
    unsigned int sourceHeight_ = 0;
};

class PostProcessPass final : public RenderPass
{
  public:
    [[nodiscard]] std::string_view name() const noexcept override
    {
        return "PostProcessPass";
    }
    bool init(RenderContext &ctx) override;
    void execute(RenderContext &ctx, const RenderScene &scene, const RenderView &view) override;
    void shutdown() override;

  private:
    Shader postProcessShader_{};
    GLuint fullscreenVAO_ = 0;
};

class SmaaPass final : public RenderPass
{
  public:
    [[nodiscard]] std::string_view name() const noexcept override { return "SmaaPass"; }
    bool init(RenderContext &ctx) override;
    void execute(RenderContext &ctx, const RenderScene &scene, const RenderView &view) override;
    void shutdown() override;

  private:
    bool ensureTargets(unsigned int width, unsigned int height);
    void destroyTargets();
    void loadLuts(RenderContext &ctx);

    Shader edgeShader_{};
    Shader weightShader_{};
    Shader blendShader_{};
    GLuint fullscreenVAO_ = 0;
    GLuint areaTex_ = 0;
    GLuint searchTex_ = 0;
    GLuint edgesFbo_ = 0, edgesTex_ = 0;
    GLuint blendFbo_ = 0, blendTex_ = 0;
    GLuint colorCopyFbo_ = 0, colorCopyTex_ = 0;
    unsigned int width_ = 0, height_ = 0;
};

class EditorScenePass final : public RenderPass
{
  public:
    [[nodiscard]] std::string_view name() const noexcept override
    {
        return "EditorScenePass";
    }
    bool init(RenderContext &ctx) override;
    void execute(RenderContext &ctx, const RenderScene &scene, const RenderView &view) override;
    void shutdown() override;

  private:
    GridLines grid_{};
    Shader gridShader_{};
    Shader previewShader_{};
};

class DebugLinePass final : public RenderPass
{
  public:
    [[nodiscard]] std::string_view name() const noexcept override
    {
        return "DebugLinePass";
    }
    bool init(RenderContext &ctx) override;
    void execute(RenderContext &ctx, const RenderScene &scene, const RenderView &view) override;
    void shutdown() override;

  private:
    Shader lineShader_{};
    GLuint lineVAO_ = 0;
    GLuint lineVBO_ = 0;
    GLsizeiptr lineVboCapacity_ = 0;
};

class EditorOverlayPass final : public RenderPass
{
  public:
    [[nodiscard]] std::string_view name() const noexcept override
    {
        return "EditorOverlayPass";
    }
    bool init(RenderContext &ctx) override;
    void execute(RenderContext &ctx, const RenderScene &scene, const RenderView &view) override;
    void shutdown() override;

  private:
    Shader outlineShader_{};
    Shader overlayShader_{};
    GLuint overlayVAO_ = 0;
    GLuint overlayVBO_ = 0;
    GLsizeiptr overlayVboCapacity_ = 0;

    Shader billboardShader_{};
    Texture lightGizmoAtlas_{};
    GLuint billboardVAO_ = 0;
    GLuint billboardVBO_ = 0;
    GLsizeiptr billboardVboCapacity_ = 0;
    struct BillboardVertex
    {
        glm::vec3 pos;
        glm::vec2 uv;
        glm::vec4 color;
    };
    std::vector<std::pair<float, std::size_t>> billboardOrder_{};
    std::vector<BillboardVertex> billboardVertices_{};
    std::vector<const Renderable *> outlineRenderables_{};

    void drawBillboardIcons(std::span<const BillboardIcon> icons, const RenderView &view);

    void drawOutlines(const RenderScene &scene, const RenderView &view);
    void drawOverlayTriangles(std::span<const OverlayVertex> vertices, const RenderView &view);
};

class PresentPass final : public RenderPass
{
  public:
    [[nodiscard]] std::string_view name() const noexcept override
    {
        return "PresentPass";
    }
    bool init(RenderContext &ctx) override;
    void execute(RenderContext &ctx, const RenderScene &scene, const RenderView &view) override;
    void shutdown() override;
};
} // namespace Cthulhu::Rendering