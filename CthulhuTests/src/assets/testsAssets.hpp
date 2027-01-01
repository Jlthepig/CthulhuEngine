#pragma once

#include <chrono>

#include "../testCommon.hpp"
#include "pathEncoding.hpp"
#include "fileReader.hpp"

namespace Cthulhu::Validation
{

inline void validateModelBounds(Engine& engine, Results& r)
{
    auto& assets = engine.getAssetManager();
    const auto* model = assets.getModel(assets.loadModel("res://assets/models/DamagedHelmet.glb"));

    const bool sane = model &&
                      glm::all(glm::lessThan(model->boundsMin, model->boundsMax)) &&
                      glm::all(glm::lessThan(glm::abs(model->boundsMax), glm::vec3(1.0e6f)));
    check(r, sane, "M1 loaded model carries computed bounds");

    constexpr std::string_view path = "res://.cthulhu/validation_bounds.scene";
	const bool saved = engine.saveActiveSceneAs(path);
    auto resolved = engine.getProject()->resolveResourcePath(path);
	const std::string text = resolved ? Utils::FileReader::readFile(Utils::pathToUtf8(*resolved)) : "";
	check(r, saved && text.find("\"Mesh\"") != std::string::npos && text.find("\"bounds\"") == std::string::npos,
          "M2 scenes no longer store hand-typed bounds");
}

inline void validateImportSettings(Engine& engine, Results& r)
{
    auto& assets = engine.getAssetManager();
    auto& registry = assets.getRegistry();

    const auto* record = registry.findByPath(TEST_AUDIO);
    if (!record)
    {
        check(r, false, "L0 registry knows the test audio");
        return;
    }
    const Assets::AssetId clipId = record->id;
    check(r, !record->audio.stream, "L1 audio defaults to decode");

    // Floor only scene has no audio users clip is unloaded at the switch
    check(r, engine.loadScene("res://.cthulhu/validation_flooronly.scene") && assets.audioClips().liveCount() == 0,
          "L0 setup: test clip unloaded");

    check(r, registry.setAudioImportSettings(clipId, Assets::AudioImportSettings{true}), "L2 set stream import setting");

    Assets::AssetRegistry reloaded;
    const auto* persisted = reloaded.load(engine.getProject()->getRootPath() / ".cthulhu" / "assets.json")
                                ? reloaded.findById(clipId) : nullptr;
    check(r, persisted && persisted->audio.stream, "L2 import setting persists to disk");

    const Assets::AudioClipHandle clip = assets.loadAudioClip(TEST_AUDIO);
    check(r, Core::Audio::isClipStreamed(assets.getAudioClip(clip)), "L3 setting applies on next load");

    auto& scene = *engine.getActiveScene();
    flecs::entity e = scene.createEntity("V_Stream");
    e.set(CS::AudioSourceComponent{std::string(TEST_AUDIO), 0.0f, true});
    e.get_mut<CS::AudioSourceRuntimeComponent>().playRequested = true;
    scene.getWorld().progress(0.0f);

    const auto* rt = e.try_get<CS::AudioSourceRuntimeComponent>();
    check(r, rt && rt->isPlaying, "L4 streamed clip plays");
    scene.destroyEntity(idOf(e));

    // Restore the project's setting and drop the streamed clip
    registry.setAudioImportSettings(clipId, Assets::AudioImportSettings{false});
    assets.collectUnusedAssets();
}

inline void validateAssetReferences(Engine& engine, Results& r)
{
    auto& registry = engine.getAssetManager().getRegistry();
    const auto* floorRecord = registry.findByPath("res://assets/models/Floor.glb");
    const auto* clipRecord = registry.findByPath(TEST_AUDIO);
    if (!floorRecord || !clipRecord)
    {
        check(r, false, "K0 registry knows floor and audio");
        return;
    }

    const std::string floorId = Assets::assetIdToString(floorRecord->id);
    const std::string clipId = Assets::assetIdToString(clipRecord->id);

    auto writeScene = [&](std::string_view resourcePath, const std::string& entity) {
        auto resolved = engine.getProject()->resolveResourcePath(resourcePath);
        if (!resolved)
        {
            return;
        }
        std::ofstream out(*resolved, std::ios::trunc);
        out << R"({ "format_version": 3, "name": "validation_refs", "entities": [ )" << entity
            << R"( ], "directional_light": { "direction": [0,-1,0], "color": [1,1,1], "intensity": 1 }, "point_lights": [] })";
    };

    auto findNamed = [&](const std::string& wanted) -> std::optional<flecs::entity> {
        std::optional<flecs::entity> found;
        engine.getActiveScene()->getWorld().each([&](flecs::entity e, const CS::NameComponent& name) {
            if (name.name == wanted)
            {
                found = e;
            }
        });
        return found;
    };

    constexpr std::string_view movedPath = "res://.cthulhu/validation_refs_moved.scene";
    writeScene(movedPath,
               R"({ "id": "12121212343434345656565678787878", "name": "Moved",
                    "model": "res://assets/models/OldFloorName.glb", "model_id": ")" + floorId + R"(",
                    "position": [0,0,0], "rotation": [0,0,0], "scale": [1,1,1],
                    "audio": { "file": "res://assets/audio/old_name.wav", "file_id": ")" + clipId +
                   R"(", "volume": 0.0, "loop": false } })");

