#include <algorithm>
#include <cmath>
#include <vector>

#include "editorShell.hpp"

#include "components.hpp"
#include "engine.hpp"
#include "scene.hpp"
#include "session.hpp"

namespace Cthulhu::Editor
{
namespace
{
constexpr float PI = 3.14159265359f;

glm::vec3 safeNormalize(const glm::vec3 &v, const glm::vec3 &fallback)
{
    const float len = glm::length(v);
    return len > 1e-4f ? (v / len) : fallback;
}

void drawCircle(Rendering::Renderer &renderer,
                const glm::vec3 &center,
                const glm::vec3 &axisA,
                const glm::vec3 &axisB,
                float radius,
                const glm::vec3 &color,
                int segments = 32)
{
    for (int i = 0; i < segments; ++i)
    {
        const float a0 = 2.0f * PI * static_cast<float>(i) / static_cast<float>(segments);
        const float a1 = 2.0f * PI * static_cast<float>(i + 1) / static_cast<float>(segments);
        const glm::vec3 p0 = center + (axisA * std::cos(a0) + axisB * std::sin(a0)) * radius;
        const glm::vec3 p1 = center + (axisA * std::cos(a1) + axisB * std::sin(a1)) * radius;
        renderer.addDebugLine(p0, p1, color);
    }
}

void drawArrow(Rendering::Renderer &renderer,
               const glm::vec3 &origin,
               const glm::vec3 &dir,
               const glm::vec3 &side,
               float length,
               const glm::vec3 &color)
{
    const glm::vec3 tip = origin + dir * length;
    renderer.addDebugLine(origin, tip, color);
    const float head = length * 0.22f;
    renderer.addDebugLine(tip, tip - dir * head + side * (head * 0.55f), color);
    renderer.addDebugLine(tip, tip - dir * head - side * (head * 0.55f), color);
}

glm::vec3 displayLightColor(const glm::vec3 &color)
{
    const float maxC = std::max({color.r, color.g, color.b, 0.001f});
    return maxC < 0.25f ? glm::vec3(1.0f, 0.92f, 0.65f) : glm::clamp(color / std::max(maxC, 1.0f), 0.25f, 1.0f);
}
} // namespace

void EditorShell::createLight(Context &ctx, Engine &engine, Scribe::Session &session, Scribe::LightEntityKind kind)
{
    auto *scene = engine.getActiveScene();
    if (!scene || engine.isPlaying() || session.transformEditActive())
        return;

    const auto position = viewportPanelUI.spawnPosition(ctx, engine, sceneNode);
    if (!position)
    {
        contentBrowserUI.reportError(ctx, "No place to put the light. Show the scene in the viewport and try again.");
        return;
    }

    glm::vec3 spawnPos = *position;
    spawnPos.y += (kind == Scribe::LightEntityKind::Directional) ? 2.5f : 1.5f;

    session.endMerge();
    const auto placed = session.placeLight(kind, spawnPos);
    if (!placed.ok())
    {
        contentBrowserUI.reportError(ctx, placed.result.error);
        return;
    }

    pendingEntitySelection = {placed.id};
    pendingEntitySelectionGeneration = engine.getSceneGeneration();
    contentBrowserUI.reportError(ctx, "");
}

void EditorShell::createSceneEnvironment(Context &ctx, Engine &engine, Scribe::Session &session)
{
    auto *scene = engine.getActiveScene();
    if (!scene || engine.isPlaying() || session.transformEditActive())
        return;

    session.endMerge();
    const auto placed = session.placeSceneEnvironment();
    if (!placed.ok())
    {
        contentBrowserUI.reportError(ctx, placed.result.error);
        return;
    }

    pendingEntitySelection = {placed.id};
    pendingEntitySelectionGeneration = engine.getSceneGeneration();
    contentBrowserUI.reportError(ctx, "");
}

void EditorShell::updateLightGizmos(Engine &engine)
{
    auto &renderer = engine.getRenderer();
    auto *scene = engine.getActiveScene();
    if (engine.isPlaying() || !scene)
    {
        renderer.setBillboardIcons({});
        return;
    }

    std::vector<Rendering::BillboardIcon> icons;
    const auto &selection = hierarchyPanelUI.selection();
    const auto isSelected = [&](Scene::EntityId id) {
        return std::find(selection.begin(), selection.end(), id) != selection.end();
    };

    scene->getWorld().each([&](flecs::entity entity, const Scene::TransformComponent &transform) {
        if (!entity.has<Scene::TagActive>())
            return;

        const auto *identity = entity.try_get<Scene::EntityIdentityComponent>();
        const Scene::EntityId id = identity ? identity->id : Scene::EntityId{};
        const bool selected = id.isValid() && isSelected(id);

        const glm::mat4 &m = transform.cachedModelMatrix;
        const glm::vec3 pos = glm::vec3(m[3]);
        const glm::vec3 right = safeNormalize(glm::vec3(m[0]), {1.0f, 0.0f, 0.0f});
        const glm::vec3 up = safeNormalize(glm::vec3(m[1]), {0.0f, 1.0f, 0.0f});
        const glm::vec3 forward = safeNormalize(-glm::vec3(m[2]), {0.0f, 0.0f, -1.0f});

        if (const auto *dir = entity.try_get<Scene::DirectionalLightComponent>())
        {
            const glm::vec3 col = displayLightColor(dir->color);
            icons.push_back({pos, glm::vec4(col, 1.0f), selected ? 1.15f : 1.0f, 0});
            if (selected)
            {
                drawArrow(renderer, pos, forward, right, 2.2f, col);
                for (const glm::vec3 offset : {right * 0.35f, -right * 0.35f, up * 0.35f, -up * 0.35f})
                    drawArrow(renderer, pos + offset, forward, right, 1.8f, col * 0.8f);
            }
        }

        if (const auto *point = entity.try_get<Scene::PointLightComponent>())
        {
            const glm::vec3 col = displayLightColor(point->color);
            icons.push_back({pos, glm::vec4(col, 1.0f), selected ? 1.15f : 1.0f, 1});
            if (selected)
            {
                const float r = std::max(point->radius, 0.1f);
                drawCircle(renderer, pos, {1, 0, 0}, {0, 1, 0}, r, col);
                drawCircle(renderer, pos, {1, 0, 0}, {0, 0, 1}, r, col);
                drawCircle(renderer, pos, {0, 1, 0}, {0, 0, 1}, r, col);
            }
        }

        if (const auto *spot = entity.try_get<Scene::SpotLightComponent>())
        {
            const glm::vec3 col = displayLightColor(spot->color);
            icons.push_back({pos, glm::vec4(col, 1.0f), selected ? 1.15f : 1.0f, 2});
            if (selected)
            {
                const float range = std::max(spot->range, 0.1f);
                const float innerDeg = std::clamp(spot->innerConeDegrees, 0.5f, 89.0f);
                const float outerDeg = std::clamp(std::max(spot->outerConeDegrees, innerDeg + 0.5f), 1.0f, 89.5f);
                const float outerR = range * std::tan(glm::radians(outerDeg));
                const float innerR = range * std::tan(glm::radians(innerDeg));
                const glm::vec3 endCenter = pos + forward * range;

                drawCircle(renderer, endCenter, right, up, outerR, col);
                drawCircle(renderer, endCenter, right, up, innerR, col * 0.65f);
                renderer.addDebugLine(pos, endCenter + right * outerR, col);
                renderer.addDebugLine(pos, endCenter - right * outerR, col);
                renderer.addDebugLine(pos, endCenter + up * outerR, col);
                renderer.addDebugLine(pos, endCenter - up * outerR, col);
            }
        }

        if (const auto *area = entity.try_get<Scene::AreaLightComponent>())
        {
            const glm::vec3 col = displayLightColor(area->color);
            icons.push_back({pos, glm::vec4(col, 1.0f), selected ? 1.15f : 1.0f, 3});
            if (selected)
            {
                const glm::vec3 rVec = right * (std::max(area->width, 0.05f) * 0.5f);
                const glm::vec3 uVec = up * (std::max(area->height, 0.05f) * 0.5f);
                const glm::vec3 p0 = pos - rVec - uVec;
                const glm::vec3 p1 = pos + rVec - uVec;
                const glm::vec3 p2 = pos + rVec + uVec;
                const glm::vec3 p3 = pos - rVec + uVec;

                renderer.addDebugLine(p0, p1, col);
                renderer.addDebugLine(p1, p2, col);
                renderer.addDebugLine(p2, p3, col);
                renderer.addDebugLine(p3, p0, col);
                drawArrow(renderer, pos, forward, right, 1.2f, col);
                if (area->twoSided)
                    drawArrow(renderer, pos, -forward, right, 1.2f, col * 0.75f);
            }
        }
    });

    renderer.setBillboardIcons(icons);
}
} // namespace Cthulhu::Editor