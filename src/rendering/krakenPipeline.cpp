#include "krakenPipeline.hpp"
#include "materialAsset.hpp"
#include "model.hpp"

#include <algorithm>
#include <limits>
#include <string>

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

void KrakenPipeline::addPass(std::unique_ptr<RenderPass> pass)
{
    if (!pass)
    {
        return;
    }
    passes_.push_back(std::move(pass));
}

bool KrakenPipeline::init(RenderContext &ctx)
{
    if (initialized_)
    {
        return true;
    }

    for (std::size_t i = 0; i < passes_.size(); ++i)
    {
        if (!passes_[i]->init(ctx))
        {
            Log::Print("FAILED TO INITIALIZE RENDER PASS: " + std::string(passes_[i]->name()),
                       "KrakenPipeline",
                       LogType::LOG_ERROR);
            for (std::size_t j = i; j > 0; --j)
            {
                passes_[j - 1]->shutdown();
            }
            return false;
        }
    }

    initialized_ = true;
    return true;
}

void KrakenPipeline::execute(RenderContext &ctx, const RenderScene &scene, const RenderView &view)
{
    if (!initialized_)
    {
        return;
    }

    for (const auto &pass : passes_)
    {
        if (pass->isEnabled())
        {
            pass->execute(ctx, scene, view);
        }
    }
}

void KrakenPipeline::shutdown()
{
    if (initialized_)
    {
        for (std::size_t i = passes_.size(); i > 0; --i)
        {
            passes_[i - 1]->shutdown();
        }
        initialized_ = false;
    }
    passes_.clear();
}

RenderPass *KrakenPipeline::findPass(std::string_view passName) const noexcept
{
    for (const auto &pass : passes_)
    {
        if (pass->name() == passName)
        {
            return pass.get();
        }
    }
    return nullptr;
}

std::size_t KrakenPipeline::passCount() const noexcept
{
    return passes_.size();
}

RenderPass *KrakenPipeline::passAt(std::size_t index) const noexcept
{
    return index < passes_.size() ? passes_[index].get() : nullptr;
}

bool KrakenPipeline::isInitialized() const noexcept
{
    return initialized_;
}
} // namespace Cthulhu::Rendering