    bool k1 = false;
    if (engine.loadScene(movedPath))
    {
        if (auto e = findNamed("Moved"))
        {
            const auto* mesh = e->try_get<CS::MeshComponent>();
            const auto* audio = e->try_get<CS::AudioSourceComponent>();
            k1 = mesh && mesh->modelPath == "res://assets/models/Floor.glb" && e->has<CS::MeshRuntimeComponent>() &&
                 audio && audio->filePath == std::string(TEST_AUDIO) && e->has<CS::AudioSourceRuntimeComponent>();
        }
    }
    check(r, k1, "K1 asset ID wins over a stale path hint");

    constexpr std::string_view savedPath = "res://.cthulhu/validation_refs_saved.scene";
    const bool saved = engine.saveActiveSceneAs(savedPath);
    auto resolvedSaved = engine.getProject()->resolveResourcePath(savedPath);
	const std::string text = resolvedSaved ? Utils::FileReader::readFile(Utils::pathToUtf8(*resolvedSaved)) : "";
	check(r, saved && text.find("\"id\": \"" + floorId + "\"") != std::string::npos &&
			 text.find("\"id\": \"" + clipId + "\"") != std::string::npos &&
             text.find("OldFloorName") == std::string::npos,
          "K2 save writes asset IDs and refreshed path hints");

    // ID unknown to this registry fall back to the path
    constexpr std::string_view unknownPath = "res://.cthulhu/validation_refs_unknown.scene";
    writeScene(unknownPath,
               R"({ "id": "abababababababababababababababab", "name": "Unknown",
                    "model": "res://assets/models/Floor.glb", "model_id": "99999999999999999999999999999999",
                    "position": [0,0,0], "rotation": [0,0,0], "scale": [1,1,1] })");

    bool k3 = false;
    if (engine.loadScene(unknownPath))
    {
        if (auto e = findNamed("Unknown"))
        {
            k3 = e->has<CS::MeshRuntimeComponent>();
        }
    }
    check(r, k3, "K3 unknown asset ID falls back to the path");

    // corrupted ID	scene rejected current scene untouched
    constexpr std::string_view badPath = "res://.cthulhu/validation_refs_bad.scene";
    writeScene(badPath,
               R"({ "id": "cdcdcdcdcdcdcdcdcdcdcdcdcdcdcdcd", "name": "Bad",
                    "model": "res://assets/models/Floor.glb", "model_id": "not-an-id",
                    "position": [0,0,0], "rotation": [0,0,0], "scale": [1,1,1] })");

    const auto* before = engine.getActiveScene();
    check(r, !engine.loadScene(badPath) && engine.getActiveScene() == before,
          "K4 malformed asset ID rejects the scene");
}	

