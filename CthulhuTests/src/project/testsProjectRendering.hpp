#pragma once

#include <cmath>
#include <filesystem>
#include <fstream>
#include <limits>
#include <string>
#include <string_view>

#include "../testCommon.hpp"
#include "project.hpp"
#include "session.hpp"

namespace Cthulhu::Validation
{
inline void validateProjectRendering(Engine &engine, const std::filesystem::path &directory, Results &r)
{
    using namespace Cthulhu::Project;
    using ProjectFile = Cthulhu::Project::Project;

    const auto root = directory / ("validation_rendering_" + inputActionIdToString(generateInputActionId()));
    auto project = ProjectFile::createProject(root, {});
    check(r, project.has_value(), "PR1 create project with default Kraken rendering settings");
    if (!project)
        return;

    struct Cleanup
    {
        const std::filesystem::path &root;
        ~Cleanup()
        {
            std::error_code error;
            std::filesystem::remove_all(root, error);
        }
    } cleanup{root};

    const auto &file = project->getProjectFilePath();
    const ProjectRenderingSettings defaults{};
    check(r,
          ProjectRenderingSettings{}.smaaEnabled && ProjectRenderingSettings{}.msaaMode == MsaaMode::Off &&
              project->getConfig().rendering == defaults,
          "PR1 defaults match expected Kraken Forward+ baseline with SMAA");

    // PR2: Edit all rendering fields, persist, unrelated details save, reopen & verify.
    ProjectRenderingSettings edited{};
    edited.pipeline = RenderPipelineType::KrakenForwardPlus;
    edited.smaaEnabled = false;
    edited.msaaMode = MsaaMode::MSAA16x;
    edited.directionalShadowResolution = 4096;
    edited.directionalShadowCascades = 3;
    edited.localShadowResolution = 512;
    edited.ssaoQuality = EffectQuality::High;
    edited.ssrQuality = EffectQuality::Low;
    edited.clearColor = {0.05f, 0.10f, 0.15f};

    const bool saved = project->setRenderingSettings(edited).empty() &&
                       project->setDetails("Rendering Validation", 1600, 900).empty();
    const auto reopened = saved ? ProjectFile::open(file) : std::nullopt;
    const bool roundTripOk =
        reopened.has_value() && reopened->getConfig().rendering.pipeline == edited.pipeline &&
        reopened->getConfig().rendering.smaaEnabled == edited.smaaEnabled &&
        reopened->getConfig().rendering.msaaMode == edited.msaaMode &&
        reopened->getConfig().rendering.directionalShadowResolution == 4096 &&
        reopened->getConfig().rendering.directionalShadowCascades == 3 &&
        reopened->getConfig().rendering.localShadowResolution == 512 &&
        reopened->getConfig().rendering.ssaoQuality == EffectQuality::High &&
        reopened->getConfig().rendering.ssrQuality == EffectQuality::Low &&
        std::abs(reopened->getConfig().rendering.clearColor[0] - 0.05f) < 1e-4f &&
        std::abs(reopened->getConfig().rendering.clearColor[1] - 0.10f) < 1e-4f &&
        std::abs(reopened->getConfig().rendering.clearColor[2] - 0.15f) < 1e-4f;
    check(r, roundTripOk, "PR2 rendering settings round-trip and survive unrelated project saves");

    // PR3: Invalid settings fail without mutating live config.
    auto badRes = edited;
    badRes.directionalShadowResolution = 777;
    auto badCascades = edited;
    badCascades.directionalShadowCascades = 5;
    auto badColorRange = edited;
    badColorRange.clearColor[1] = 1.5f;
    auto badColorNan = edited;
    badColorNan.clearColor[2] = std::numeric_limits<float>::quiet_NaN();

    check(r,
          !project->setRenderingSettings(badRes).empty() && !project->setRenderingSettings(badCascades).empty() &&
              !project->setRenderingSettings(badColorRange).empty() &&
              !project->setRenderingSettings(badColorNan).empty() &&
              project->getConfig().rendering.directionalShadowResolution == 4096,
          "PR3 invalid rendering settings are rejected without mutating saved state");

    const auto writeFixture = [&](std::string_view contents) {
        std::ofstream out(file, std::ios::binary | std::ios::trunc);
        out << contents;
        out.close();
        return static_cast<bool>(out);
    };

    // PR4: Legacy project without rendering.* loads defaults cleanly.
    const bool legacyLoaded = writeFixture("name = \"Legacy\"\nwindowWidth = 1280\nwindowHeight = 720\n");
    const auto legacyProj = legacyLoaded ? ProjectFile::open(file) : std::nullopt;
    check(r,
          legacyProj.has_value() && legacyProj->getConfig().rendering == defaults,
          "PR4 legacy project file without rendering.* falls back to Kraken defaults");

    // PR5: Corrupt rendering.* entries fail parsing cleanly.
    const bool badVersionRejected =
        writeFixture("name = \"BadVer\"\nwindowWidth = 1280\nwindowHeight = 720\nrendering.version = 99\n") &&
        !ProjectFile::open(file).has_value();
    const bool badEnumRejected =
        writeFixture("name = \"BadAA\"\nwindowWidth = 1280\nwindowHeight = 720\nrendering.version = 1\nrendering.aa = taa\n") &&
        !ProjectFile::open(file).has_value();
    const bool dupKeyRejected =
        writeFixture("name = \"Dup\"\nwindowWidth = 1280\nwindowHeight = 720\nrendering.version = 1\nrendering.ssao = low\nrendering.ssao = high\n") &&
        !ProjectFile::open(file).has_value();
    const bool unknownKeyRejected =
        writeFixture("name = \"Unk\"\nwindowWidth = 1280\nwindowHeight = 720\nrendering.version = 1\nrendering.bogus = 1\n") &&
        !ProjectFile::open(file).has_value();
    const bool missingVersionRejected =
        writeFixture("name = \"NoVer\"\nwindowWidth = 1280\nwindowHeight = 720\nrendering.aa = off\n") &&
        !ProjectFile::open(file).has_value();

    check(r,
          badVersionRejected && badEnumRejected && dupKeyRejected && unknownKeyRejected && missingVersionRejected,
          "PR5 corrupt rendering.* records fail project parsing");
    bool legacySmaa = false;
    MsaaMode legacyMsaa = MsaaMode::MSAA4x;
    const bool legacyFxaaOk = parseLegacyAntiAliasing("fxaa", legacySmaa, legacyMsaa);
    check(r,
          legacyFxaaOk && legacySmaa && legacyMsaa == MsaaMode::Off,
          "PR5 legacy fxaa token parses as SMAA");

    // PR6: Scribe::Session::setProjectRendering updates live Renderer in Edit mode and refuses in Play mode.
    if (const auto *liveProj = engine.getProject())
    {
        const auto original = liveProj->getConfig().rendering;
        const auto previousMode = engine.getWorldMode();
        Scribe::Session session(engine);

        engine.setWorldMode(WorldMode::Play);
        const bool refusedInPlay = !session.setProjectRendering(edited).ok();

        engine.setWorldMode(WorldMode::Edit);
        const bool appliedInEdit = session.setProjectRendering(edited).ok();
        const auto &liveCfg = engine.getRenderer().getConfig();
        const bool rendererUpdated =
            appliedInEdit && liveCfg.rendering == edited &&
            std::abs(liveCfg.clearColor.r - edited.clearColor[0]) < 1e-4f &&
            std::abs(liveCfg.clearColor.g - edited.clearColor[1]) < 1e-4f &&
            std::abs(liveCfg.clearColor.b - edited.clearColor[2]) < 1e-4f;

        const bool restored = session.setProjectRendering(original).ok();
        engine.setWorldMode(previousMode);

        check(r, refusedInPlay && rendererUpdated && restored, "PR6 Scribe setProjectRendering applies live and enforces Edit mode");
    }
}
} // namespace Cthulhu::Validation