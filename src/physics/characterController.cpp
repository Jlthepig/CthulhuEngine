#include <Jolt/Jolt.h>
#include <Jolt/Physics/Character/CharacterVirtual.h>
#include <Jolt/Physics/Collision/Shape/CapsuleShape.h>
#include <Jolt/Physics/Collision/Shape/RotatedTranslatedShape.h>

#include <cmath>

#include <flecs.h>

#include "characterController.hpp"
#include "components.hpp"
#include "physics.hpp"
#include "transformUtils.hpp"

namespace Cthulhu::Physics
{

namespace
{
int liveCharacterCount = 0;
}

bool CharacterController::createRuntime(flecs::entity entity, PhysicsWorld &physicsWorld)
{
    if (!entity.has<Scene::CharacterControllerComponent>() || !entity.has<Scene::TransformComponent>())
    {
        return false;
    }

    JPH::PhysicsSystem *physicsSystem = physicsWorld.getPhysicsSystem();
    if (!physicsSystem)
    {
        return false;
    }

    const auto &config = entity.get<Scene::CharacterControllerComponent>();
    const Scene::WorldTransform transform = Scene::getWorldTransform(entity);
    const glm::vec3 worldPosition(transform.matrix[3]);
    const glm::quat &rot = transform.rotation;
    const float rotLenSq = glm::dot(rot, rot);
    if (!std::isfinite(worldPosition.x) || !std::isfinite(worldPosition.y) || !std::isfinite(worldPosition.z) ||
        !std::isfinite(rot.w) || !std::isfinite(rot.x) || !std::isfinite(rot.y) || !std::isfinite(rot.z) ||
        !std::isfinite(rotLenSq) || rotLenSq <= 0.0f)
    {
        return false;
    }
    const glm::quat normRot = glm::normalize(rot);

    JPH::CapsuleShapeSettings capsuleSettings(config.capsuleHeight * 0.5f, config.capsuleRadius);

    auto capsuleShape = capsuleSettings.Create();
    if (capsuleShape.HasError())
    {
        return false;
    }

    JPH::RotatedTranslatedShapeSettings offsetSettings(
        JPH::Vec3(0.0f, config.capsuleRadius + config.capsuleHeight * 0.5f, 0.0f),
        JPH::Quat::sIdentity(),
        capsuleShape.Get());

    auto offsetShape = offsetSettings.Create();
    if (offsetShape.HasError())
    {
        return false;
    }

    JPH::CharacterVirtualSettings settings;
    settings.mMaxSlopeAngle = JPH::DegreesToRadians(config.maxWalkableSlope);
    settings.mMaxStrength = config.maxPushStrength;
    settings.mShape = offsetShape.Get();
    settings.mUp = JPH::Vec3::sAxisY();
    settings.mCharacterPadding = 0.02f;

    auto *character = new JPH::CharacterVirtual(
        &settings,
        JPH::RVec3(worldPosition.x, worldPosition.y, worldPosition.z),
        JPH::Quat(normRot.x, normRot.y, normRot.z, normRot.w),
        physicsSystem);

    ++liveCharacterCount;

    if (entity.has<Scene::CharacterControllerRuntimeComponent>())
    {
        auto &oldRuntime = entity.get_mut<Scene::CharacterControllerRuntimeComponent>();

        destroyCharacter(oldRuntime.character);
        oldRuntime.character = nullptr;
    }

    Scene::CharacterControllerRuntimeComponent runtime;
    runtime.character = character;
    runtime.prevPos = worldPosition;
    runtime.currentPos = worldPosition;

    entity.set(runtime);
    return true;
}

void CharacterController::teleport(flecs::entity entity, const glm::vec3 &position)
{
    if (!entity.has<Scene::CharacterControllerRuntimeComponent>())
    {
        return;
    }

    auto &runtime = entity.get_mut<Scene::CharacterControllerRuntimeComponent>();

    if (runtime.character)
    {
        runtime.character->SetPosition(JPH::RVec3(position.x, position.y, position.z));
    }
    runtime.prevPos = position;
    runtime.currentPos = position;
    runtime.verticalVelocity = 0.0f;
}

void CharacterController::destroyRuntime(flecs::entity entity)
{
    if (entity.has<Scene::CharacterControllerRuntimeComponent>())
    {
        entity.remove<Scene::CharacterControllerRuntimeComponent>();
    }
}

void CharacterController::destroyCharacter(JPH::CharacterVirtual *character)
{
    if (!character)
    {
        return;
    }

    delete character;
    --liveCharacterCount;
}

int CharacterController::getLiveCharacterCount()
{
    return liveCharacterCount;
}

} // namespace Cthulhu::Physics
