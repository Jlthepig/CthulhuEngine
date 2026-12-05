#include "krakenPipeline.hpp"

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