inline void validateAssetRegistry(Engine& engine, Results& r)
{
    auto& registry = engine.getAssetManager().getRegistry();
    const auto* project = engine.getProject();
    const auto root = project->getRootPath();

    const auto* floor = registry.findByPath("res://assets/models/Floor.glb");
    check(r, floor && floor->id.isValid() &&
             registry.findByPath("res://assets/models/DamagedHelmet.glb") &&
             registry.findByPath(TEST_AUDIO) &&
             registry.findByPath("res://assets/scenes/test.scene"),
          "J1 project assets are registered with IDs");
    if (!floor)
    {
        return;
    }
    const Assets::AssetId floorId = floor->id; 

	check(r, registry.findByPath(SAVE_PATH) == nullptr,
          "J5 .cthulhu contents are never registered");

    Assets::AssetRegistry reloaded;
    const auto* again = reloaded.load(root / ".cthulhu" / "assets.json")
                            ? reloaded.findByPath("res://assets/models/Floor.glb") : nullptr;
    check(r, again && again->id == floorId, "J2 IDs persist on disk");

    const auto rescan = registry.scan(*project);
    const auto* floorAfter = registry.findByPath("res://assets/models/Floor.glb");
    check(r, rescan.ok && rescan.added == 0 && floorAfter && floorAfter->id == floorId,
          "J3 rescan keeps IDs and adds nothing");

    const auto tempDir = root / "validation_tmp";
    std::error_code error;
    std::filesystem::create_directories(tempDir, error);
    std::filesystem::copy_file(root / "assets/models/Floor.glb", tempDir / "V_Copy.glb",
                               std::filesystem::copy_options::overwrite_existing, error);

    const auto added = registry.scan(*project);
    const auto* copy = registry.findByPath("res://validation_tmp/V_Copy.glb");
    const Assets::AssetId copyId = copy ? copy->id : Assets::AssetId{};
    check(r, !error && added.added == 1 && copy && !copy->missing && copyId != floorId,
          "J4 new file gets a new ID");

    std::filesystem::remove_all(tempDir, error);
    registry.scan(*project);
    const auto* gone = registry.findById(copyId);
    check(r, gone && gone->missing, "J4 deleted file is flagged missing but keeps its ID");
    check(r, registry.forget(copyId) && !registry.findById(copyId), "J4 forgetting a missing asset removes it");

	const auto suffix = std::to_string(std::chrono::steady_clock::now().time_since_epoch().count());
	const auto linkDirectory = root / ("validation_symlink_" + suffix);
	const auto outsideDirectory = root.parent_path() / ("validation_symlink_target_" + suffix);
	const auto outsideFile = outsideDirectory / "outside.txt";
	const auto linkFile = linkDirectory / "outside.txt";

	std::error_code symlinkError;
	std::filesystem::create_directories(linkDirectory, symlinkError);
	if (!symlinkError)
	{
		std::filesystem::create_directories(outsideDirectory, symlinkError);
	}
	if (!symlinkError)
	{
		std::ofstream outside(outsideFile, std::ios::trunc);
		if (!outside)
		{
			symlinkError = std::make_error_code(std::errc::io_error);
		}
	}
	if (!symlinkError)
	{
		std::filesystem::create_symlink(outsideFile, linkFile, symlinkError);
	}

	if (!symlinkError)
	{
		const std::string symlinkResourcePath = "res://" + linkDirectory.filename().generic_string() + "/outside.txt";
		check(r, !project->resolveResourcePath(symlinkResourcePath),
			  "J7 in-project symlink to an outside file is rejected");
	}
	else
	{
		Log::Print("SKIP J7: unable to create symlink: " + symlinkError.message(), "Validation", LogType::LOG_WARNING);
	}
	std::error_code cleanupError;
	std::filesystem::remove_all(linkDirectory, cleanupError);
	std::filesystem::remove_all(outsideDirectory, cleanupError);

    const auto badFile = root / ".cthulhu" / "validation_badregistry.json";
    {
        std::ofstream out(badFile, std::ios::trunc);
        out << "{ this is not json";
    }

    Assets::AssetRegistry corrupt;
    const bool loadedBad = corrupt.load(badFile);
    const auto badScan = corrupt.scan(*project);
    const bool savedBad = corrupt.save();
	const std::string content = Utils::FileReader::readFile(Utils::pathToUtf8(badFile));
    check(r, !loadedBad && !badScan.ok && !savedBad && content == "{ this is not json",
          "J6 corrupt registry is never overwritten");
}

inline void validateAssetManager(Engine& engine, Results& r)
{
	auto& assets = engine.getAssetManager();
	auto a = assets.loadModel("res://assets/models/Floor.glb");
	const size_t afterFirst = assets.models().liveCount();
	auto b = assets.loadModel("res://assets/models/../models/Floor.glb");
	check(r, a.isValid() && a == b, "A1 same model via different paths -> same handle");
	check(r, assets.models().liveCount() == afterFirst, "A1 repeat load does not load again");
	check(r, assets.getModel(a) && !assets.getModel(a)->meshes.empty(), "A1 handle resolves to model");
	auto missing = assets.loadModel("res://assets/models/missing.glb");
	check(r, !missing.isValid() && !assets.getModel(missing), "A2 missing model -> invalid handle");
	check(r, assets.models().liveCount() == afterFirst, "A2 failed load caches nothing");
	auto stale = a;
	stale.generation += 1;
	check(r, !assets.getModel(stale), "A3 stale generation -> nullptr");
	auto escape = assets.loadModel("res://../outside.glb");
	check(r, !escape.isValid(), "A4 root-escaping path rejected");
}

