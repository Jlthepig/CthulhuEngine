#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

#include <glad.h>

#include "framebuffer.hpp"
#include "renderTypes.hpp"
#include "shader.hpp"
#include "texture.hpp"

namespace Cthulhu::Rendering
{
class RenderContext;
class DepthPrepass
{
  public:
    bool init(RenderContext &ctx);
    bool execute(RenderContext &ctx, const RenderScene &scene, const RenderView &view);
    void shutdown();

  private:
    Shader prepassShader{};
};

class TileLightCullPass 
{
  public:
    bool init(RenderContext &ctx);
    bool execute(RenderContext &ctx, const RenderScene &scene, const RenderView &view);
    void shutdown();

  private:
    Shader cullShader{};
};

class AmbientOcclusionPass
{
  public:
    bool init(RenderContext &ctx);
    GLuint execute(RenderContext &ctx, const RenderScene &scene, const RenderView &view, bool depthPrepassCompleted);
    void shutdown();

  private:
    bool ensureAoTargets(unsigned int width, unsigned int height);
    bool ensureCortaoTargets(unsigned int width, unsigned int height);
    bool ensureCortaoResources(RenderContext &ctx);
    void destroyAoTargets();
    void destroyCortaoTargets();

    // Regular SSAO + bilateral blur
    Shader ssaoShader{};
    Shader blurShader{};
    Shader aoTemporalShader{};

    // CORTAO (prepass + Low/Med/High sample permutations + 13-tap edge-aware filter)
    Shader cortaoPrepassShader{};
    std::array<Shader, 3> cortaoMainShaders{}; // 0=Low(6), 1=Med(12), 2=High(16)
    Shader cortaoFilterShader{};
    bool cortaoShadersLoaded = false;

    GLuint aoRawTexture = 0;
    GLuint aoBlurTempTexture = 0;
    GLuint aoFinalTexture = 0;
    GLuint aoHistoryTexture = 0;
    unsigned int aoWidth = 0;
    unsigned int aoHeight = 0;
    glm::mat4 prevViewProjection{1.0f};
    bool aoHistoryValid = false;
    std::uint32_t cortaoFrameIndex = 0;

    GLuint cortaoPackedDataTex = 0;
    unsigned int cortaoPackedWidth = 0;
    unsigned int cortaoPackedHeight = 0;
    unsigned int cortaoMipCount = 0;

    GLuint cortaoOccluderLutTex = 0;
    GLuint cortaoParamsUBO = 0;
};

class SsrPass
{
  public:
    bool init(RenderContext &ctx);
    GLuint execute(RenderContext &ctx, const RenderScene &scene, const RenderView &view, bool depthPrepassCompleted);
    void captureSceneColorHistory(RenderContext &ctx, const RenderScene &scene, const RenderView &view);
    [[nodiscard]] bool isHistoryValid() const noexcept
    {
        return historyValid && historyColorTex != 0;
    }
    void shutdown();

  private:
    bool ensureTargets(unsigned int fullWidth, unsigned int fullHeight);
    void destroyTargets();
    bool ensureHistory(unsigned int width, unsigned int height);
    void destroyHistory();

    Shader traceShader{};
    Shader resolveShader{};

    GLuint ssrRawTexture = 0;
    GLuint ssrMetaTexture = 0;     // RG16F: r = hitDist, g = linearDepth
    GLuint ssrPrevMetaTexture = 0; // RG16F: previous frame linearDepth for disocclusion
    GLuint ssrFinalTexture = 0;
    GLuint ssrHistoryTexture = 0;

    unsigned int halfWidth = 0;
    unsigned int halfHeight = 0;
    bool temporalValid = false;
    std::uint32_t frameIndex = 0;

