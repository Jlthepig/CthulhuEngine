#pragma once

#include <cmath>
#include <limits>

#include "../testCommon.hpp"

namespace Cthulhu::Validation
{
inline void validatePhysics(Engine& engine, CS::Scene& scene, Results& r)
{
	const auto rejectsInvalidConfig = [](Cthulhu::Physics::PhysicsConfig config) {
		Cthulhu::Physics::PhysicsWorld physics;
		return !physics.init(config) && physics.getPhysicsSystem() == nullptr;
	};
	Cthulhu::Physics::PhysicsConfig invalidConfig;
	invalidConfig.fixedDeltaTime = 0.0f;
	const bool rejectsZeroDelta = rejectsInvalidConfig(invalidConfig);
	invalidConfig.fixedDeltaTime = -1.0f;
	const bool rejectsNegativeDelta = rejectsInvalidConfig(invalidConfig);
	invalidConfig.fixedDeltaTime = std::numeric_limits<float>::quiet_NaN();
	const bool rejectsNonFiniteDelta = rejectsInvalidConfig(invalidConfig);
	invalidConfig.fixedDeltaTime = 1.0f / 60.0f;
	invalidConfig.maxDeltaTime = std::numeric_limits<float>::infinity();
	const bool rejectsNonFiniteMaxDelta = rejectsInvalidConfig(invalidConfig);
	invalidConfig.maxDeltaTime = invalidConfig.fixedDeltaTime * 0.5f;
	const bool rejectsShortMaxDelta = rejectsInvalidConfig(invalidConfig);
	check(r, rejectsZeroDelta && rejectsNegativeDelta && rejectsNonFiniteDelta && rejectsNonFiniteMaxDelta &&
				 rejectsShortMaxDelta,
		  "00 invalid physics timing rejected before allocation");

	const uint32_t base = bodies(engine);
	flecs::entity e = scene.createEntity("V_Physics");
	e.set(CS::PhysicsComponent{CS::PhysicsBodyType::Dynamic, glm::vec3(0.5f), 1.0f});
	const auto* rt = e.try_get<CS::PhysicsRuntimeComponent>();
	check(r, rt && rt->bodyId.has_value(), "01 add PhysicsComponent -> runtime body exists");
	check(r, bodies(engine) == base + 1, "01 add PhysicsComponent -> exactly one Jolt body");
	const auto oldBody = rt ? rt->bodyId : std::nullopt;
	const auto physicalPosition = oldBody ? engine.getPhysicsWorld().getBodyTransform(*oldBody).position : glm::vec3(0.0f);
	e.get_mut<CS::TransformComponent>().position = physicalPosition + glm::vec3(5.0f);
	auto syncSystem = scene.getWorld().lookup("PhysicsSyncSystem");
	ecs_run(scene.getWorld().c_ptr(), syncSystem.id(), 0.0f, nullptr);
	check(r, oldBody && glm::length(e.get<CS::TransformComponent>().position - physicalPosition) < 0.001f,
		  "01 physics sync updates the rendered dynamic body position");
	e.set(CS::PhysicsComponent{CS::PhysicsBodyType::Static, glm::vec3(1.0f), 1.0f});
	rt = e.try_get<CS::PhysicsRuntimeComponent>();
	check(r, rt && rt->bodyId.has_value() && rt->bodyId != oldBody, "02 modify PhysicsComponent -> body rebuilt");
	check(r, bodies(engine) == base + 1, "02 modify PhysicsComponent -> old body destroyed");
	e.remove<CS::PhysicsComponent>();
	check(r, !e.has<CS::PhysicsRuntimeComponent>(), "03 remove PhysicsComponent -> runtime removed");
	check(r, bodies(engine) == base, "03 remove PhysicsComponent -> Jolt body destroyed");
	flecs::entity parent = scene.createEntity("V_PhysicsParent");
	flecs::entity child = scene.createEntity("V_PhysicsChild");
	CS::TransformComponent parentTransform;
	parentTransform.position = glm::vec3(10.0f, 0.0f, 0.0f);
	parentTransform.rotation.z = glm::half_pi<float>();
	parent.set(parentTransform);
	CS::TransformComponent childTransform;
	childTransform.position = glm::vec3(2.0f, 0.0f, 0.0f);
	child.set(childTransform);
	parent.set(CS::PhysicsComponent{});
	child.set(CS::PhysicsComponent{});
	const bool parented = scene.setParent(idOf(child), idOf(parent));
	const auto* childRuntime = child.try_get<CS::PhysicsRuntimeComponent>();
	const auto bodyTransform = childRuntime && childRuntime->bodyId
												  ? engine.getPhysicsWorld().getBodyTransform(*childRuntime->bodyId)
																  : Cthulhu::Physics::BodyTransform{};
	check(r, parented && std::abs(bodyTransform.position.x - 10.0f) < 0.001f &&
				 std::abs(bodyTransform.position.y - 2.0f) < 0.001f,
		  "04 parented physics body uses composed world position");
	check(r, std::abs(bodyTransform.rotation.z) > 0.6f, "04 physics box uses composed world rotation");
	scene.getWorld().progress(0.0f);
	const auto& syncedTransform = child.get<CS::TransformComponent>();
	check(r, std::abs(syncedTransform.position.x - 2.0f) < 0.001f &&
				 std::abs(syncedTransform.position.y) < 0.001f,
		  "04 physics sync converts world position to local space");
	scene.destroyEntity(idOf(parent));
	check(r, bodies(engine) == base, "04 delete physics subtree -> no leaked bodies");
	scene.destroyEntity(idOf(e));
}

inline void validateCharacter(CS::Scene& scene, Results& r)
{
	const int base = characters();
	flecs::entity c = scene.createEntity("V_Character");
	c.set(CS::CharacterControllerComponent{});
	const auto* rt = c.try_get<CS::CharacterControllerRuntimeComponent>();
	check(r, rt && rt->character, "05 add CharacterController -> CharacterVirtual created");
	check(r, characters() == base + 1, "05 add CharacterController -> exactly one CharacterVirtual");
	CS::CharacterControllerComponent config{};
	config.capsuleRadius = 0.5f;
	config.capsuleHeight = 1.5f;
	c.set(config);
	rt = c.try_get<CS::CharacterControllerRuntimeComponent>();
	check(r, rt && rt->character, "06 modify controller -> runtime rebuilt");
	check(r, characters() == base + 1, "06 modify controller -> old CharacterVirtual destroyed once");
	c.remove<CS::CharacterControllerComponent>();
	check(r, !c.has<CS::CharacterControllerRuntimeComponent>(), "05 remove controller -> runtime removed");
	check(r, characters() == base, "05 remove controller -> CharacterVirtual destroyed");
	flecs::entity c2 = scene.createEntity("V_Character2");
	c2.set(CS::CharacterControllerComponent{});
	scene.destroyEntity(idOf(c2));
	check(r, characters() == base, "07 delete character entity -> CharacterVirtual destroyed");
	scene.destroyEntity(idOf(c));
}

inline void validateWeapon(Engine& engine, CS::Scene& scene, Results& r)
{
	if (!ensureTestWeapon(engine))
	{
		check(r, false, "08 weapon fixture setup");
		return;
	}

	auto& assets = engine.getAssetManager();
	const uint32_t baseRefs = assets.getTotalWeaponDefinitionRefCount();

	flecs::entity w = scene.createEntity("V_Weapon");
	w.set(CS::WeaponComponent{std::string(TEST_WEAPON)});
	check(r, w.has<CS::WeaponRuntimeComponent>() && assets.getTotalWeaponDefinitionRefCount() == baseRefs + 1,
		  "08 add WeaponComponent -> runtime created");
	if (w.has<CS::WeaponRuntimeComponent>())
	{
		auto& rt = w.get_mut<CS::WeaponRuntimeComponent>();
		rt.timeSinceLastShot = 42.0f;
		rt.wantsToFire = true;
	}
	auto dupId = scene.duplicateEntity(idOf(w));
	check(r, dupId.has_value(), "08 duplicate weapon entity");
	if (dupId)
	{
		auto dup = scene.findEntity(*dupId);
		const auto* cfg = dup ? dup->try_get<CS::WeaponComponent>() : nullptr;
		const auto* rt = dup ? dup->try_get<CS::WeaponRuntimeComponent>() : nullptr;
		const auto* srcRt = w.try_get<CS::WeaponRuntimeComponent>();
		check(r, cfg && cfg->definitionPath == TEST_WEAPON, "08 duplicate copies weapon authoring data");
		check(r, rt && srcRt && rt->definition == srcRt->definition && rt->timeSinceLastShot == 0.0f &&
					 !rt->wantsToFire && assets.getTotalWeaponDefinitionRefCount() == baseRefs + 2,
			  "08 duplicate shares weapon definition with fresh runtime");
		scene.destroyEntity(*dupId);
	}
	scene.destroyEntity(idOf(w));
	check(r, assets.getTotalWeaponDefinitionRefCount() == baseRefs, "08 destroy weapon releases definition reference");
}

inline void validateAudio(Engine& engine, CS::Scene& scene, Results& r)
{
	const auto* project = engine.getProject();
	std::optional<std::filesystem::path> resolved;
	if (project)
	{
		resolved = project->resolveResourcePath(TEST_AUDIO);
	}
	if (!resolved || !std::filesystem::exists(*resolved))
	{
		Log::Print("SKIP  09 audio checks (set TEST_AUDIO to a real file)", "Validation", LogType::LOG_WARNING);
		return;
	}
	const size_t base = sounds();
	auto play = [&](flecs::entity e)
	{
		e.get_mut<CS::AudioSourceRuntimeComponent>().playRequested = true;
		scene.getWorld().progress(0.0f);
	};
	flecs::entity a = scene.createEntity("V_Audio");
	a.set(CS::AudioSourceComponent{std::string(TEST_AUDIO), 0.0f, true});
	play(a);
	const auto* rt = a.try_get<CS::AudioSourceRuntimeComponent>();
	check(r, rt && rt->isPlaying && rt->soundInstanceId != 0, "09 play request -> sound playing");
	check(r, sounds() == base + 1, "09 play request -> one active sound");
	a.remove<CS::AudioSourceComponent>();
	check(r, !a.has<CS::AudioSourceRuntimeComponent>(), "09 remove AudioSourceComponent -> runtime removed");
	check(r, sounds() == base, "09 remove AudioSourceComponent -> sound stopped");
	flecs::entity a2 = scene.createEntity("V_Audio2");
	a2.set(CS::AudioSourceComponent{std::string(TEST_AUDIO), 0.0f, true});
	play(a2);
	scene.destroyEntity(idOf(a2));
	check(r, sounds() == base, "09 delete audio entity -> sound stopped");
	scene.destroyEntity(idOf(a));

	auto *directClip = Core::Audio::loadClip(*resolved);
    auto *otherClip = Core::Audio::loadClip(*resolved);

    const uint32_t firstVoice =
        Core::Audio::playClip(directClip, 0.0f, true);
    const uint32_t secondVoice =
        Core::Audio::playClip(directClip, 0.0f, true);
    const uint32_t otherVoice =
        Core::Audio::playClip(otherClip, 0.0f, true);

    check(r, firstVoice != 0 && secondVoice != 0 && otherVoice != 0,
          "09 direct playback creates independent voices");

    Core::Audio::destroyClip(directClip);

    check(r, !Core::Audio::isSoundActive(firstVoice) &&
             !Core::Audio::isSoundActive(secondVoice),
          "09 destroying a clip stops all its direct voices");

    check(r, otherVoice != 0 && Core::Audio::isSoundActive(otherVoice), "09 destroying a clip preserves another clip's voice");

    check(r, Core::Audio::setSoundSettings(otherVoice, 0.0f, false), "09 settings can change on an existing voice");

    Core::Audio::destroyClip(otherClip);

    check(r, sounds() == base, "09 direct playback cleanup leaves no active voices");
}

inline void validateMeshAndDuplication(Engine& engine, CS::Scene& scene, Results& r)
{
	std::optional<flecs::entity> meshEntity;
	bool allValid = true;
	int meshCount = 0;
	scene.getWorld().each([&](flecs::entity e, const CS::MeshComponent&)
	{
		++meshCount;
		const auto* rt = e.try_get<CS::MeshRuntimeComponent>();
		const auto* model = rt ? engine.getAssetManager().getModel(rt->model) : nullptr;
		if (!model || model->meshes.empty())
		{
			allValid = false;
		}
		if (!meshEntity)
		{
			meshEntity = e;
		}
	});
	check(r, meshCount > 0, "10 scene contains mesh entities");
	check(r, allValid, "10 every MeshComponent has a valid runtime model");
	if (meshEntity)
	{
		const CS::EntityId srcId = idOf(*meshEntity);
		auto dupId = scene.duplicateEntity(srcId);
		check(r, dupId && *dupId != srcId, "11 duplicate mesh entity -> new UUID");
		if (dupId)
		{
			auto dup = scene.findEntity(*dupId);
			const auto* srcMesh = meshEntity->try_get<CS::MeshComponent>();
			const auto* dupMesh = dup ? dup->try_get<CS::MeshComponent>() : nullptr;
			const auto* dupRt = dup ? dup->try_get<CS::MeshRuntimeComponent>() : nullptr;
			check(r, srcMesh && dupMesh && srcMesh->modelPath == dupMesh->modelPath, "11 duplicate copies mesh authoring data");
			check(r, dupRt && engine.getAssetManager().getModel(dupRt->model), "11 duplicate has a runtime model");
			check(r, dup && dup->has<CS::TagActive>(), "11 duplicate is active/renderable");
			scene.destroyEntity(*dupId);
		}
	}
	const uint32_t base = bodies(engine);
	flecs::entity p = scene.createEntity("V_DupParent");
	flecs::entity c = scene.createEntity("V_DupChild");
	p.set(CS::PhysicsComponent{});
	c.set(CS::PhysicsComponent{});
	scene.setParent(idOf(c), idOf(p));
	auto dupRoot = scene.duplicateEntity(idOf(p));
	check(r, dupRoot && *dupRoot != idOf(p), "11 duplicate subtree -> new root UUID");
	if (dupRoot)
	{
		auto kids = scene.getChildren(*dupRoot);
		check(r, kids.size() == 1 && kids[0] != idOf(c), "11 duplicate subtree -> child copied with new UUID");
		check(r, bodies(engine) == base + 4, "11 duplicate subtree -> fresh body for every copy");
		auto dupParent = scene.findEntity(*dupRoot);
		const auto* srcRt = p.try_get<CS::PhysicsRuntimeComponent>();
		const auto* dupRt = dupParent ? dupParent->try_get<CS::PhysicsRuntimeComponent>() : nullptr;
		check(r, srcRt && dupRt && srcRt->bodyId != dupRt->bodyId, "11 duplicate does not share runtime body");
		scene.destroyEntity(*dupRoot);
	}
	scene.destroyEntity(idOf(p));
	check(r, bodies(engine) == base, "11 cleanup -> no leaked bodies");
}
} // namespace Cthulhu::Validation
