#include <cmath>
#include <string>

#include <glm.hpp>

#include "components.hpp"
#include "engine.hpp"
#include "session.hpp"

namespace Cthulhu::Scribe
{
namespace
{
std::string uniqueLightName(const Scene::Scene &scene, const std::string &base)
{
    if (!scene.findEntityByName(base))
        return base;

    for (std::size_t suffix = 2;; ++suffix)
    {
        std::string candidate = base + " " + std::to_string(suffix);
        if (!scene.findEntityByName(candidate))
            return candidate;
    }
}

const char *defaultBaseName(LightEntityKind kind) noexcept
{
    switch (kind)
    {
        case LightEntityKind::Directional:
            return "Directional Light";
        case LightEntityKind::Point:
            return "Point Light";
        case LightEntityKind::Spot:
            return "Spot Light";
        case LightEntityKind::Area:
        default:
            return "Area Light";
    }
}

glm::vec3 defaultRotationFor(LightEntityKind kind) noexcept
{
    switch (kind)
    {
        case LightEntityKind::Directional:
            return {glm::radians(-45.0f), glm::radians(-35.0f), 0.0f};
        case LightEntityKind::Spot:
        case LightEntityKind::Area:
            return {glm::radians(-90.0f), 0.0f, 0.0f}; // Aim downward along -Y
        case LightEntityKind::Point:
        default:
            return {0.0f, 0.0f, 0.0f};
    }
}

class PlaceLightCommand final : public Command
{
  public:
    PlaceLightCommand(Scene::EntityId entityId,
                      LightEntityKind kind,
                      std::string entityName,
                      glm::vec3 position,
                      glm::vec3 rotation)
        : entityId(entityId), kind(kind), entityName(std::move(entityName)), position(position), rotation(rotation)
    {}

    std::string_view name() const override
    {
        return "Create Light";
    }

    Result apply(Context &context) override
    {
        auto &scene = context.scene;
        auto entity = scene.createEntityWithId(entityId, entityName);
        if (!entity)
            return Result::failed("FAILED TO CREATE LIGHT ENTITY");

        entity->set(Scene::TransformComponent{.position = position, .rotation = rotation});

        switch (kind)
        {
            case LightEntityKind::Directional:
                entity->set(Scene::DirectionalLightComponent{});
                break;
            case LightEntityKind::Point:
                entity->set(Scene::PointLightComponent{});
                break;
            case LightEntityKind::Spot:
                entity->set(Scene::SpotLightComponent{});
                break;
            case LightEntityKind::Area:
                entity->set(Scene::AreaLightComponent{});
                break;
        }

        context.emit(ChangeType::EntityCreated, entityId);
        return Result::applied();
    }

    Result revert(Context &context) override
    {
        if (!context.scene.destroyEntity(entityId))
            return Result::failed("LIGHT ENTITY DOES NOT EXIST");

        context.emit(ChangeType::EntityDestroyed, entityId);
        return Result::applied();
    }

    private:
    Scene::EntityId entityId;
    LightEntityKind kind;
    std::string entityName;
    glm::vec3 position;
    glm::vec3 rotation;
};

class PlaceSceneEnvironmentCommand final : public Command
{
  public:
    PlaceSceneEnvironmentCommand(Scene::EntityId entityId,
                                 std::string entityName,
                                 Scene::SceneEnvironmentComponent initial)
        : entityId(entityId), entityName(std::move(entityName)), initial(std::move(initial))
    {}

    std::string_view name() const override
    {
        return "Create Scene Environment";
    }

    Result apply(Context &context) override
    {
        auto entity = context.scene.createEntityWithId(entityId, entityName);
        if (!entity)
            return Result::failed("FAILED TO CREATE SCENE ENVIRONMENT ENTITY");

        entity->set(Scene::TransformComponent{});
        entity->set(initial);
        context.emit(ChangeType::EntityCreated, entityId);
        return Result::applied();
    }

    Result revert(Context &context) override
    {
        if (!context.scene.destroyEntity(entityId))
            return Result::failed("SCENE ENVIRONMENT ENTITY DOES NOT EXIST");

        context.emit(ChangeType::EntityDestroyed, entityId);
        return Result::applied();
    }

  private:
    Scene::EntityId entityId;
    std::string entityName;
    Scene::SceneEnvironmentComponent initial;
};
} // namespace

EntityResult Session::placeLight(LightEntityKind kind, glm::vec3 position, std::optional<glm::vec3> rotationOverride)
{
    if (!std::isfinite(position.x) || !std::isfinite(position.y) || !std::isfinite(position.z))
        return {Result::failed("INVALID LIGHT PLACEMENT"), {}};

    const glm::vec3 rot = rotationOverride.value_or(defaultRotationFor(kind));
    if (!std::isfinite(rot.x) || !std::isfinite(rot.y) || !std::isfinite(rot.z))
        return {Result::failed("INVALID LIGHT ROTATION"), {}};

    auto *scene = syncScene();
    if (!scene)
        return {Result::failed("NO ACTIVE SCENE"), {}};

    auto id = Scene::generateEntityId();
    while (scene->isEntityAlive(id))
        id = Scene::generateEntityId();

    const std::string entityName = uniqueLightName(*scene, defaultBaseName(kind));
    Result result = execute(std::make_unique<PlaceLightCommand>(id, kind, entityName, position, rot));
    return {result, result.status == Result::Status::Applied ? id : Scene::EntityId{}};
}

EntityResult Session::placeSceneEnvironment()
{
    auto *scene = syncScene();
    if (!scene)
        return {Result::failed("NO ACTIVE SCENE"), {}};

    auto id = Scene::generateEntityId();
    while (scene->isEntityAlive(id))
        id = Scene::generateEntityId();

    Scene::SceneEnvironmentComponent initial{};
    if (const auto *project = engine.getProject())
    {
        static_cast<Rendering::SceneEnvironmentSettings &>(initial) =
            Rendering::makeFallbackEnvironment(project->getConfig().rendering);
    }

    const std::string entityName = uniqueLightName(*scene, "Scene Environment");
    Result result = execute(std::make_unique<PlaceSceneEnvironmentCommand>(id, entityName, std::move(initial)));
    return {result, result.status == Result::Status::Applied ? id : Scene::EntityId{}};
}
} // namespace Cthulhu::Scribe