inline void validateAssetTypes(Engine& engine, Results& r)
{
	using Assets::AssetType;
	using Assets::getAssetType;
	check(r, getAssetType("res://models/Gun.GLB") == AssetType::Model, "G1 .glb (any case) -> Model");
	check(r, getAssetType("res://audio/shot.wav") == AssetType::Audio, "G1 .wav -> Audio");
	check(r, getAssetType("res://maps/level.scene") == AssetType::Scene, "G1 .scene -> Scene");
	check(r, getAssetType("res://weapons/Rifle.WEAPON") == AssetType::Weapon, "G1 .weapon (any case) -> Weapon");
	check(r, getAssetType("res://folder.v2/readme") == AssetType::Unknown, "G1 dot in directory name -> Unknown");
	check(r, getAssetType("res://noextension") == AssetType::Unknown, "G1 no extension -> Unknown");
	auto& assets = engine.getAssetManager();
	const size_t models = assets.models().liveCount();
	auto wrong = assets.loadModel("res://assets/audio/gunshot.wav");
	check(r, !wrong.isValid() && assets.models().liveCount() == models, "G2 loadModel rejects a non-model asset");
	const auto* before = engine.getActiveScene();
	check(r, !engine.loadScene("res://assets/models/Floor.glb") && engine.getActiveScene() == before,
		  "G3 loadScene rejects a non-scene file");
}

inline void validateMeshLifecycle(Engine& engine, CS::Scene& scene, Results& r)
{
	auto& assets = engine.getAssetManager();
	flecs::entity m = scene.createEntity("V_Mesh");
	m.set(CS::MeshComponent{"res://assets/models/Floor.glb"});
	const auto* rt = m.try_get<CS::MeshRuntimeComponent>();
	const Assets::ModelHandle floorHandle = rt ? rt->model : Assets::ModelHandle{};
	check(r, rt && assets.getModel(rt->model), "B1 add MeshComponent -> runtime model");
	m.set(CS::MeshComponent{"res://assets/models/DamagedHelmet.glb"});
	rt = m.try_get<CS::MeshRuntimeComponent>();
	check(r, rt && rt->model.isValid() && !(rt->model == floorHandle), "B2 change modelPath -> runtime rebuilt");
	m.set(CS::MeshComponent{"res://assets/models/missing.glb"});
	check(r, m.has<CS::MeshComponent>() && !m.has<CS::MeshRuntimeComponent>(), "B3 bad modelPath -> authoring kept, no runtime");
	m.set(CS::MeshComponent{"res://assets/models/Floor.glb"});
	m.remove<CS::MeshComponent>();
	check(r, !m.has<CS::MeshRuntimeComponent>(), "B4 remove MeshComponent -> runtime removed");
	scene.destroyEntity(idOf(m));
}

inline void validateRefCounting(Engine& engine, CS::Scene& scene, Results& r)
{
	auto& assets = engine.getAssetManager();
	const Assets::ModelHandle floor = assets.loadModel("res://assets/models/Floor.glb");
	const Assets::ModelHandle helmet = assets.loadModel("res://assets/models/DamagedHelmet.glb");
	const uint32_t floorBase = assets.models().refCount(floor);
	const uint32_t helmetBase = assets.models().refCount(helmet);
	flecs::entity a = scene.createEntity("V_RefA");
	flecs::entity b = scene.createEntity("V_RefB");
	a.set(CS::MeshComponent{"res://assets/models/Floor.glb"});
	b.set(CS::MeshComponent{"res://assets/models/Floor.glb"});
	check(r, assets.models().refCount(floor) == floorBase + 2, "C2 two users -> two references");
	a.set(CS::MeshComponent{"res://assets/models/Floor.glb"});
	check(r, assets.models().refCount(floor) == floorBase + 2, "C2 re-setting same path keeps count stable");
	a.set(CS::MeshComponent{"res://assets/models/DamagedHelmet.glb"});
	check(r, assets.models().refCount(floor) == floorBase + 1 &&
			 assets.models().refCount(helmet) == helmetBase + 1, "C2 changing modelPath moves the reference");
	a.set(CS::MeshComponent{"res://assets/models/missing.glb"});
	check(r, assets.models().refCount(helmet) == helmetBase, "C2 bad modelPath releases old reference");
	b.remove<CS::MeshComponent>();
	check(r, assets.models().refCount(floor) == floorBase, "C2 remove MeshComponent releases reference");
	b.set(CS::MeshComponent{"res://assets/models/Floor.glb"});
	scene.destroyEntity(idOf(b));
	check(r, assets.models().refCount(floor) == floorBase, "C2 destroy entity releases reference");
	scene.destroyEntity(idOf(a));
}

