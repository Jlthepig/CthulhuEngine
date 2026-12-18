#pragma once

#include <cstdint>
#include <string>

#include <glm.hpp>

#include "projectRendering.hpp"

namespace Cthulhu::Rendering
{
enum class BackgroundMode : uint8_t
{
    ClearColor = 0,
    CustomColor = 1,
    Sky = 2
};

enum class AmbientLightSource : uint8_t
{
    Sky = 0,
    Color = 1,
    Disabled = 2
};

enum class TonemapMode : uint8_t
{
    Linear = 0,
    Reinhard = 1,
    Filmic = 2,
    ACES = 3
};

struct SceneEnvironmentSettings
{
    // Background
    BackgroundMode backgroundMode{BackgroundMode::Sky};
    glm::vec3 backgroundColor{0.2f, 0.3f, 0.3f};
    float backgroundEnergy{1.0f};

    // Sky
    std::string skyTexturePath{};
    float skyRotationDegrees{0.0f};

    // Ambient Light
    AmbientLightSource ambientSource{AmbientLightSource::Sky};
    glm::vec3 ambientColor{0.18f, 0.20f, 0.24f};
    float ambientEnergy{1.0f};
    float ambientSkyMix{1.0f};

    // Fog
    bool fogEnabled{false};
    glm::vec3 fogColor{0.15f, 0.18f, 0.22f};
    float fogDensity{0.015f};
    float fogHeightFalloff{0.1f};

    // Tonemap
    TonemapMode tonemapMode{TonemapMode::ACES};
    float tonemapExposure{1.0f};
    float tonemapWhitePoint{6.0f};

    // Glow / Bloom
    bool glowEnabled{true};
    float glowIntensity{0.35f};
    float glowThreshold{1.0f};
    float glowSoftKnee{0.5f};

    // SSAO
    bool ssaoEnabled{true};
    float ssaoRadius{0.75f};
    float ssaoIntensity{1.25f};
    float ssaoBias{0.025f};

    // SSR
    bool ssrEnabled{true};
    float ssrMaxDistance{24.0f};
    float ssrThickness{0.25f};
    float ssrFadeIn{0.15f};

    bool operator==(const SceneEnvironmentSettings &) const = default;
};

[[nodiscard]] inline SceneEnvironmentSettings makeFallbackEnvironment(
    const Project::ProjectRenderingSettings &rendering) noexcept
{
    SceneEnvironmentSettings env{};
    env.backgroundColor = glm::vec3(rendering.clearColor[0], rendering.clearColor[1], rendering.clearColor[2]);
    env.ssaoEnabled = rendering.ssaoQuality != Project::EffectQuality::Off;
    env.ssrEnabled = rendering.ssrQuality != Project::EffectQuality::Off;
    return env;
}
} // namespace Cthulhu::Rendering