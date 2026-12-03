#pragma once

#include <algorithm>
#include <utility>
#include <vector>

#include "../testCommon.hpp"
#include "pathEncoding.hpp"
#include "fileReader.hpp"

namespace Cthulhu::Validation
{
static_assert(CS::EntityId{1, 9} < CS::EntityId{2, 0});
static_assert(CS::EntityId{1, 2} < CS::EntityId{1, 3});
static_assert(!(CS::EntityId{1, 2} < CS::EntityId{1, 2}));

inline void validateHierarchyOrdering(CS::Scene& scene, Results& r)
{
    const CS::EntityId rootAlphaId = idOf(scene.createEntity("V_OrderRoot_A"));
    const CS::EntityId rootZuluId = idOf(scene.createEntity("V_OrderRoot_Z"));
    const auto roots = scene.getRootEntities();
    const auto rootAlpha = std::find(roots.begin(), roots.end(), rootAlphaId);
    const auto rootZulu = std::find(roots.begin(), roots.end(), rootZuluId);
    check(r, rootAlpha != roots.end() && rootZulu != roots.end() && rootAlpha < rootZulu,
          "H0 root entities default to alphabetical order");

    const auto parent = scene.createEntity("V_OrderParent");
    const CS::EntityId parentId = idOf(parent);
    const CS::EntityId alphaId = idOf(scene.createEntity("V_Order_A"));
    const CS::EntityId zuluId = idOf(scene.createEntity("V_Order_Z"));
	    check(r, scene.setParent(alphaId, parentId),
		    "H1 parenting beneath a root succeeds");
	    check(r, scene.setParent(zuluId, parentId),
		    "H1 parenting a second child succeeds");
	    check(r, !scene.setParent(parentId, alphaId) &&
			     !scene.getParent(parentId),
		    "H1 a hierarchy cycle is rejected");

    auto children = scene.getChildren(parentId);
    check(r, children.size() == 2 && children[0] == alphaId && children[1] == zuluId,
          "H1 unordered siblings default to alphabetical order");

    const bool reordered = scene.setSiblingOrder(zuluId, 0);
    const bool renamed = scene.renameEntity(zuluId, "V_Order_Zzz");
    children = scene.getChildren(parentId);
    check(r, reordered && renamed && children.size() == 2 && children[0] == zuluId,
          "H2 custom sibling order survives a rename");

    const auto snapshot = scene.captureSubtree(parentId);
    const bool removed = scene.destroyEntity(parentId);
    const bool restored = snapshot && removed && scene.restoreSubtree(*snapshot);
    children = restored ? scene.getChildren(parentId) : std::vector<CS::EntityId>{};
    check(r, restored && children.size() == 2 && children[0] == zuluId && children[1] == alphaId,
          "H3 subtree restore preserves custom sibling order");

    scene.destroyEntity(parentId);
    scene.destroyEntity(rootAlphaId);
    scene.destroyEntity(rootZuluId);
    scene.markClean();
}

inline void validateSave(Engine& engine, Results& r)
{
	auto& scene = *engine.getActiveScene();
	(void)ensureTestWeapon(engine);
	flecs::entity w = scene.createEntity("V_SavedWeapon");
	w.set(CS::WeaponComponent{std::string(TEST_WEAPON)});
	if (auto* rt = w.try_get_mut<CS::WeaponRuntimeComponent>())
	{
		rt->timeSinceLastShot = 99.0f;
		rt->wantsToFire = true;
	}
	flecs::entity ch = scene.createEntity("V_SavedCharacter");
	ch.set(CS::CharacterControllerComponent{});
	ch.get_mut<CS::CharacterControllerRuntimeComponent>().verticalVelocity = 12.0f;
	flecs::entity au = scene.createEntity("V_SavedAudio");
	au.set(CS::AudioSourceComponent{std::string(TEST_AUDIO), 0.25f, false});
	const bool saved = engine.saveActiveSceneAs(SAVE_PATH);
	check(r, saved, "12 save scene");
	check(r, !scene.isDirty(), "12 successful save marks scene clean");
	auto resolved = engine.getProject()->resolveResourcePath(SAVE_PATH);
	const std::string text = resolved ? Utils::FileReader::readFile(Utils::pathToUtf8(*resolved)) : "";
	bool runtimeLeaked = false;
	for (std::string_view key : {"bodyId", "soundInstanceId", "timeSinceLastShot", "wantsToFire",
								 "verticalVelocity", "pendingMove", "pendingJump", "isPlaying", "playRequested"})
	{
		if (text.find(key) != std::string::npos)
		{
			runtimeLeaked = true;
		}
	}
	check(r, !text.empty(), "12 saved file readable");
	check(r, !runtimeLeaked, "12 saved file contains no runtime state");
	check(r, text.find("\"CharacterController\"") != std::string::npos &&
			 text.find("\"Weapon\"") != std::string::npos, "12 saved file contains authoring components");
	validateHierarchyOrdering(scene, r);
}

inline void validateLoadAndSwitch(Engine& engine, Results& r)
{
    std::vector<std::pair<CS::EntityId, Assets::ModelHandle>> modelsBefore;
    engine.getActiveScene()->getWorld().each([&](flecs::entity entity, const CS::MeshRuntimeComponent& mesh)
    {
        modelsBefore.emplace_back(idOf(entity), mesh.model);
    });

    const bool loaded = engine.loadScene(SAVE_PATH);
    check(r, loaded, "13 load saved scene");
    if (!loaded)
    {
        return;
    }

    auto& scene = *engine.getActiveScene();
    const bool reused = !modelsBefore.empty() &&
        std::all_of(modelsBefore.begin(), modelsBefore.end(),
            [&](const std::pair<CS::EntityId, Assets::ModelHandle>& entry)
        {
            const auto& [id, handle] = entry;
            const auto entity = scene.findEntity(id);
            const auto* mesh = entity ? entity->try_get<CS::MeshRuntimeComponent>() : nullptr;
            return mesh && handle.isValid() && mesh->model == handle &&
                   engine.getAssetManager().getModel(handle);
        });
    check(r, reused, "C1 scene switch reuses the saved meshes' loaded models");

	auto& world = scene.getWorld();
	const int physicsEntities = world.count<CS::PhysicsComponent>();
	check(r, physicsEntities == world.count<CS::PhysicsRuntimeComponent>(), "13 every PhysicsComponent has runtime after load");
	check(r, bodies(engine) == static_cast<uint32_t>(physicsEntities), "15 old scene's bodies destroyed on switch");
	const int controllers = world.count<CS::CharacterControllerComponent>();
	check(r, characters() == controllers, "15 old scene's CharacterVirtuals destroyed on switch");
	bool weaponOk = false;
	bool characterOk = false;
	bool audioOk = false;
	world.each([&](flecs::entity e, const CS::NameComponent& name)
	{
		if (name.name == "V_SavedWeapon")
		{
			const auto* cfg = e.try_get<CS::WeaponComponent>();
			const auto* rt = e.try_get<CS::WeaponRuntimeComponent>();
			weaponOk = cfg && cfg->definitionPath == TEST_WEAPON && rt &&
					   engine.getAssetManager().getWeaponDefinition(rt->definition) &&
					   rt->timeSinceLastShot == 0.0f && !rt->wantsToFire;
		}
		else if (name.name == "V_SavedAudio")
		{
			const auto* cfg = e.try_get<CS::AudioSourceComponent>();
			const auto* rt = e.try_get<CS::AudioSourceRuntimeComponent>();
			audioOk = cfg && cfg->volume == 0.25f && !cfg->loop &&
					  rt && engine.getAssetManager().getAudioClip(rt->clip) && !rt->isPlaying;
		}
		else if (name.name == "V_SavedCharacter")
		{
			const auto* rt = e.try_get<CS::CharacterControllerRuntimeComponent>();
			characterOk = rt && rt->character && rt->verticalVelocity == 0.0f;
		}
	});
	check(r, weaponOk, "13 weapon authoring restored with fresh runtime");
	check(r, characterOk, "13 character controller restored with fresh runtime");
	check(r, audioOk, "I1 audio source restored with a live clip and fresh runtime");
	check(r, !scene.isDirty(), "13 loaded scene is clean");
}

inline void validateFailedLoad(Engine& engine, Results& r)
{
	auto resolved = engine.getProject()->resolveResourcePath(BROKEN_PATH);
	if (!resolved)
	{
		check(r, false, "13 resolve broken scene path");
		return;
	}
	{
		std::ofstream out(*resolved, std::ios::trunc);
		out << R"({
	"format_version": 2,
	"name": "validation_broken",
	"entities": [
		{ "id": "0123456789abcdef0123456789abcdef", "name": "Good",
					"model": "res://assets/models/Floor.glb",
		  "position": [0,0,0], "rotation": [0,0,0], "scale": [1,1,1],
		  "physics": { "type": "static", "half_extent": [1,1,1] },
					  "audio": { "file": "res://assets/audio/gunshot.wav", "volume": 0.0, "loop": false },
		  "character_controller": {} },
		{ "id": "fedcba9876543210fedcba9876543210", "name": "Bad",
		  "position": [0,0,0], "rotation": [0,0,0], "scale": [1,1,1],
		  "physics": { "type": "wobbly", "half_extent": [1,1,1] } }
	],
	"directional_light": { "direction": [0,-1,0], "color": [1,1,1], "intensity": 1 },
	"point_lights": []
})";
	}
	const CS::Scene* before = engine.getActiveScene();
	const uint32_t b = bodies(engine);
	const int c = characters();
	auto& assets = engine.getAssetManager();
	const Assets::ModelHandle floor = assets.loadModel("res://assets/models/Floor.glb");
	const uint32_t floorRefs = assets.getModelRefCount(floor);
	const Assets::AudioClipHandle clip = assets.loadAudioClip(TEST_AUDIO);
	const uint32_t clipRefs = assets.getAudioClipRefCount(clip);
	const bool loaded = engine.loadScene(BROKEN_PATH);
	check(r, !loaded, "13 broken scene is rejected");
	check(r, engine.getActiveScene() == before, "13 failed load keeps current scene active");
	check(r, bodies(engine) == b, "13 failed load leaks no Jolt bodies");
	check(r, characters() == c, "13 failed load leaks no CharacterVirtuals");
	check(r, assets.getModelRefCount(floor) == floorRefs, "F2 failed load releases its model references");
	check(r, assets.getAudioClipRefCount(clip) == clipRefs, "F2 failed load releases its audio clip references");
}