inline void validateAudioClips(Engine& engine, CS::Scene& scene, Results& r)
{
	const auto* project = engine.getProject();
	auto resolved = project ? project->resolveResourcePath(TEST_AUDIO) : std::optional<std::filesystem::path>{};
	if (!resolved || !std::filesystem::exists(*resolved))
	{
		Log::Print("SKIP  H audio clip checks (set TEST_AUDIO to a real file)", "Validation", LogType::LOG_WARNING);
		return;
	}
	auto& assets = engine.getAssetManager();
	const std::string path(TEST_AUDIO);
	const Assets::AudioClipHandle clip = assets.loadAudioClip(TEST_AUDIO);
	const uint32_t base = assets.audioClips().refCount(clip);
	const size_t loadedClips = assets.audioClips().liveCount();
	const size_t baseSounds = sounds();
	flecs::entity a = scene.createEntity("V_ClipA");
	flecs::entity b = scene.createEntity("V_ClipB");
	a.set(CS::AudioSourceComponent{path, 0.0f, true});
	b.set(CS::AudioSourceComponent{path, 0.0f, true});
	const auto* ra = a.try_get<CS::AudioSourceRuntimeComponent>();
	const auto* rb = b.try_get<CS::AudioSourceRuntimeComponent>();
	check(r, ra && rb && ra->clip == rb->clip && assets.audioClips().refCount(clip) == base + 2 &&
			 assets.audioClips().liveCount() == loadedClips, "H1 two sources share one clip");
	a.get_mut<CS::AudioSourceRuntimeComponent>().playRequested = true;
	b.get_mut<CS::AudioSourceRuntimeComponent>().playRequested = true;
	scene.getWorld().progress(0.0f);
	check(r, sounds() == baseSounds + 2 && assets.audioClips().liveCount() == loadedClips,
		  "H2 playing does not reload the clip");
	a.set(CS::AudioSourceComponent{path, 0.5f, true});
	ra = a.try_get<CS::AudioSourceRuntimeComponent>();
	check(r, ra && ra->isPlaying && sounds() == baseSounds + 2, "H3 editing a same-clip source keeps playback");
	a.set(CS::AudioSourceComponent{"res://assets/models/Floor.glb", 0.5f, true});
	check(r, !a.has<CS::AudioSourceRuntimeComponent>() && assets.audioClips().refCount(clip) == base + 1 &&
			 sounds() == baseSounds + 1, "H4 wrong-type path -> old sound stopped, clip released");
	scene.destroyEntity(idOf(a));
	scene.destroyEntity(idOf(b));
	check(r, assets.audioClips().refCount(clip) == base && sounds() == baseSounds,
		  "H5 destroying sources releases the clip and stops sounds");
}

