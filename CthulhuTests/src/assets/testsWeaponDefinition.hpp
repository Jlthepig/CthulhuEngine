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
inline void validateWeaponDefinitions(Engine &engine, Results &r)
{
    auto &assets = engine.getAssetManager();
    const auto *project = engine.getProject();
    if (!project)
    {
        check(r, false, "WD0 project required");
        return;
    }

    constexpr std::string_view originalPath = "res://validation_import/weapons/rifle.weapon";
    constexpr std::string_view movedPath = "res://validation_import/weapons/moved/carbine.weapon";
    constexpr std::string_view sharedScenePath = "res://.cthulhu/validation_weapon_shared.scene";
    constexpr std::string_view scratchWeaponPath = "res://.cthulhu/validation_weapon_parse.weapon";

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
    };

    // WD1: Create, register, and validate WeaponDefinition constraints.
    Assets::WeaponDefinition invalidRate{};
    invalidRate.fireRate = 0.0f;
    Assets::WeaponDefinition invalidMag{};
    invalidMag.magazineSize = 0;
    Assets::WeaponDefinition invalidNan{};
    invalidNan.damage = std::numeric_limits<float>::quiet_NaN();

    check(r,
          !assets.createWeaponDefinition(originalPath, invalidRate).has_value() &&
              !assets.createWeaponDefinition(originalPath, invalidMag).has_value() &&
              !assets.createWeaponDefinition(originalPath, invalidNan).has_value() &&
              !assets.createWeaponDefinition("res://.hidden/bad.weapon", {}).has_value(),
          "WD1 invalid values and hidden destinations are rejected");

    Assets::WeaponDefinition initial{};
    initial.fireRate = 8.5f;
    initial.maxRange = 120.0f;
    initial.damage = 32.0f;
    initial.magazineSize = 24;
    initial.startingReserve = 72;
    initial.reloadTime = 1.75f;

    const auto createdId = assets.createWeaponDefinition(originalPath, initial);
    const auto *record = createdId ? assets.getRegistry().findById(*createdId) : nullptr;
    check(r,
          createdId && record && record->type == Assets::AssetType::Weapon && record->path == originalPath &&
              !assets.createWeaponDefinition(originalPath, initial).has_value(),
          "WD1 WeaponDefinition registers as AssetType::Weapon and never overwrites");

    if (!createdId)
        return;

    // WD2: Load, round-trip, deduplicate, and reject stale handles.
    const auto h1 = assets.loadWeaponDefinition(originalPath);
    const auto h2 = assets.loadWeaponDefinition("res://validation_import/weapons/../weapons/rifle.weapon");
    const auto *loaded = assets.getWeaponDefinition(h1);
    auto stale = h1;
    stale.generation += 1;

    check(r,
          h1.isValid() && h1 == h2 && loaded && *loaded == initial && !assets.getWeaponDefinition(stale),
          "WD2 WeaponDefinition round-trips through AssetManager with stable handles");

    // WD3: Parser validation and lenient unknown/missing fields.
    if (const auto scratchFile = project->resolveResourcePath(scratchWeaponPath))
    {
        const auto writeRaw = [&](std::string_view text) {
            std::ofstream out(*scratchFile, std::ios::trunc);
            out << text;
        };

        writeRaw(R"({ "format_version": 99, "fireRate": 5.0 })");
        const bool badVersionRejected = !Assets::loadWeaponDefinitionFile(*scratchFile).has_value();

        writeRaw(R"({ "format_version": 1, "fireRate": "fast" })");
        const bool badTypeRejected = !Assets::loadWeaponDefinitionFile(*scratchFile).has_value();

        writeRaw(R"({ "format_version": 1, "magazineSize": 0 })");
        const bool badRangeRejected = !Assets::loadWeaponDefinitionFile(*scratchFile).has_value();

        writeRaw(R"({ "format_version": 1, "damage": 45.5, "futureField": true })");
        const auto partial = Assets::loadWeaponDefinitionFile(*scratchFile);
        const Assets::WeaponDefinition defaults{};

        check(r,
              badVersionRejected && badTypeRejected && badRangeRejected && partial && partial->damage == 45.5f &&
                  partial->fireRate == defaults.fireRate && partial->magazineSize == defaults.magazineSize,
              "WD3 loader enforces version/types/ranges while defaulting missing fields and skipping unknown fields");
        cleanupFile(scratchWeaponPath);
    }

    // WD4: Two entities share one WeaponDefinition across save and reopen.
    const auto previousMode = engine.getWorldMode();
    engine.setWorldMode(WorldMode::Edit);

    if (!engine.createEmptyScene("V_WeaponShared"))
    {
        check(r, false, "WD4 shared weapon scene setup");
        return;
    }

    auto *scene = engine.getActiveScene();
    auto gunA = scene->createEntity("WeaponA");
    auto gunB = scene->createEntity("WeaponB");
    gunA.set(CS::WeaponComponent{std::string(originalPath)});
    gunB.set(CS::WeaponComponent{std::string(originalPath)});

    const auto *rtA = gunA.try_get<CS::WeaponRuntimeComponent>();
    const auto *rtB = gunB.try_get<CS::WeaponRuntimeComponent>();
    check(r,
          rtA && rtB && rtA->definition.isValid() && rtA->definition == rtB->definition &&
              assets.getWeaponDefinitionRefCount(rtA->definition) == 2,
          "WD4 two entities share one loaded WeaponDefinition handle");

    const bool savedScene = engine.saveActiveSceneAs(sharedScenePath);
    const bool reopenedScene = savedScene && engine.loadScene(sharedScenePath);
    scene = engine.getActiveScene();

    auto findEntity = [&](std::string_view name) -> std::optional<flecs::entity> {
        const auto id = scene ? scene->findEntityByName(name) : std::nullopt;
        return id ? scene->findEntity(*id) : std::nullopt;
    };

    const auto reopenedA = findEntity("WeaponA");
    const auto reopenedB = findEntity("WeaponB");
    const auto *reopenedRtA = reopenedA ? reopenedA->try_get<CS::WeaponRuntimeComponent>() : nullptr;
    const auto *reopenedRtB = reopenedB ? reopenedB->try_get<CS::WeaponRuntimeComponent>() : nullptr;
    const auto *reopenedDef = reopenedRtA ? assets.getWeaponDefinition(reopenedRtA->definition) : nullptr;
    check(r,
          reopenedScene && reopenedRtA && reopenedRtB && reopenedRtA->definition == reopenedRtB->definition &&
              reopenedDef && *reopenedDef == initial,
          "WD4 both entities reference the same tuning across save and reopen");

    // WD5: Saving updated tuning propagates immediately to both entities and persists on disk.
    Assets::WeaponDefinition updated = initial;
    updated.damage = 42.0f;
    updated.magazineSize = 18;
    updated.reloadTime = 2.25f;

    const auto handleBeforeSave = reopenedRtA ? reopenedRtA->definition : Assets::WeaponDefinitionHandle{};
    const bool savedUpdated = assets.saveWeaponDefinition(*createdId, updated);
    const auto *afterSaveA = reopenedRtA ? assets.getWeaponDefinition(reopenedRtA->definition) : nullptr;
    const auto *afterSaveB = reopenedRtB ? assets.getWeaponDefinition(reopenedRtB->definition) : nullptr;
    const auto diskCopy = project->resolveResourcePath(originalPath)
                              ? Assets::loadWeaponDefinitionFile(*project->resolveResourcePath(originalPath))
                              : std::nullopt;
    check(r,
          savedUpdated && reopenedRtA && reopenedRtA->definition == handleBeforeSave && afterSaveA && afterSaveB &&
              *afterSaveA == updated && *afterSaveB == updated && diskCopy && *diskCopy == updated,
          "WD5 saving updated tuning updates all referencing entities in place and on disk");

    // WD6: Moving the asset updates open-scene references and resolves saved scenes by AssetId.
    Scribe::Session session(engine);
    const auto moved = session.moveAsset(*createdId, movedPath);
    const auto *movedRecord = assets.getRegistry().findById(*createdId);
    const auto *movedCfgA = reopenedA ? reopenedA->try_get<CS::WeaponComponent>() : nullptr;
    const auto *movedCfgB = reopenedB ? reopenedB->try_get<CS::WeaponComponent>() : nullptr;
    check(r,
          moved.ok() && movedRecord && movedRecord->path == movedPath && movedCfgA && movedCfgB &&
              movedCfgA->definitionPath == movedPath && movedCfgB->definitionPath == movedPath && reopenedRtA &&
              reopenedRtA->definition == handleBeforeSave,
          "WD6 moving the weapon updates open-scene paths while preserving AssetId and handle");

    // Reload the earlier saved scene (whose path hint is still originalPath, while its AssetId matches createdId).
    const bool resolvedAfterMove = engine.loadScene(sharedScenePath);
    scene = engine.getActiveScene();
    const auto resolvedA = findEntity("WeaponA");
    const auto resolvedB = findEntity("WeaponB");
    const auto *resolvedCfgA = resolvedA ? resolvedA->try_get<CS::WeaponComponent>() : nullptr;
    const auto *resolvedCfgB = resolvedB ? resolvedB->try_get<CS::WeaponComponent>() : nullptr;
    const auto *resolvedRtA = resolvedA ? resolvedA->try_get<CS::WeaponRuntimeComponent>() : nullptr;
    const auto *resolvedDef = resolvedRtA ? assets.getWeaponDefinition(resolvedRtA->definition) : nullptr;
    check(r,
          resolvedAfterMove && resolvedCfgA && resolvedCfgB && resolvedCfgA->definitionPath == movedPath &&
              resolvedCfgB->definitionPath == movedPath && resolvedDef && *resolvedDef == updated,
          "WD6 reloading a saved scene resolves the moved weapon definition by AssetId");

    // WD7: Delete refused while referenced; missing weapon keeps authoring path; clean teardown.
    check(r, !assets.deleteFile(*createdId), "WD7 deleting a referenced weapon definition is refused");

    auto missingGun = scene->createEntity("MissingWeapon");
    missingGun.set(CS::WeaponComponent{"res://validation_import/weapons/no_such.weapon"});
    check(r,
          missingGun.get<CS::WeaponComponent>().definitionPath == "res://validation_import/weapons/no_such.weapon" &&
              !missingGun.has<CS::WeaponRuntimeComponent>(),
          "WD7 missing weapon file keeps authoring path with no runtime");

    // WD9: Scribe createWeaponDefinition / saveWeaponDefinition emit asset events and refuse Play.
    {
        constexpr std::string_view scribeWeaponPath = "res://validation_import/weapons/pistol.weapon";
        (void)session.takeEvents();
        Assets::WeaponDefinition pistol{};
        pistol.fireRate = 5.0f;
        pistol.damage = 18.0f;
        pistol.magazineSize = 12;
        const auto created = session.createWeaponDefinition(scribeWeaponPath, pistol);
        const auto createEvents = session.takeEvents();
        const bool sawCreate =
            createEvents.size() == 1 && createEvents.front().type == Scribe::ChangeType::AssetCreated &&
            createEvents.front().assetId == created.id;
        pistol.damage = 22.0f;
        const auto saved =
            created.ok() ? session.saveWeaponDefinition(created.id, pistol) : Scribe::Result::failed("");
        const auto saveEvents = session.takeEvents();
        const bool sawSave = saveEvents.size() == 1 && saveEvents.front().type == Scribe::ChangeType::AssetSaved &&
                             saveEvents.front().assetId == created.id;
        bool refusedInPlay = false;
        if (engine.play())
        {
            refusedInPlay =
                !session.createWeaponDefinition("res://validation_import/weapons/blocked.weapon").ok() &&
                !session.saveWeaponDefinition(created.id, pistol).ok();
            (void)engine.stop();
        }
        check(r, created.ok() && sawCreate && saved.ok() && sawSave && refusedInPlay,
              "WD9 Scribe weapon create/save emit asset events and refuse Play");
        assets.collectUnusedAssets();
        if (created.ok())
            (void)assets.deleteFile(created.id);
    }

    engine.setWorldMode(previousMode);
    check(r, engine.loadScene(SAVE_PATH), "WD8 restore validation scene");
    assets.collectUnusedAssets();

    check(r, assets.deleteFile(*createdId), "WD8 unreferenced weapon definition deletes cleanly");
    cleanupFile(sharedScenePath);
    cleanupImportFolder();
}
} // namespace Cthulhu::Validation