inline void validateSimStateOnSwitch(Engine& engine, Results& r)
{
	engine.setSimulationState(SimulationState::Paused);
	const bool loaded = engine.loadScene(SAVE_PATH);
	bool disabled = false;
	if (loaded)
	{
		auto system = engine.getActiveScene()->getWorld().lookup("PhysicsSyncSystem");
		disabled = system && system.has(flecs::Disabled);
	}
	check(r, loaded && disabled, "15 new scene respects paused simulation state");
	engine.setSimulationState(SimulationState::Running);
}

inline void validateUnload(Engine& engine, Results& r)
{
	engine.unloadScene();
	check(r, !engine.hasActiveScene(), "14 unload -> no active scene");
	check(r, bodies(engine) == 0, "14 unload -> all Jolt bodies destroyed");
	check(r, characters() == 0, "14 unload -> all CharacterVirtuals destroyed");
	check(r, sounds() == 0, "14 unload -> all sounds stopped");
	check(r, engine.getAssetManager().getTotalModelRefCount() == 0, "14 unload -> all model references released");
	check(r, engine.getAssetManager().getLoadedModelCount() == 0, "14 unload -> all unused models freed");
	check(r, engine.getAssetManager().getTotalAudioClipRefCount() == 0 &&
			 engine.getAssetManager().getLoadedAudioClipCount() == 0, "14 unload -> audio clips released and freed");
	check(r, engine.getAssetManager().getTotalWeaponDefinitionRefCount() == 0 &&
			 engine.getAssetManager().getLoadedWeaponDefinitionCount() == 0,
		  "14 unload -> weapon definitions released and freed");
	if (const auto* project = engine.getProject())
	{
		if (const auto weaponFile = project->resolveResourcePath(TEST_WEAPON))
		{
			std::error_code error;
			std::filesystem::remove(*weaponFile, error);
		}
	}
	engine.createEmptyScene("Validation");
}

inline void validateShutdown(Engine& engine, Results& r)
{
	auto& scene = *engine.getActiveScene();
	flecs::entity p = scene.createEntity("V_ShutdownPhysics");
	p.set(CS::PhysicsComponent{CS::PhysicsBodyType::Dynamic, glm::vec3(0.5f), 1.0f});
	flecs::entity c = scene.createEntity("V_ShutdownCharacter");
	c.set(CS::CharacterControllerComponent{});
	engine.shutdown();
	check(r, engine.getState() == EngineState::Uninitialized, "16 shutdown completes");
	check(r, characters() == 0, "16 shutdown destroys all CharacterVirtuals");
	check(r, sounds() == 0, "16 shutdown leaves no active sounds");
	check(r, engine.getAssetManager().getLoadedModelCount() == 0, "16 shutdown frees all model assets");
	check(r, engine.getAssetManager().getLoadedAudioClipCount() == 0, "16 shutdown frees all audio clips");
	check(r, engine.getAssetManager().getLoadedWeaponDefinitionCount() == 0,
		  "16 shutdown frees all weapon definitions");
}
} // namespace Cthulhu::Validation
