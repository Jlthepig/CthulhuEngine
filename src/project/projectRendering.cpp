#include "projectRendering.hpp"

#include <algorithm>
#include <cmath>

namespace Cthulhu::Project
{
bool isValidShadowResolution(uint32_t resolution) noexcept
{
    return std::ranges::find(shadowResolutionOptions, resolution) != shadowResolutionOptions.end();
}

std::string validateProjectRendering(const ProjectRenderingSettings &settings)
{
    if (settings.pipeline != RenderPipelineType::KrakenForwardPlus)
        return "Unsupported rendering pipeline.";

    if (static_cast<uint8_t>(settings.aaMode) > static_cast<uint8_t>(AntiAliasingMode::MSAA16x))
        return "Unsupported anti-aliasing mode.";

    if (!isValidShadowResolution(settings.directionalShadowResolution))
        return "Directional shadow resolution must be 256, 512, 1024, 2048, or 4096.";

    if (settings.directionalShadowCascades < 1 || settings.directionalShadowCascades > 4)
        return "Directional shadow cascades must be between 1 and 4.";

    if (!isValidShadowResolution(settings.localShadowResolution))
        return "Local shadow resolution must be 256, 512, 1024, 2048, or 4096.";

    if (static_cast<uint8_t>(settings.aoTechnique) > static_cast<uint8_t>(AmbientOcclusionTechnique::CORTAO))
        return "Unsupported ambient occlusion technique.";

    if (static_cast<uint8_t>(settings.ssaoQuality) > static_cast<uint8_t>(EffectQuality::High))
        return "Unsupported SSAO quality setting.";

    if (static_cast<uint8_t>(settings.ssrQuality) > static_cast<uint8_t>(EffectQuality::High))
        return "Unsupported SSR quality setting.";

    for (const float channel : settings.clearColor)
    {
        if (!std::isfinite(channel) || channel < 0.0f || channel > 1.0f)
            return "Default clear color channels must be finite values between 0 and 1.";
    }

    return {};
}

std::string_view renderPipelineToToken(RenderPipelineType pipeline) noexcept
{
    switch (pipeline)
    {
        case RenderPipelineType::KrakenForwardPlus:
        default:
            return "kraken_forward_plus";
    }
}

std::optional<RenderPipelineType> parseRenderPipeline(std::string_view token) noexcept
{
    if (token == "kraken_forward_plus")
        return RenderPipelineType::KrakenForwardPlus;
    return std::nullopt;
}

std::string_view antiAliasingToToken(AntiAliasingMode mode) noexcept
{
    switch (mode)
    {
        case AntiAliasingMode::Off:
            return "off";
        case AntiAliasingMode::FXAA:
            return "fxaa";
        case AntiAliasingMode::MSAA2x:
            return "msaa_2x";
        case AntiAliasingMode::MSAA4x:
            return "msaa_4x";
        case AntiAliasingMode::MSAA8x:
            return "msaa_8x";
        case AntiAliasingMode::MSAA16x:
            return "msaa_16x";
        default:
            return "fxaa";
    }
}

std::optional<AntiAliasingMode> parseAntiAliasingMode(std::string_view token) noexcept
{
    if (token == "off")
        return AntiAliasingMode::Off;
    if (token == "fxaa")
        return AntiAliasingMode::FXAA;
    if (token == "msaa_2x")
        return AntiAliasingMode::MSAA2x;
    if (token == "msaa_4x")
        return AntiAliasingMode::MSAA4x;
    if (token == "msaa_8x")
        return AntiAliasingMode::MSAA8x;
    if (token == "msaa_16x")
        return AntiAliasingMode::MSAA16x;
    return std::nullopt;
}

std::string_view effectQualityToToken(EffectQuality quality) noexcept
{
    switch (quality)
    {
        case EffectQuality::Off:
            return "off";
        case EffectQuality::Low:
            return "low";
        case EffectQuality::Medium:
            return "medium";
        case EffectQuality::High:
            return "high";
        default:
            return "medium";
    }
}

std::optional<EffectQuality> parseEffectQuality(std::string_view token) noexcept
{
    if (token == "off")
        return EffectQuality::Off;
    if (token == "low")
        return EffectQuality::Low;
    if (token == "medium")
        return EffectQuality::Medium;
    if (token == "high")
        return EffectQuality::High;
    return std::nullopt;
}

std::string_view aoTechniqueToToken(AmbientOcclusionTechnique technique) noexcept
{
    switch (technique)
    {
        case AmbientOcclusionTechnique::CORTAO:
            return "cortao";
        case AmbientOcclusionTechnique::SSAO:
        default:
            return "ssao";
    }
}

std::optional<AmbientOcclusionTechnique> parseAOTechnique(std::string_view token) noexcept
{
    if (token == "ssao")
        return AmbientOcclusionTechnique::SSAO;
    if (token == "cortao")
        return AmbientOcclusionTechnique::CORTAO;
    return std::nullopt;
}

} // namespace Cthulhu::Project