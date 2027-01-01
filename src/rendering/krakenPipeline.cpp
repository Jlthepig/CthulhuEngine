#include <algorithm>
#include <limits>

#include "krakenPipeline.hpp"
#include "materialAsset.hpp"
#include "model.hpp"
#include "renderContext.hpp"

#include "log_utils.hpp"

using KalaHeaders::KalaLog::Log;
using KalaHeaders::KalaLog::LogType;

namespace Cthulhu::Rendering 
{
void RenderView::updateDerived()
{
    viewProjection = projection * view;
    inverseViewProjection = glm::inverse(viewProjection);
    frustum.extractFromMatrix(viewProjection);
}

Scene::AABB transformAABB(const Scene::AABB &localBounds, const glm::mat4 &modelMatrix)
{
    const glm::vec3 corners[8] = {
        glm::vec3(localBounds.min.x, localBounds.min.y, localBounds.min.z),
        glm::vec3(localBounds.max.x, localBounds.min.y, localBounds.min.z),
        glm::vec3(localBounds.min.x, localBounds.max.y, localBounds.min.z),
        glm::vec3(localBounds.max.x, localBounds.max.y, localBounds.min.z),
        glm::vec3(localBounds.min.x, localBounds.min.y, localBounds.max.z),
        glm::vec3(localBounds.max.x, localBounds.min.y, localBounds.max.z),
        glm::vec3(localBounds.min.x, localBounds.max.y, localBounds.max.z),
        glm::vec3(localBounds.max.x, localBounds.max.y, localBounds.max.z),
    };

    glm::vec3 worldMin(std::numeric_limits<float>::max());
    glm::vec3 worldMax(std::numeric_limits<float>::lowest());

    for (const glm::vec3 &corner : corners)
    {
        const glm::vec4 worldCorner = modelMatrix * glm::vec4(corner, 1.0f);
        worldMin = glm::min(worldMin, glm::vec3(worldCorner));
        worldMax = glm::max(worldMax, glm::vec3(worldCorner));
    }

    return Scene::AABB{worldMin, worldMax};
}

void buildRenderQueues(std::span<const Renderable> renderables, const RenderView &view, RenderQueues &queues)
{
    queues.clear();

    for (std::size_t rIdx = 0; rIdx < renderables.size(); ++rIdx)
    {
        const auto &renderable = renderables[rIdx];
        if (!renderable.model || renderable.model->meshes.empty())
        {
            continue;
        }

        const bool routeToViewmodel = view.viewmodelPassActive && renderable.isViewmodel;
        const Scene::AABB worldBounds = transformAABB({renderable.boundsMin, renderable.boundsMax}, renderable.modelMatrix);
        if (!routeToViewmodel && !view.frustum.testAABB(worldBounds.min, worldBounds.max))
        {
            continue;
        }

        const glm::vec3 center = (worldBounds.min + worldBounds.max) * 0.5f;
        const glm::vec3 delta = center - view.cameraPosition;
        const float distSq = glm::dot(delta, delta);
        const bool mirrored = glm::determinant(glm::mat3(renderable.modelMatrix)) < 0.0f;

        const auto &materials = renderable.model->materials;
        for (std::size_t mIdx = 0; mIdx < renderable.model->meshes.size(); ++mIdx)
        {
            const auto &mesh = renderable.model->meshes[mIdx];
            AlphaMode alphaMode = AlphaMode::Opaque;
            bool doubleSided = false;

            if (renderable.materialOverride)
            {
                alphaMode = renderable.materialOverride->alphaMode;
                doubleSided = renderable.materialOverride->doubleSided;
            }
            else if (mesh.materialIndex >= 0 && mesh.materialIndex < static_cast<int>(materials.size()))
            {
                const auto &mat = materials[static_cast<std::size_t>(mesh.materialIndex)];
                alphaMode = mat.alphaMode;
                doubleSided = mat.doubleSided;
            }

            const RenderDrawItem item{
                rIdx,
                mIdx,
                distSq,
                mirrored,
                alphaMode == AlphaMode::Mask,
                doubleSided,
            };

            if (routeToViewmodel)
            {
                if (alphaMode == AlphaMode::Blend)
                {
                    queues.viewmodelTransparent.push_back(item);
                }
                else
                {
                    queues.viewmodelOpaque.push_back(item);
                }
            }
            else if (alphaMode == AlphaMode::Blend)
            {
                queues.transparent.push_back(item);
            }
            else
            {
                queues.opaque.push_back(item);
            }
        }
    }

    const auto sortFrontToBack = [](const RenderDrawItem &a, const RenderDrawItem &b) {
        if (a.distanceSq != b.distanceSq)
            return a.distanceSq < b.distanceSq;
        if (a.renderableIndex != b.renderableIndex)
            return a.renderableIndex < b.renderableIndex;
        return a.meshIndex < b.meshIndex;
    };
    const auto sortBackToFront = [](const RenderDrawItem &a, const RenderDrawItem &b) {
        if (a.distanceSq != b.distanceSq)
            return a.distanceSq > b.distanceSq;
        if (a.renderableIndex != b.renderableIndex)
            return a.renderableIndex < b.renderableIndex;
        return a.meshIndex < b.meshIndex;
    };

    // Opaque & alpha-tested << front -> back
    std::sort(queues.opaque.begin(), queues.opaque.end(), sortFrontToBack);
    std::sort(queues.viewmodelOpaque.begin(), queues.viewmodelOpaque.end(), sortFrontToBack);

    // Transparent << back -> front
    std::sort(queues.transparent.begin(), queues.transparent.end(), sortBackToFront);
    std::sort(queues.viewmodelTransparent.begin(), queues.viewmodelTransparent.end(), sortBackToFront);
}

bool KrakenPipeline::init(RenderContext &ctx)
{
    if (initialized)
    {
        return true;
    }

    const bool ready = depthPrepass.init(ctx) && tileLightCull.init(ctx)
                       && ambientOcclusion.init(ctx) && ssr.init(ctx) && forwardGeometry.init(ctx) && bloom.init(ctx)
                       && postProcess.init(ctx) && smaa.init(ctx) && editorScene.init(ctx)
                       && debugLine.init(ctx) && editorOverlay.init(ctx);

    if (!ready)
    {
        Log::Print("FAILED TO INITIALIZE KRAKEN PIPELINE", "KrakenPipeline", LogType::LOG_ERROR);
        initialized = true;
        shutdown();
        return false;
    }
                    

    initialized = true;
    return true;
}

void KrakenPipeline::execute(RenderContext &ctx, const RenderScene &scene, const RenderView &view)
{
    if (!initialized)
    {
        return;
    }

    lastFrameOutputs = FrameOutputs{};
    ctx.getShadows().render(scene, view, ctx.getLights().pointShadowLightIndices(), ctx.getLights().spotShadowLightIndices());
    if (depthPrepassEnabled)
    {
        lastFrameOutputs.depthPrepassCompleted = depthPrepass.execute(ctx, scene, view);
    }

    lastFrameOutputs.tileCullingCompleted = tileLightCull.execute(ctx, scene, view);
    lastFrameOutputs.aoTexture =
        ambientOcclusion.execute(ctx, scene, view, lastFrameOutputs.depthPrepassCompleted);
    lastFrameOutputs.ssrTexture =
        ssr.execute(ctx, scene, view, lastFrameOutputs.depthPrepassCompleted);
    forwardGeometry.executeOpaque(ctx, scene, view,
                                  lastFrameOutputs.depthPrepassCompleted,
                                  lastFrameOutputs.tileCullingCompleted,
                                  lastFrameOutputs.aoTexture,
                                  lastFrameOutputs.ssrTexture);

    if (scene.environment.backgroundMode == BackgroundMode::Sky)
    {
        ctx.getSkybox().draw(view.view, view.projection, glm::radians(scene.environment.skyRotationDegrees),
                          std::max(scene.environment.backgroundEnergy, 0.0f));
    }

    forwardGeometry.executeTransparent(ctx, scene, view,
                                       lastFrameOutputs.aoTexture,
                                       lastFrameOutputs.ssrTexture);
    if (viewmodelPassEnabled)
    {
        forwardGeometry.executeViewmodel(ctx, scene, view);
    }

    ctx.resolveSceneColorIfMsaa();
    ssr.captureSceneColorHistory(ctx, scene, view);
    lastFrameOutputs.ssrHistoryValid = ssr.isHistoryValid();
    lastFrameOutputs.bloomTexture = bloom.execute(ctx, scene, view);
    postProcess.execute(ctx, scene, view, lastFrameOutputs.bloomTexture);
    smaa.execute(ctx, scene, view);
    editorScene.execute(ctx, scene, view, editorOverlay.getOutlineShader());
    debugLine.execute(ctx, scene, view);
    editorOverlay.execute(ctx, scene, view);

    ctx.getOutputFramebuffer().unbind();
    glViewport(0,0, static_cast<GLsizei>(view.width), static_cast<GLsizei>(view.height));
    glClearColor(view.screenClearColor.r, view.screenClearColor.g, view.screenClearColor.b, view.screenClearColor.a);
    glClear(GL_COLOR_BUFFER_BIT);
    ctx.getOutputFramebuffer().blitToScreen(view.destX, view.destY, view.width, view.height);
}

void KrakenPipeline::shutdown()
{
    lastFrameOutputs = FrameOutputs{};
    if (!initialized)
    {
        return;
    }

    editorOverlay.shutdown();
    debugLine.shutdown();
    editorScene.shutdown();
    smaa.shutdown();
    postProcess.shutdown();
    bloom.shutdown();
    forwardGeometry.shutdown();
    ssr.shutdown();
    ambientOcclusion.shutdown();
    tileLightCull.shutdown();
    depthPrepass.shutdown();
    initialized = false;
}
} // namespace Cthulhu::Rendering