    GLuint historyColorTex = 0;
    unsigned int historyWidth = 0;
    unsigned int historyHeight = 0;
    unsigned int historyMipCount = 0;
    glm::mat4 prevViewProjection{1.0f};
    bool historyValid = false;
};
class ForwardGeometryPass
{
  public:
    bool init(RenderContext &ctx);
    void executeOpaque(RenderContext &ctx, const RenderScene &scene, const RenderView &view,
                       bool depthPrepassCompleted, bool tileCullingCompleted,
                       GLuint aoTexture, GLuint ssrTexture);
    void executeTransparent(RenderContext &ctx, const RenderScene &scene, const RenderView &view,
                            GLuint aoTexture, GLuint ssrTexture);
    void executeViewmodel(RenderContext &ctx, const RenderScene &scene, const RenderView &view);
    void shutdown();

  private:
    Shader forwardShader{};
};
class BloomPass
{
  public:
    bool init(RenderContext &ctx);
    GLuint execute(RenderContext &ctx, const RenderScene &scene, const RenderView &view);
    void shutdown();

  private:
    struct BloomMip
    {
        GLuint texture = 0;
        unsigned int width = 0;
        unsigned int height = 0;
    };

    bool ensureMips(unsigned int width, unsigned int height);
    void destroyMips();

    Shader downsampleShader{};
    Shader upsampleShader{};
    std::vector<BloomMip> mips{};
    unsigned int sourceWidth = 0;
    unsigned int sourceHeight = 0;
};

class PostProcessPass
{
  public:
    bool init(RenderContext &ctx);
    void execute(RenderContext &ctx, const RenderScene &scene, const RenderView &view, GLuint bloomTexture);
    void shutdown();

  private:
    Shader postProcessShader{};
};

class SmaaPass
{
  public:
    bool init(RenderContext &ctx);
    void execute(RenderContext &ctx, const RenderScene &scene, const RenderView &view);
    void shutdown();

  private:
    bool ensureTargets(unsigned int width, unsigned int height);
    void destroyTargets();
    void loadLuts(RenderContext &ctx);

    Shader edgeShader{};
    Shader weightShader{};
    Shader blendShader{};
    GLuint areaTex = 0;
    GLuint searchTex = 0;
    Framebuffer edgesBuffer{};
    Framebuffer blendBuffer{};
    Framebuffer colorCopyBuffer{};
};

class EditorScenePass
{
  public:
    bool init(RenderContext &ctx);
    void execute(RenderContext &ctx, const RenderScene &scene, const RenderView &view, Shader &outlineShader);
    void shutdown();

  private:
    Shader gridShader{};
};

class DebugLinePass
{
  public:
    bool init(RenderContext &ctx);
    void execute(RenderContext &ctx, const RenderScene &scene, const RenderView &view);
    void shutdown();

  private:
    Shader lineShader{};
    GLuint lineVAO = 0;
    GLuint lineVBO = 0;
    GLsizeiptr lineVboCapacity = 0;
};

class EditorOverlayPass
{
  public:
    bool init(RenderContext &ctx);
    void execute(RenderContext &ctx, const RenderScene &scene, const RenderView &view);
    void shutdown();

    [[nodiscard]] Shader &getOutlineShader() noexcept
    {
        return outlineShader;
    }

  private:
    Shader outlineShader{};
    Shader overlayShader{};
    GLuint overlayVAO = 0;
    GLuint overlayVBO = 0;
    GLsizeiptr overlayVboCapacity = 0;

    Shader billboardShader{};
    Texture lightGizmoAtlas{};
    GLuint billboardVAO = 0;
    GLuint billboardVBO = 0;
    GLsizeiptr billboardVboCapacity = 0;
    struct BillboardVertex
    {
        glm::vec3 pos;
        glm::vec2 uv;
        glm::vec4 color;
    };
    std::vector<std::pair<float, std::size_t>> billboardOrder{};
    std::vector<BillboardVertex> billboardVertices{};
    std::vector<const Renderable *> outlineRenderables{};

    void drawBillboardIcons(std::span<const BillboardIcon> icons, const RenderView &view);

    void drawOutlines(const RenderScene &scene, const RenderView &view);
    void drawOverlayTriangles(std::span<const OverlayVertex> vertices, const RenderView &view);
};
} // namespace Cthulhu::Rendering