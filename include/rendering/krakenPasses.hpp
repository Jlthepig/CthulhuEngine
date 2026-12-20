#pragma once

#include <cstddef>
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