inline void validateUnusedCollection(Engine& engine, Results& r)
{
	auto& assets = engine.getAssetManager();
	constexpr std::string_view floorOnlyPath = "res://.cthulhu/validation_flooronly.scene";
	auto resolved = engine.getProject()->resolveResourcePath(floorOnlyPath);
	if (!resolved)
	{
		check(r, false, "D0 resolve floor-only scene path");
		return;
	}
	{
		std::ofstream out(*resolved, std::ios::trunc);
		out << R"({
	"format_version": 2,
	"name": "validation_flooronly",
	"entities": [
		{ "id": "aaaabbbbccccddddeeeeffff00001111", "name": "FloorOnly",
		  "model": "res://assets/models/Floor.glb",
		  "position": [0,0,0], "rotation": [0,0,0], "scale": [1,1,1] }
	],
	"directional_light": { "direction": [0,-1,0], "color": [1,1,1], "intensity": 1 },
	"point_lights": []
})";
	}
	const Assets::ModelHandle floorBefore = assets.loadModel("res://assets/models/Floor.glb");
	const Assets::ModelHandle helmetBefore = assets.loadModel("res://assets/models/DamagedHelmet.glb");
	const Assets::AudioClipHandle clipBefore = assets.loadAudioClip(TEST_AUDIO);
	const bool loaded = engine.loadScene(floorOnlyPath);
	check(r, loaded, "D0 floor-only scene loads");
	check(r, !assets.getAudioClip(clipBefore) && assets.audioClips().liveCount() == 0,
		  "I2 switching to a scene without audio frees the clip");
	check(r, !assets.getModel(helmetBefore), "D1 switching to a scene without the helmet unloads it");
	check(r, assets.getModel(floorBefore) != nullptr, "D1 shared model survives the switch");
	check(r, assets.loadModel("res://assets/models/Floor.glb") == floorBefore, "D1 shared model was not reloaded");
	const bool back = engine.loadScene(SAVE_PATH);
	const Assets::ModelHandle helmetAfter = assets.loadModel("res://assets/models/DamagedHelmet.glb");
	check(r, back && assets.getModel(helmetAfter) != nullptr, "D2 unloaded model reloads when needed again");
	check(r, helmetAfter.isValid() && !(helmetAfter == helmetBefore),
		  "E1 reloaded model gets a fresh handle");
	check(r, !assets.getModel(helmetBefore), "E2 old handle does not resolve to the slot's new occupant");
	const uint32_t refs = assets.models().refCount(helmetAfter);
	assets.releaseModel(helmetBefore);
	check(r, assets.models().refCount(helmetAfter) == refs, "E3 releasing a stale handle cannot affect the new occupant");

	// One free slot makes reuse deterministic, regardless of the project's other models.
	Assets::AssetManager isolated;
	const bool bound = isolated.setProject(engine.getProject());
	const auto old = isolated.acquireModel("res://assets/models/DamagedHelmet.glb");
	isolated.releaseModel(old);
	const auto collected = isolated.collectUnusedAssets();
	const auto reused = isolated.acquireModel("res://assets/models/Floor.glb");
	check(r, bound && old.isValid() && collected == 1 && reused.isValid() &&
				 reused.index == old.index && reused.generation != old.generation,
		  "E1 isolated freed slot is reused with a new generation");
	check(r, isolated.getModel(reused) && !isolated.getModel(old),
		  "E2 stale handle cannot resolve a different model in the reused slot");
	const auto reusedRefs = isolated.models().refCount(reused);
	isolated.releaseModel(old);
	check(r, reusedRefs == 1 && isolated.models().refCount(reused) == reusedRefs,
		  "E3 stale release cannot change the reused slot's reference count");
	isolated.shutdown();
	const Assets::AudioClipHandle clipAfter = assets.loadAudioClip(TEST_AUDIO);
	check(r, assets.getAudioClip(clipAfter) && !assets.getAudioClip(clipBefore) &&
			 clipAfter.index == clipBefore.index && clipAfter.generation != clipBefore.generation,
		  "I3 clip reloads into its old slot with a new generation; stale handle -> nullptr");
}

inline void validateBadModelInScene(Engine& engine, Results& r)
{
	constexpr std::string_view path = "res://.cthulhu/validation_badmodel.scene";
	auto resolved = engine.getProject()->resolveResourcePath(path);
	if (!resolved)
	{
		check(r, false, "B5 resolve bad-model scene path");
		return;
	}
	{
		std::ofstream out(*resolved, std::ios::trunc);
		out << R"({
	"format_version": 2,
	"name": "validation_badmodel",
	"entities": [
		{ "id": "11112222333344445555666677778888", "name": "BadModel",
		  "model": "res://assets/models/missing.glb",
		  "position": [0,0,0], "rotation": [0,0,0], "scale": [1,1,1],
		  "physics": { "type": "static", "half_extent": [1,1,1] } }
	],
	"directional_light": { "direction": [0,-1,0], "color": [1,1,1], "intensity": 1 },
	"point_lights": []
})";
	}
	const bool loaded = engine.loadScene(path);
	check(r, loaded, "B5 scene with missing model still loads");
	if (!loaded)
	{
		return;
	}
	bool ok = false;
	engine.getActiveScene()->getWorld().each([&](flecs::entity e, const CS::NameComponent& name)
	{
		if (name.name == "BadModel")
		{
			ok = e.has<CS::MeshComponent>() && !e.has<CS::MeshRuntimeComponent>() &&
				 e.has<CS::PhysicsRuntimeComponent>() && e.has<CS::TagActive>();
		}
	});
	check(r, ok, "B5 missing model keeps mesh authoring and all other components");
}
} // namespace Cthulhu::Validation
