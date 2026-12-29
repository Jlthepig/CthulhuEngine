#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

namespace Cthulhu::Project
{
inline constexpr uint32_t renderingFormatVersion = 1;

enum class RenderPipelineType : uint8_t
{
    KrakenForwardPlus = 0
};

enum class MsaaMode : uint8_t
{
    Off = 0,
    MSAA2x = 1,
    MSAA4x = 2,
    MSAA8x = 3,
    MSAA16x = 4
};

enum class EffectQuality : uint8_t
{
    Off = 0,
    Low = 1,
    Medium = 2,
    High = 3
};

enum class AmbientOcclusionTechnique : uint8_t
{
    SSAO = 0,
    CORTAO = 1
};

inline constexpr std::array<uint32_t, 5> shadowResolutionOptions{256, 512, 1024, 2048, 4096};
inline constexpr std::array<uint32_t, 4> shadowCascadeOptions{1, 2, 3, 4};

struct ProjectRenderingSettings
{
    RenderPipelineType pipeline = RenderPipelineType::KrakenForwardPlus;
    bool smaaEnabled = true;
    MsaaMode msaaMode = MsaaMode::Off;

    uint32_t directionalShadowResolution = 2048;
    uint32_t directionalShadowCascades = 4;
    uint32_t localShadowResolution = 1024;

    EffectQuality ssaoQuality = EffectQuality::Medium;
    EffectQuality ssrQuality = EffectQuality::Medium;
    AmbientOcclusionTechnique aoTechnique = AmbientOcclusionTechnique::SSAO;

    std::array<float, 3> clearColor{0.2f, 0.3f, 0.3f};

    bool operator==(const ProjectRenderingSettings &) const = default;
};

[[nodiscard]] bool isValidShadowResolution(uint32_t resolution) noexcept;
[[nodiscard]] std::string validateProjectRendering(const ProjectRenderingSettings &settings);

[[nodiscard]] std::string_view renderPipelineToToken(RenderPipelineType pipeline) noexcept;
[[nodiscard]] std::optional<RenderPipelineType> parseRenderPipeline(std::string_view token) noexcept;

[[nodiscard]] std::string_view msaaModeToToken(MsaaMode mode) noexcept;
[[nodiscard]] std::optional<MsaaMode> parseMsaaMode(std::string_view token) noexcept;
[[nodiscard]] bool parseLegacyAntiAliasing(std::string_view token, bool &smaaOut, MsaaMode &msaaOut) noexcept;

[[nodiscard]] std::string_view effectQualityToToken(EffectQuality quality) noexcept;
[[nodiscard]] std::optional<EffectQuality> parseEffectQuality(std::string_view token) noexcept;

[[nodiscard]] std::string_view aoTechniqueToToken(AmbientOcclusionTechnique technique) noexcept;
[[nodiscard]] std::optional<AmbientOcclusionTechnique> parseAOTechnique(std::string_view token) noexcept;

} // namespace Cthulhu::Project