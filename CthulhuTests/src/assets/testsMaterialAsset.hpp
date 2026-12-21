#pragma once

#include <filesystem>
#include <fstream>
#include <limits>
#include <string>
#include <string_view>

#include "../testCommon.hpp"
#include "session.hpp"

namespace Cthulhu::Validation
{
inline void validateMaterialAssets(Engine &engine, Results &r)
{
    auto &assets = engine.getAssetManager();
    const auto *project = engine.getProject();
    if (!project)
    {
        check(r, false, "MA0 project required");
        return;
    }

    constexpr std::string_view ormPath = "res://validation_import/materials/steel_orm.material";
    constexpr std::string_view separatePath = "res://validation_import/materials/brick_separate.material";
    constexpr std::string_view movedPath = "res://validation_import/materials/moved/steel_renamed.material";
    constexpr std::string_view sharedScenePath = "res://.cthulhu/validation_material_shared.scene";
    constexpr std::string_view scratchMatPath = "res://.cthulhu/validation_material_parse.material";
    constexpr std::string_view importedGlbPath = "res://validation_import/glb_extract/ImportedHelmet.glb";

    const auto cleanupFile = [&](std::string_view resourcePath) {
        if (const auto resolved = project->resolveResourcePath(resourcePath))
        {
            std::error_code error;
            std::filesystem::remove(*resolved, error);
        }
    };

    const auto cleanupImportFolder = [&]() {
        if (const auto folder = project->resolveResourcePath("res://validation_import"))
        {
            std::error_code error;
            std::filesystem::remove_all(*folder, error);
        }
        assets.refreshRegistry();
        std::vector<Assets::AssetId> stale;
        for (const auto &record : assets.getRegistry().getRecords())
        {
            if (record.missing && record.path.starts_with("res://validation_import"))
                stale.push_back(record.id);
        }
        for (const auto id : stale)
            assets.getRegistry().forget(id);
    };

    cleanupImportFolder();

    // MA1: AssetType recognition and validation constraints.
    check(r,
          Assets::getAssetType("res://assets/materials/red.material") == Assets::AssetType::Material &&
              Assets::getAssetType("res://assets/materials/RED.MATERIAL") == Assets::AssetType::Material &&
              Assets::assetTypeName(Assets::AssetType::Material) == "Material",
          "MA1 AssetType::Material extension and name");

    Assets::MaterialAsset invalidRough{};
    invalidRough.roughnessFactor = 1.5f;
    Assets::MaterialAsset invalidUv{};
    invalidUv.uvTiling = glm::vec2(0.0f, 1.0f);
    Assets::MaterialAsset invalidTex{};
    invalidTex.albedoTexture = "res://assets/models/Floor.glb";
    Assets::MaterialAsset invalidNan{};
    invalidNan.metallicFactor = std::numeric_limits<float>::quiet_NaN();

    check(r,
          !assets.createMaterialAsset(ormPath, invalidRough).has_value() &&
              !assets.createMaterialAsset(ormPath, invalidUv).has_value() &&
              !assets.createMaterialAsset(ormPath, invalidTex).has_value() &&
              !assets.createMaterialAsset(ormPath, invalidNan).has_value() &&
              !assets.createMaterialAsset("res://.hidden/bad.material", {}).has_value(),
          "MA1 invalid MaterialAsset values and hidden destinations are rejected");

    // MA2: Round-trip ORM and separate (non-ORM) materials through AssetManager.
    Assets::MaterialAsset ormMat{};
    ormMat.baseColorFactor = glm::vec4(0.85f, 0.2f, 0.15f, 1.0f);
    ormMat.metallicFactor = 0.8f;
    ormMat.roughnessFactor = 0.35f;
    ormMat.aoStrength = 0.9f;
    ormMat.emissiveColor = glm::vec3(1.0f, 0.25f, 0.0f);
    ormMat.emissiveIntensity = 2.5f;
    ormMat.uvTiling = glm::vec2(2.0f, 3.0f);
    ormMat.alphaMode = Rendering::AlphaMode::Mask;
    ormMat.alphaCutoff = 0.4f;
    ormMat.doubleSided = true;
    ormMat.albedoTexture = "res://assets/textures/steel_albedo.png";
    ormMat.normalTexture = "res://assets/textures/steel_normal.png";
    ormMat.ormTexture = "res://assets/textures/steel_orm.png";
    ormMat.emissiveTexture = "res://assets/textures/steel_emissive.png";

    Assets::MaterialAsset sepMat{};
    sepMat.baseColorFactor = glm::vec4(0.9f, 0.9f, 0.9f, 0.75f);
    sepMat.metallicFactor = 0.1f;
    sepMat.roughnessFactor = 0.7f;
    sepMat.alphaMode = Rendering::AlphaMode::Blend;
    sepMat.aoTexture = "res://assets/textures/brick_ao.png";
    sepMat.roughnessTexture = "res://assets/textures/brick_rough.png";
    sepMat.metallicTexture = "res://assets/textures/brick_metal.png";

    const auto ormId = assets.createMaterialAsset(ormPath, ormMat);
    const auto sepId = assets.createMaterialAsset(separatePath, sepMat);
    const auto *ormRec = ormId ? assets.getRegistry().findById(*ormId) : nullptr;
    check(r,
          ormId && sepId && ormRec && ormRec->type == Assets::AssetType::Material && ormRec->path == ormPath &&
              !assets.createMaterialAsset(ormPath, ormMat).has_value(),
          "MA2 MaterialAsset registers as AssetType::Material and never overwrites");

    if (!ormId || !sepId)
    {
        cleanupImportFolder();
        return;
    }

    const auto h1 = assets.loadMaterialAsset(ormPath);
    const auto h2 = assets.loadMaterialAsset("res://validation_import/materials/../materials/steel_orm.material");
    const auto hSep = assets.loadMaterialAsset(separatePath);
    const auto *loadedOrm = assets.getMaterialAsset(h1);
    const auto *loadedSep = assets.getMaterialAsset(hSep);
    auto stale = h1;
    stale.generation += 1;

    check(r,
          h1.isValid() && h1 == h2 && loadedOrm && *loadedOrm == ormMat && hSep.isValid() && loadedSep &&
              *loadedSep == sepMat && !assets.getMaterialAsset(stale),
          "MA2 ORM and separate MaterialAssets round-trip with stable deduplicated handles");

    // MA3: Parser validation and lenient unknown/missing fields.
    if (const auto scratchFile = project->resolveResourcePath(scratchMatPath))
    {
        const auto writeRaw = [&](std::string_view text) {
            std::ofstream out(*scratchFile, std::ios::trunc);
            out << text;
        };

        writeRaw(R"({ "format_version": 99, "roughnessFactor": 0.5 })");
        const bool badVersion = !Assets::loadMaterialAssetFile(*scratchFile).has_value();

        writeRaw(R"({ "format_version": 1, "alphaMode": "Additive" })");
        const bool badAlpha = !Assets::loadMaterialAssetFile(*scratchFile).has_value();

        writeRaw(R"({ "format_version": 1, "baseColorFactor": [1, 0, 0] })");
        const bool badVec = !Assets::loadMaterialAssetFile(*scratchFile).has_value();

        writeRaw(R"({ "format_version": 1, "roughnessFactor": 0.25, "futureNodeGraph": {} })");
        const auto partial = Assets::loadMaterialAssetFile(*scratchFile);
        const Assets::MaterialAsset defaults{};

        check(r,
              badVersion && badAlpha && badVec && partial && partial->roughnessFactor == 0.25f &&
                  partial->metallicFactor == defaults.metallicFactor && partial->uvTiling == defaults.uvTiling,
              "MA3 loader enforces version/enums/types while defaulting missing and skipping unknown fields");
        cleanupFile(scratchMatPath);
    }

    // MA4: Shared MeshComponent::materialPath across two entities, in-place save, move, and scene round-trip.
    const auto previousMode = engine.getWorldMode();
    engine.setWorldMode(WorldMode::Edit);

    if (!engine.createEmptyScene("V_MaterialShared"))
    {
        check(r, false, "MA4 shared material scene setup");
        cleanupImportFolder();
        return;
    }

    auto *scene = engine.getActiveScene();
    auto meshA = scene->createEntity("MatMeshA");
    auto meshB = scene->createEntity("MatMeshB");
    meshA.set(CS::MeshComponent{"res://assets/models/Floor.glb", std::string(ormPath)});
    meshB.set(CS::MeshComponent{"res://assets/models/Floor.glb", std::string(ormPath)});

    const auto *rtA = meshA.try_get<CS::MeshRuntimeComponent>();
    const auto *rtB = meshB.try_get<CS::MeshRuntimeComponent>();
    check(r,
          rtA && rtB && rtA->material.isValid() && rtA->material == rtB->material &&
              assets.getMaterialAssetRefCount(rtA->material) == 2,
          "MA4 two entities share one loaded MaterialAsset handle");

    Assets::MaterialAsset updated = ormMat;
    updated.roughnessFactor = 0.12f;
    updated.baseColorFactor = glm::vec4(0.1f, 0.9f, 0.2f, 1.0f);
    const bool savedInPlace = assets.saveMaterialAsset(*ormId, updated);
    const auto *liveA = assets.getMaterialAsset(rtA->material);
    check(r,
          savedInPlace && liveA && *liveA == updated,
          "MA5 saveMaterialAsset updates live cached material in place");

    const bool savedScene = engine.saveActiveSceneAs(sharedScenePath);
    const bool movedMat = assets.moveFile(*ormId, movedPath);
    const bool reopenedScene = savedScene && movedMat && engine.loadScene(sharedScenePath);
    scene = engine.getActiveScene();
    const auto findEntity = [&](std::string_view name) -> std::optional<flecs::entity> {
        const auto id = scene ? scene->findEntityByName(name) : std::nullopt;
        return id ? scene->findEntity(*id) : std::nullopt;
    };
    const auto reopenedA = findEntity("MatMeshA");
    const auto *reopenedMeshA = reopenedA ? reopenedA->try_get<CS::MeshComponent>() : nullptr;
    const auto *reopenedRtA = reopenedA ? reopenedA->try_get<CS::MeshRuntimeComponent>() : nullptr;
    check(r,
          reopenedScene && reopenedMeshA && reopenedMeshA->materialPath == movedPath && reopenedRtA &&
              reopenedRtA->material.isValid() && assets.getMaterialAsset(reopenedRtA->material) &&
              *assets.getMaterialAsset(reopenedRtA->material) == updated,
          "MA6 scene round-trip resolves moved MaterialAsset via stable AssetId");

    // MA7: Importing a GLB extracts its materials (and textures) into the Content Browser and auto-links single-material placement.
    if (const auto helmetSrc = project->resolveResourcePath("res://assets/models/DamagedHelmet.glb");
        helmetSrc && std::filesystem::exists(*helmetSrc))
    {
        Scribe::Session session(engine);
        const auto imported = session.importAsset(*helmetSrc, importedGlbPath);
        std::size_t extractedMaterials = 0;
        std::size_t extractedTextures = 0;
        std::string extractedMatPath;
        for (const auto &rec : assets.getRegistry().getRecords())
        {
            if (!rec.missing && rec.path.starts_with("res://validation_import/glb_extract/"))
            {
                if (rec.type == Assets::AssetType::Material)
                {
                    ++extractedMaterials;
                    extractedMatPath = rec.path;
                }
                else if (rec.type == Assets::AssetType::Texture)
                {
                    ++extractedTextures;
                }
            }
        }
        const auto placed = imported.ok() ? session.placeModel(imported.id, glm::vec3(0.0f)) : Scribe::EntityResult{};
        const auto placedEnt = placed.ok() ? scene->findEntity(placed.id) : std::nullopt;
        const auto *placedMesh = placedEnt ? placedEnt->try_get<CS::MeshComponent>() : nullptr;
        const auto *placedRt = placedEnt ? placedEnt->try_get<CS::MeshRuntimeComponent>() : nullptr;

        check(r,
              imported.ok() && extractedMaterials >= 1 && extractedTextures >= 1 && placed.ok() && placedMesh &&
                  placedMesh->materialPath == extractedMatPath && placedRt && placedRt->material.isValid(),
              "MA7 GLB import extracts materials & textures and placeModel auto-links single-material GLB");
        if (placed.ok())
            (void)session.undo();
    }

    // Cleanup scene and validation assets cleanly.
    (void)engine.createEmptyScene("V_MaterialCleanup");
    assets.collectUnusedAssets();
    cleanupFile(sharedScenePath);
    cleanupImportFolder();
    engine.setWorldMode(previousMode);
}
} // namespace Cthulhu::Validation