#include <cmath>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <limits>
#include <string>
#include <string_view>
#include <system_error>

#include <simdjson.h>

#include "assetManager.hpp"
#include "assetType.hpp"
#include "fileReader.hpp"
#include "log_utils.hpp"
#include "materialAsset.hpp"
#include "pathEncoding.hpp"

using KalaHeaders::KalaLog::Log;
using KalaHeaders::KalaLog::LogType;

namespace Cthulhu::Assets
{
namespace
{

bool isValidTexturePath(const std::string &path) noexcept
{
    if (path.empty())
        return true;

    const auto key = normaliseResourcePath(path);
    return key.has_value() && getAssetType(*key) == AssetType::Texture;
}

std::string escapeJson(std::string_view text)
{
    std::string out;
    out.reserve(text.size());
    for (char c : text)
    {
        switch (c)
        {
            case '"':
                out += "\\\"";
                break;
            case '\\':
                out += "\\\\";
                break;
            default:
                if (static_cast<unsigned char>(c) >= 0x20)
                {
                    out += c;
                }
                break;
        }
    }
    return out;
}

std::string_view alphaModeToString(Rendering::AlphaMode mode) noexcept
{
    switch (mode)
    {
        case Rendering::AlphaMode::Opaque:
            return "Opaque";
        case Rendering::AlphaMode::Mask:
            return "Mask";
        case Rendering::AlphaMode::Blend:
            return "Blend";
    }
    return "Opaque";
}

std::optional<Rendering::AlphaMode> alphaModeFromString(std::string_view text) noexcept
{
    if (text == "Opaque")
        return Rendering::AlphaMode::Opaque;
    if (text == "Mask")
        return Rendering::AlphaMode::Mask;
    if (text == "Blend")
        return Rendering::AlphaMode::Blend;
    return std::nullopt;
}

bool readFloatArray(simdjson::ondemand::value value, float *out, std::size_t expectedCount)
{
    simdjson::ondemand::array arr;
    if (value.get_array().get(arr))
        return false;

    std::size_t count = 0;
    for (auto element : arr)
    {
        if (count >= expectedCount)
            return false;
        double number{};
        if (element.get_double().get(number))
            return false;
        out[count++] = static_cast<float>(number);
    }
    return count == expectedCount;
}

} // namespace

bool isValidMaterialAsset(const MaterialAsset &material) noexcept
{
    const bool colorOk = std::isfinite(material.baseColorFactor.r) && material.baseColorFactor.r >= 0.0f &&
                         std::isfinite(material.baseColorFactor.g) && material.baseColorFactor.g >= 0.0f &&
                         std::isfinite(material.baseColorFactor.b) && material.baseColorFactor.b >= 0.0f &&
                         std::isfinite(material.baseColorFactor.a) && material.baseColorFactor.a >= 0.0f &&
                         material.baseColorFactor.a <= 1.0f;

    const bool pbrOk = std::isfinite(material.metallicFactor) && material.metallicFactor >= 0.0f &&
                       material.metallicFactor <= 1.0f && std::isfinite(material.roughnessFactor) &&
                       material.roughnessFactor >= 0.0f && material.roughnessFactor <= 1.0f &&
                       std::isfinite(material.aoStrength) && material.aoStrength >= 0.0f &&
                       material.aoStrength <= 1.0f;

    const bool emissiveOk = std::isfinite(material.emissiveColor.r) && material.emissiveColor.r >= 0.0f &&
                            std::isfinite(material.emissiveColor.g) && material.emissiveColor.g >= 0.0f &&
                            std::isfinite(material.emissiveColor.b) && material.emissiveColor.b >= 0.0f &&
                            std::isfinite(material.emissiveIntensity) && material.emissiveIntensity >= 0.0f;

    const bool uvOk = std::isfinite(material.uvTiling.x) && material.uvTiling.x > 0.0f &&
                      std::isfinite(material.uvTiling.y) && material.uvTiling.y > 0.0f;

    const bool alphaOk = (material.alphaMode == Rendering::AlphaMode::Opaque ||
                          material.alphaMode == Rendering::AlphaMode::Mask ||
                          material.alphaMode == Rendering::AlphaMode::Blend) &&
                         std::isfinite(material.alphaCutoff) && material.alphaCutoff >= 0.0f &&
                         material.alphaCutoff <= 1.0f;

    const bool texturesOk = isValidTexturePath(material.albedoTexture) &&
                            isValidTexturePath(material.normalTexture) &&
                            isValidTexturePath(material.ormTexture) &&
                            isValidTexturePath(material.aoTexture) &&
                            isValidTexturePath(material.roughnessTexture) &&
                            isValidTexturePath(material.metallicTexture) &&
                            isValidTexturePath(material.emissiveTexture);

    return colorOk && pbrOk && emissiveOk && uvOk && alphaOk && texturesOk;
}

std::optional<MaterialAsset> loadMaterialAssetFile(const std::filesystem::path &filePath)
{
    const std::string utf8Path = Utils::pathToUtf8(filePath);
    auto fail = [&](const std::string &message) -> std::optional<MaterialAsset> {
        Log::Print(message + " (" + utf8Path + ")", "MaterialAsset", LogType::LOG_ERROR);
        return std::nullopt;
    };

    const std::string text = Utils::FileReader::readFile(utf8Path);
    if (text.empty())
        return fail("FAILED TO READ MATERIAL ASSET");

    simdjson::ondemand::parser parser;
    simdjson::padded_string json(text);
    auto doc = parser.iterate(json);

    simdjson::ondemand::object root;
    if (doc.get_object().get(root))
        return fail("MATERIAL ASSET ROOT MUST BE A JSON OBJECT");

    MaterialAsset material{};
    bool hasVersion = false;

    auto readTextureField = [&](simdjson::ondemand::value value, std::string &target, std::string_view name) -> bool {
        std::string_view str;
        if (value.get_string().get(str))
            return false;
        if (str.empty())
        {
            target.clear();
            return true;
        }
        const auto norm = normaliseResourcePath(str);
        if (!norm || getAssetType(*norm) != AssetType::Texture)
        {
            Log::Print("INVALID TEXTURE PATH FOR " + std::string(name) + ": " + std::string(str),
                       "MaterialAsset",
                       LogType::LOG_ERROR);
            return false;
        }
        target = *norm;
        return true;
    };

    for (auto field : root)
    {
        std::string_view key;
        if (field.unescaped_key().get(key))
            return fail("INVALID FIELD KEY IN MATERIAL ASSET");

        if (key == "format_version")
        {
            int64_t version{};
            if (field.value().get_int64().get(version) ||
                version != static_cast<int64_t>(MATERIAL_ASSET_FORMAT_VERSION))
                return fail("UNSUPPORTED MATERIAL ASSET format_version");
            hasVersion = true;
        }
        else if (key == "baseColorFactor")
        {
            float values[4]{};
            if (!readFloatArray(field.value(), values, 4))
                return fail("INVALID baseColorFactor IN MATERIAL ASSET");
            material.baseColorFactor = glm::vec4(values[0], values[1], values[2], values[3]);
        }
        else if (key == "metallicFactor")
        {
            double value{};
            if (field.value().get_double().get(value))
                return fail("INVALID metallicFactor IN MATERIAL ASSET");
            material.metallicFactor = static_cast<float>(value);
        }
        else if (key == "roughnessFactor")
        {
            double value{};
            if (field.value().get_double().get(value))
                return fail("INVALID roughnessFactor IN MATERIAL ASSET");
            material.roughnessFactor = static_cast<float>(value);
        }
        else if (key == "aoStrength")
        {
            double value{};
            if (field.value().get_double().get(value))
                return fail("INVALID aoStrength IN MATERIAL ASSET");
            material.aoStrength = static_cast<float>(value);
        }
        else if (key == "emissiveColor")
        {
            float values[3]{};
            if (!readFloatArray(field.value(), values, 3))
                return fail("INVALID emissiveColor IN MATERIAL ASSET");
            material.emissiveColor = glm::vec3(values[0], values[1], values[2]);
        }
        else if (key == "emissiveIntensity")
        {
            double value{};
            if (field.value().get_double().get(value))
                return fail("INVALID emissiveIntensity IN MATERIAL ASSET");
            material.emissiveIntensity = static_cast<float>(value);
        }
        else if (key == "uvTiling")
        {
            float values[2]{};
            if (!readFloatArray(field.value(), values, 2))
                return fail("INVALID uvTiling IN MATERIAL ASSET");
            material.uvTiling = glm::vec2(values[0], values[1]);
        }
        else if (key == "alphaMode")
        {
            std::string_view modeText;
            if (field.value().get_string().get(modeText))
                return fail("INVALID alphaMode IN MATERIAL ASSET");
            const auto parsed = alphaModeFromString(modeText);
            if (!parsed)
                return fail("UNKNOWN alphaMode IN MATERIAL ASSET: " + std::string(modeText));
            material.alphaMode = *parsed;
        }
        else if (key == "alphaCutoff")
        {
            double value{};
            if (field.value().get_double().get(value))
                return fail("INVALID alphaCutoff IN MATERIAL ASSET");
            material.alphaCutoff = static_cast<float>(value);
        }
        else if (key == "doubleSided")
        {
            bool value{};
            if (field.value().get_bool().get(value))
                return fail("INVALID doubleSided IN MATERIAL ASSET");
            material.doubleSided = value;
        }
        else if (key == "albedoTexture")
        {
            if (!readTextureField(field.value(), material.albedoTexture, key))
                return fail("INVALID albedoTexture IN MATERIAL ASSET");
        }
        else if (key == "normalTexture")
        {
            if (!readTextureField(field.value(), material.normalTexture, key))
                return fail("INVALID normalTexture IN MATERIAL ASSET");
        }
        else if (key == "ormTexture")
        {
            if (!readTextureField(field.value(), material.ormTexture, key))
                return fail("INVALID ormTexture IN MATERIAL ASSET");
        }
        else if (key == "aoTexture")
        {
            if (!readTextureField(field.value(), material.aoTexture, key))
                return fail("INVALID aoTexture IN MATERIAL ASSET");
        }
        else if (key == "roughnessTexture")
        {
            if (!readTextureField(field.value(), material.roughnessTexture, key))
                return fail("INVALID roughnessTexture IN MATERIAL ASSET");
        }
        else if (key == "metallicTexture")
        {
            if (!readTextureField(field.value(), material.metallicTexture, key))
                return fail("INVALID metallicTexture IN MATERIAL ASSET");
        }
        else if (key == "emissiveTexture")
        {
            if (!readTextureField(field.value(), material.emissiveTexture, key))
                return fail("INVALID emissiveTexture IN MATERIAL ASSET");
        }
        else
        {
            if (field.value().type().error())
                return fail("MALFORMED FIELD VALUE IN MATERIAL ASSET: " + std::string(key));
            Log::Print("UNKNOWN FIELD IGNORED IN MATERIAL ASSET: " + std::string(key),
                       "MaterialAsset",
                       LogType::LOG_WARNING);
        }
    }

    if (!hasVersion)
        return fail("MATERIAL ASSET IS MISSING format_version");

    if (!isValidMaterialAsset(material))
        return fail("MATERIAL ASSET HAS OUT-OF-RANGE VALUES");

    return material;
}

bool saveMaterialAssetFile(const std::filesystem::path &filePath, const MaterialAsset &material)
{
    if (!isValidMaterialAsset(material))
    {
        Log::Print("REFUSING TO SAVE INVALID MATERIAL ASSET", "MaterialAsset", LogType::LOG_ERROR);
        return false;
    }

    std::error_code error;
    if (!filePath.parent_path().empty())
    {
        std::filesystem::create_directories(filePath.parent_path(), error);
        if (error)
        {
            Log::Print("FAILED TO CREATE DIRECTORY FOR MATERIAL ASSET: " + Utils::pathToUtf8(filePath),
                       "MaterialAsset",
                       LogType::LOG_ERROR);
            return false;
        }
    }

    auto temp = filePath;
    temp += ".tmp";
    {
        std::ofstream out(temp, std::ios::trunc);
        if (!out.is_open())
        {
            Log::Print("FAILED TO WRITE MATERIAL ASSET: " + Utils::pathToUtf8(temp),
                       "MaterialAsset",
                       LogType::LOG_ERROR);
            return false;
        }

        out << std::setprecision(std::numeric_limits<float>::max_digits10);
        out << "{\n"
            << "    \"format_version\": " << MATERIAL_ASSET_FORMAT_VERSION << ",\n"
            << "    \"baseColorFactor\": [" << material.baseColorFactor.r << ", " << material.baseColorFactor.g << ", "
            << material.baseColorFactor.b << ", " << material.baseColorFactor.a << "],\n"
            << "    \"metallicFactor\": " << material.metallicFactor << ",\n"
            << "    \"roughnessFactor\": " << material.roughnessFactor << ",\n"
            << "    \"aoStrength\": " << material.aoStrength << ",\n"
            << "    \"emissiveColor\": [" << material.emissiveColor.r << ", " << material.emissiveColor.g << ", "
            << material.emissiveColor.b << "],\n"
            << "    \"emissiveIntensity\": " << material.emissiveIntensity << ",\n"
            << "    \"uvTiling\": [" << material.uvTiling.x << ", " << material.uvTiling.y << "],\n"
            << "    \"alphaMode\": \"" << alphaModeToString(material.alphaMode) << "\",\n"
            << "    \"alphaCutoff\": " << material.alphaCutoff << ",\n"
            << "    \"doubleSided\": " << (material.doubleSided ? "true" : "false") << ",\n"
            << "    \"albedoTexture\": \"" << escapeJson(material.albedoTexture) << "\",\n"
            << "    \"normalTexture\": \"" << escapeJson(material.normalTexture) << "\",\n"
            << "    \"ormTexture\": \"" << escapeJson(material.ormTexture) << "\",\n"
            << "    \"aoTexture\": \"" << escapeJson(material.aoTexture) << "\",\n"
            << "    \"roughnessTexture\": \"" << escapeJson(material.roughnessTexture) << "\",\n"
            << "    \"metallicTexture\": \"" << escapeJson(material.metallicTexture) << "\",\n"
            << "    \"emissiveTexture\": \"" << escapeJson(material.emissiveTexture) << "\"\n"
            << "}\n";

        out.flush();
        if (!out.good())
        {
            Log::Print("FAILED WHILE WRITING MATERIAL ASSET: " + Utils::pathToUtf8(temp),
                       "MaterialAsset",
                       LogType::LOG_ERROR);
            out.close();
            std::filesystem::remove(temp, error);
            return false;
        }
    }

    std::filesystem::rename(temp, filePath, error);
    if (error)
    {
        Log::Print("FAILED TO REPLACE MATERIAL ASSET: " + Utils::pathToUtf8(filePath),
                   "MaterialAsset",
                   LogType::LOG_ERROR);
        std::filesystem::remove(temp, error);
        return false;
    }

    return true;
}

} // namespace Cthulhu::Assets