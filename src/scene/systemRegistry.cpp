#include <Jolt/Jolt.h>
#include <Jolt/Physics/Character/CharacterVirtual.h>
#include <gtc/matrix_transform.hpp>
#include <gtx/euler_angles.hpp>

#include "audio.hpp"
#include "characterController.hpp"
#include "components.hpp"
#include "engine.hpp"
#include "physics.hpp"
#include "systemRegistry.hpp"
#include "transformUtils.hpp"

namespace Cthulhu::Scene
{

namespace
{
static bool createPhysicsRuntime(flecs::entity entity, Cthulhu::Engine *engine)
{
    if (!entity.has<PhysicsComponent>() || !entity.has<TransformComponent>())
    {
        return false;
    }

    const auto &physics = entity.get<PhysicsComponent>();
    const WorldTransform transform = getWorldTransform(entity);

    std::optional<uint32_t> bodyId;

    switch (physics.type)
    {
        case PhysicsBodyType::Static: {
            bodyId = engine->getPhysicsWorld().addStaticBox(glm::vec3(transform.matrix[3]),
                                                            transform.rotation,
                                                            physics.halfExtent);
            break;
        }

        case PhysicsBodyType::Dynamic: {
            bodyId = engine->getPhysicsWorld().addDynamicBox(glm::vec3(transform.matrix[3]),
                                                             transform.rotation,
                                                             physics.halfExtent,
                                                             physics.mass);
            break;
        }
    }

    if (!bodyId)
    {
        if (entity.has<PhysicsRuntimeComponent>())
        {
            entity.remove<PhysicsRuntimeComponent>();
        }
        return false;
    }

    if (const auto *oldRuntime = entity.try_get<PhysicsRuntimeComponent>())
    {
        if (oldRuntime->bodyId)
        {
            engine->getPhysicsWorld().removeBody(*oldRuntime->bodyId);
        }
    }

    entity.set(PhysicsRuntimeComponent{.bodyId = bodyId});
    return true;
}
} // namespace

void RegisterCoreSystems(flecs::world &world, Cthulhu::Engine *engineContext)
{
    // << mesh >>
    world.observer<MeshComponent>("MeshRuntimeCreateObserver")
        .event(flecs::OnSet)
        .each([engineContext](flecs::entity entity, MeshComponent &mesh) {
            auto &assetManager = engineContext->getAssetManager();

            const Assets::ModelHandle handle = mesh.modelPath.empty() ? Assets::ModelHandle{}
                                                                      : assetManager.acquireModel(mesh.modelPath);
            if (!handle.isValid())
            {
                entity.remove<MeshRuntimeComponent>();
                return;
            }

            const Assets::MaterialAssetHandle materialHandle =
                mesh.materialPath.empty() ? Assets::MaterialAssetHandle{}
                                          : assetManager.acquireMaterialAsset(mesh.materialPath);

            if (const auto *oldRuntime = entity.try_get<MeshRuntimeComponent>())
            {
                assetManager.releaseModel(oldRuntime->model);
                assetManager.releaseMaterialAsset(oldRuntime->material);
            }

            entity.set(MeshRuntimeComponent{handle, materialHandle});
        });

    world.observer<MeshComponent>("MeshRuntimeRemoveObserver")
        .event(flecs::OnRemove)
        .each([](flecs::entity entity, MeshComponent &) { entity.remove<MeshRuntimeComponent>(); });

    world.observer<MeshRuntimeComponent>("MeshRuntimeCleanupObserver")
        .event(flecs::OnRemove)
        .each([engineContext](flecs::entity, MeshRuntimeComponent &runtime) {
            auto &assetManager = engineContext->getAssetManager();
            assetManager.releaseModel(runtime.model);
            assetManager.releaseMaterialAsset(runtime.material);
        });

    // << physics >>
    world.observer<PhysicsComponent>("PhysicsRuntimeCreateObserver")
        .event(flecs::OnSet)
        .each(
            [engineContext](flecs::entity entity, PhysicsComponent &) { createPhysicsRuntime(entity, engineContext); });

    world.system<TransformComponent, const PhysicsComponent, const PhysicsRuntimeComponent>("PhysicsSyncSystem")
        .each([engineContext](flecs::entity entity,
                              TransformComponent &transform,
                              const PhysicsComponent &physics,
                              const PhysicsRuntimeComponent &runtime) {
            if (physics.type != PhysicsBodyType::Dynamic || !runtime.bodyId ||
                entity.has<CharacterControllerComponent>())
            {
                return;
            }

            const auto bodyTransform = engineContext->getPhysicsWorld().getBodyTransform(*runtime.bodyId);

            const auto localPosition = worldPositionToLocal(entity, bodyTransform.position);

            if (!localPosition)
                return;

            const glm::quat localQuat = worldRotationToLocal(entity, bodyTransform.rotation);

            glm::vec3 euler{};
            glm::extractEulerAngleXYZ(glm::mat4_cast(localQuat), euler.x, euler.y, euler.z);

            if (!std::isfinite(euler.x) || !std::isfinite(euler.y) || !std::isfinite(euler.z))
            {
                return;
            }

            transform.position = *localPosition;
            transform.rotation = euler;
        })
        .add<GameplaySystem>();

    world.observer<PhysicsComponent>("PhysicsRuntimeRemoveObserver")
        .event(flecs::OnRemove)
        .each([](flecs::entity entity, PhysicsComponent &) { entity.remove<PhysicsRuntimeComponent>(); });

    world.observer<PhysicsRuntimeComponent>("PhysicsCleanupObserver")
        .event(flecs::OnRemove)
        .each([engineContext](flecs::entity, PhysicsRuntimeComponent &runtime) {
            if (runtime.bodyId)
            {
                engineContext->getPhysicsWorld().removeBody(*runtime.bodyId);
            }
        });

    // << character >>
    world.observer<CharacterControllerComponent>("CharacterControllerRuntimeCreateObserver")
        .event(flecs::OnSet)
        .each([engineContext](flecs::entity entity, CharacterControllerComponent &) {
            Physics::CharacterController::createRuntime(entity, engineContext->getPhysicsWorld());
        });

    world.system<CharacterControllerRuntimeComponent, TransformComponent>("CharacterInterpolationSystem")
        .each([engineContext](flecs::entity entity,
                              CharacterControllerRuntimeComponent &runtime,
                              TransformComponent &transform) {
            const float alpha = engineContext->getSimulationState() == SimulationState::Stepping
                                    ? 1.0f
                                    : engineContext->getPhysicsWorld().getInterpolationAlpha();

            const auto localPosition =
                worldPositionToLocal(entity, glm::mix(runtime.prevPos, runtime.currentPos, alpha));

            if (localPosition)
                transform.position = *localPosition;
        })
        .add<GameplaySystem>();

    world.observer<CharacterControllerComponent>("CharacterControllerRuntimeRemoveObserver")
        .event(flecs::OnRemove)
        .each([](flecs::entity entity, CharacterControllerComponent &) {
            if (entity.has<CharacterControllerRuntimeComponent>())
            {
                entity.remove<CharacterControllerRuntimeComponent>();
            }
        });

    world.observer<CharacterControllerRuntimeComponent>("CharacterControllerCleanupObserver")
        .event(flecs::OnRemove)
        .each([](flecs::entity, CharacterControllerRuntimeComponent &runtime) {
            Physics::CharacterController::destroyCharacter(runtime.character);
            runtime.character = nullptr;
        });

    // << transform >>
    world.system<TransformComponent, const TransformComponent *>("TransformSystem")
        .term_at(1)
        .parent()
        .cascade()
        .each([](TransformComponent &transform, const TransformComponent *parentTransform) {
            const glm::mat4 localMatrix = composeLocalMatrix(transform, localRotationMatrix(transform.rotation));

            if (parentTransform)
            {
                transform.cachedModelMatrix = parentTransform->cachedModelMatrix * localMatrix;
            }
            else
            {
                transform.cachedModelMatrix = localMatrix;
            }

            const float det = glm::determinant(glm::mat3(transform.cachedModelMatrix));
            if (!std::isfinite(det) || det == 0.0f)
            {
                transform.cachedNormalMatrix = glm::mat4(1.0f);
            }
            else
            {
                transform.cachedNormalMatrix = glm::transpose(glm::inverse(transform.cachedModelMatrix));
            }
        });

    // << weapon >>
    world.observer<WeaponComponent>("WeaponRuntimeCreateObserver")
        .event(flecs::OnSet)
        .each([engineContext](flecs::entity entity, WeaponComponent &weapon) {
            auto &assets = engineContext->getAssetManager();
            const Assets::WeaponDefinitionHandle handle =
                weapon.definitionPath.empty() ? Assets::WeaponDefinitionHandle{}
                                              : assets.acquireWeaponDefinition(weapon.definitionPath);
            if (!handle.isValid())
            {
                entity.remove<WeaponRuntimeComponent>();
                return;
            }

            WeaponRuntimeComponent runtime{};
            if (const auto *old = entity.try_get<WeaponRuntimeComponent>())
            {
                if (old->definition == handle)
                {
                    runtime = *old;
                }
                assets.releaseWeaponDefinition(old->definition);
            }
            runtime.definition = handle;
            entity.set(runtime);
        });

    world
        .system<const WeaponComponent, WeaponRuntimeComponent, const TransformComponent, const CameraComponent>(
            "WeaponSystem")
        .each([engineContext](flecs::iter &it,
                              size_t,
                              const WeaponComponent &,
                              WeaponRuntimeComponent &runtime,
                              const TransformComponent &transform,
                              const CameraComponent &) {
            runtime.timeSinceLastShot += it.delta_time();

            if (!runtime.wantsToFire)
            {
                return;
            }

            const Assets::WeaponDefinition *definition =
                engineContext->getAssetManager().getWeaponDefinition(runtime.definition);
            if (!definition || definition->fireRate <= 0.0f)
            {
                runtime.wantsToFire = false;
                return;
            }

            const float cooldown = 1.0f / definition->fireRate;

            if (runtime.timeSinceLastShot >= cooldown)
            {
                const glm::vec3 origin = glm::vec3(transform.cachedModelMatrix[3]);
                const glm::vec3 rawForward = -glm::vec3(transform.cachedModelMatrix[2]);
                const float forwardLenSq = glm::dot(rawForward, rawForward);
                if (forwardLenSq > 1e-12f)
                {
                    const glm::vec3 forward = rawForward / std::sqrt(forwardLenSq);

                    Physics::RaycastHitInfo hit =
                        engineContext->getPhysicsWorld().raycast(origin, forward, definition->maxRange);

                    if (!hit.didHit)
                    {
                        hit.position = origin + forward * definition->maxRange;
                        hit.distance = definition->maxRange;
                    }

                    engineContext->triggerRaycastCallback(hit);

                    runtime.timeSinceLastShot = 0.0f;
                }
            }

            runtime.wantsToFire = false;
        })
        .add<GameplaySystem>();

    world.observer<WeaponComponent>("WeaponRuntimeRemoveObserver")
        .event(flecs::OnRemove)
        .each([](flecs::entity entity, WeaponComponent &) { entity.remove<WeaponRuntimeComponent>(); });

    world.observer<WeaponRuntimeComponent>("WeaponCleanupObserver")
        .event(flecs::OnRemove)
        .each([engineContext](flecs::entity, WeaponRuntimeComponent &runtime) {
            engineContext->getAssetManager().releaseWeaponDefinition(runtime.definition);
        });

    // << audio >>
    world.observer<AudioSourceComponent>("AudioRuntimeCreateObserver")
        .event(flecs::OnSet)
        .each([engineContext](flecs::entity entity, AudioSourceComponent &source) {
            auto &assets = engineContext->getAssetManager();

            const Assets::AudioClipHandle clip = source.filePath.empty() ? Assets::AudioClipHandle{}
                                                                         : assets.acquireAudioClip(source.filePath);

            if (!clip.isValid())
            {
                entity.remove<AudioSourceRuntimeComponent>();
                return;
            }

            AudioSourceRuntimeComponent runtime{};

            if (const auto *old = entity.try_get<AudioSourceRuntimeComponent>())
            {
                if (old->clip == clip)
                {
                    runtime = *old;

                    if (runtime.isPlaying && runtime.soundInstanceId != 0)
                    {
                        Core::Audio::setSoundSettings(runtime.soundInstanceId, source.volume, source.loop);
                    }
                }
                else if (old->isPlaying && old->soundInstanceId != 0)
                {
                    Core::Audio::stopSound(old->soundInstanceId);
                }

                assets.releaseAudioClip(old->clip);
            }

            runtime.clip = clip;
            entity.set(runtime);
        });

    world.system<const AudioSourceComponent, AudioSourceRuntimeComponent>("AudioSystem")
        .each([engineContext](const AudioSourceComponent &source, AudioSourceRuntimeComponent &runtime) {
            if (runtime.isPlaying && !Core::Audio::isSoundActive(runtime.soundInstanceId))
            {
                runtime.isPlaying = false;
                runtime.soundInstanceId = 0;
            }

            if (runtime.playRequested)
            {
                if (runtime.isPlaying && runtime.soundInstanceId != 0)
                {
                    Core::Audio::stopSound(runtime.soundInstanceId);

                    runtime.isPlaying = false;
                    runtime.soundInstanceId = 0;
                }

                const Core::AudioClipData *clip = engineContext->getAssetManager().getAudioClip(runtime.clip);
                if (!clip)
                {
                    runtime.playRequested = false;
                    return;
                }

                runtime.soundInstanceId = Core::Audio::playClip(clip, source.volume, source.loop);

                runtime.isPlaying = runtime.soundInstanceId != 0;
                runtime.playRequested = false;
            }

            if (runtime.stopRequested)
            {
                if (runtime.isPlaying && runtime.soundInstanceId != 0)
                {
                    Core::Audio::stopSound(runtime.soundInstanceId);
                }

                runtime.isPlaying = false;
                runtime.soundInstanceId = 0;
                runtime.stopRequested = false;
            }
        })
        .add<GameplaySystem>();

    world.observer<AudioSourceComponent>("AudioRuntimeRemoveObserver")
        .event(flecs::OnRemove)
        .each([](flecs::entity entity, AudioSourceComponent &) { entity.remove<AudioSourceRuntimeComponent>(); });

    world.observer<AudioSourceRuntimeComponent>("AudioCleanupObserver")
        .event(flecs::OnRemove)
        .each([engineContext](flecs::entity, AudioSourceRuntimeComponent &runtime) {
            if (runtime.isPlaying && runtime.soundInstanceId != 0)
            {
                Core::Audio::stopSound(runtime.soundInstanceId);
            }

            engineContext->getAssetManager().releaseAudioClip(runtime.clip);
        });
}

} // namespace Cthulhu::Scene
