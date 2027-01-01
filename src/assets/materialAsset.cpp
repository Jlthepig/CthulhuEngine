#include <algorithm>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <string>
#include <string_view>

#include <simdjson.h>

#include "assetJson.hpp"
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

std::string_view nodeKindToString(MaterialNodeKind kind) noexcept
{
    switch (kind)
    {
        case MaterialNodeKind::Output:
            return "Output";
        case MaterialNodeKind::TextureSample:
            return "TextureSample";
        case MaterialNodeKind::Scalar:
            return "Scalar";
        case MaterialNodeKind::Color:
            return "Color";
        case MaterialNodeKind::Vec2:
            return "Vec2";
        case MaterialNodeKind::NormalStrength:
            return "NormalStrength";
        case MaterialNodeKind::Multiply:
            return "Multiply";
        case MaterialNodeKind::Reroute:
            return "Reroute";
    }
    return "Scalar";
}

std::optional<MaterialNodeKind> nodeKindFromString(std::string_view text) noexcept
{
    if (text == "Output")
        return MaterialNodeKind::Output;
    if (text == "TextureSample")
        return MaterialNodeKind::TextureSample;
    if (text == "Scalar")
        return MaterialNodeKind::Scalar;
    if (text == "Color")
        return MaterialNodeKind::Color;
    if (text == "Vec2")
        return MaterialNodeKind::Vec2;
    if (text == "NormalStrength")
        return MaterialNodeKind::NormalStrength;
    if (text == "Multiply")
        return MaterialNodeKind::Multiply;
    if (text == "Reroute")
        return MaterialNodeKind::Reroute;
    return std::nullopt;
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
                       material.aoStrength <= 1.0f && std::isfinite(material.normalStrength) && material.normalStrength >= 0.0f;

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

    bool graphOk = true;
    for (const auto &node : material.graph.nodes)
    {
        const bool nodeFinite = std::isfinite(node.position.x) && std::isfinite(node.position.y) &&
                                std::isfinite(node.scalarValue) && std::isfinite(node.colorValue.r) &&
                                std::isfinite(node.colorValue.g) && std::isfinite(node.colorValue.b) &&
                                std::isfinite(node.colorValue.a) && std::isfinite(node.vec2Value.x) &&
                                std::isfinite(node.vec2Value.y);
        if (!nodeFinite || !isValidTexturePath(node.texturePath))
        {
            graphOk = false;
            break;
        }
    }

    return colorOk && pbrOk && emissiveOk && uvOk && alphaOk && texturesOk && graphOk;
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
            if (!readJsonVec4(field.value(), material.baseColorFactor))
                return fail("INVALID baseColorFactor IN MATERIAL ASSET");
        }
        else if (key == "metallicFactor")
        {
            if (!readJsonFloat(field.value(), material.metallicFactor))
                return fail("INVALID metallicFactor IN MATERIAL ASSET");
        }
        else if (key == "roughnessFactor")
        {
            if (!readJsonFloat(field.value(), material.roughnessFactor))
                return fail("INVALID roughnessFactor IN MATERIAL ASSET");
        }
        else if (key == "aoStrength")
        {
            if (!readJsonFloat(field.value(), material.aoStrength))
                return fail("INVALID aoStrength IN MATERIAL ASSET");
        }
        else if (key == "emissiveColor")
        {
            if (!readJsonVec3(field.value(), material.emissiveColor))
                return fail("INVALID emissiveColor IN MATERIAL ASSET");
        }
        else if (key == "emissiveIntensity")
        {
            if (!readJsonFloat(field.value(), material.emissiveIntensity))
                return fail("INVALID emissiveIntensity IN MATERIAL ASSET");
        }
        else if (key == "uvTiling")
        {
            if (!readJsonVec2(field.value(), material.uvTiling))
                return fail("INVALID uvTiling IN MATERIAL ASSET");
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
            if (!readJsonFloat(field.value(), material.alphaCutoff))
                return fail("INVALID alphaCutoff IN MATERIAL ASSET");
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
        else if (key == "normalStrength")
        {
            if (!readJsonFloat(field.value(), material.normalStrength))
                return fail("INVALID normalStrength IN MATERIAL ASSET");
        }
        else if (key == "graph")
        {
            simdjson::ondemand::object graphObj;
            if (field.value().get_object().get(graphObj))
                return fail("INVALID graph OBJECT IN MATERIAL ASSET");

            for (auto gField : graphObj)
            {
                std::string_view gKey;
                if (gField.unescaped_key().get(gKey))
                    return fail("INVALID graph KEY IN MATERIAL ASSET");

                if (gKey == "nodes")
                {
                    simdjson::ondemand::array nodesArr;
                    if (gField.value().get_array().get(nodesArr))
                        return fail("INVALID graph.nodes IN MATERIAL ASSET");

                    for (auto nVal : nodesArr)
                    {
                        simdjson::ondemand::object nObj;
                        if (nVal.get_object().get(nObj))
                            return fail("INVALID NODE ENTRY IN MATERIAL GRAPH");

                        MaterialGraphNode node{};
                        for (auto nf : nObj)
                        {
                            std::string_view nk;
                            if (nf.unescaped_key().get(nk))
                                return fail("INVALID NODE KEY IN MATERIAL GRAPH");

                            if (nk == "id")
                            {
                                uint64_t v{};
                                if (nf.value().get_uint64().get(v))
                                    return fail("INVALID NODE id");
                                node.id = static_cast<uint32_t>(v);
                            }
                            else if (nk == "kind")
                            {
                                std::string_view kStr;
                                if (nf.value().get_string().get(kStr))
                                    return fail("INVALID NODE kind");
                                const auto parsed = nodeKindFromString(kStr);
                                if (!parsed)
                                    return fail("UNKNOWN NODE kind: " + std::string(kStr));
                                node.kind = *parsed;
                            }
                            else if (nk == "name")
                            {
                                std::string_view s;
                                if (nf.value().get_string().get(s))
                                    return fail("INVALID NODE name");
                                node.name.assign(s);
                            }
                            else if (nk == "position")
                            {
                                if (!readJsonVec2(nf.value(), node.position))
                                    return fail("INVALID NODE position");
                            }
                            else if (nk == "scalarValue")
                            {
                                if (!readJsonFloat(nf.value(), node.scalarValue))
                                    return fail("INVALID NODE scalarValue");
                            }
                            else if (nk == "colorValue")
                            {
                                if (!readJsonVec4(nf.value(), node.colorValue))
                                    return fail("INVALID NODE colorValue");
                            }
                            else if (nk == "vec2Value")
                            {
                                if (!readJsonVec2(nf.value(), node.vec2Value))
                                    return fail("INVALID NODE vec2Value");
                            }
                            else if (nk == "texturePath")
                            {
                                if (!readTextureField(nf.value(), node.texturePath, nk))
                                    return fail("INVALID NODE texturePath");
                            }
                        }
                        material.graph.nodes.push_back(std::move(node));
                    }
                }
                else if (gKey == "links")
                {
                    simdjson::ondemand::array linksArr;
                    if (gField.value().get_array().get(linksArr))
                        return fail("INVALID graph.links IN MATERIAL ASSET");

                    for (auto lVal : linksArr)
                    {
                        simdjson::ondemand::object lObj;
                        if (lVal.get_object().get(lObj))
                            return fail("INVALID LINK ENTRY IN MATERIAL GRAPH");

                        MaterialGraphLink link{};
                        for (auto lf : lObj)
                        {
                            std::string_view lk;
                            if (lf.unescaped_key().get(lk))
                                return fail("INVALID LINK KEY IN MATERIAL GRAPH");

                            uint64_t v{};
                            if (lf.value().get_uint64().get(v))
                                return fail("INVALID LINK FIELD VALUE");

                            if (lk == "fromNode")
                                link.fromNode = static_cast<uint32_t>(v);
                            else if (lk == "fromPin")
                                link.fromPin = static_cast<uint32_t>(v);
                            else if (lk == "toNode")
                                link.toNode = static_cast<uint32_t>(v);
                            else if (lk == "toPin")
                                link.toPin = static_cast<uint32_t>(v);
                        }
                        material.graph.links.push_back(link);
                    }
                }
            }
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

    return writeFileAtomically(filePath, "MaterialAsset", "MATERIAL ASSET", [&](std::ostream &out) {
        out << "{\n"
            << "    \"format_version\": " << MATERIAL_ASSET_FORMAT_VERSION << ",\n"
            << "    \"baseColorFactor\": [" << material.baseColorFactor.r << ", " << material.baseColorFactor.g << ", "
            << material.baseColorFactor.b << ", " << material.baseColorFactor.a << "],\n"
            << "    \"metallicFactor\": " << material.metallicFactor << ",\n"
            << "    \"roughnessFactor\": " << material.roughnessFactor << ",\n"
            << "    \"aoStrength\": " << material.aoStrength << ",\n"
            << "    \"normalStrength\": " << material.normalStrength << ",\n"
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
            << "    \"emissiveTexture\": \"" << escapeJson(material.emissiveTexture) << "\"";

        if (!material.graph.empty())
        {
            out << ",\n    \"graph\": {\n        \"nodes\": [";
            for (std::size_t i = 0; i < material.graph.nodes.size(); ++i)
            {
                const auto &node = material.graph.nodes[i];
                out << (i == 0 ? "\n" : ",\n") << "            { \"id\": " << node.id << ", \"kind\": \""
                    << nodeKindToString(node.kind) << "\", \"name\": \"" << escapeJson(node.name) << "\", \"position\": ["
                    << node.position.x << ", " << node.position.y << "]";
                if (node.kind == MaterialNodeKind::Scalar || node.kind == MaterialNodeKind::NormalStrength)
                {
                    out << ", \"scalarValue\": " << node.scalarValue;
                }
                else if (node.kind == MaterialNodeKind::Color)
                {
                    out << ", \"colorValue\": [" << node.colorValue.r << ", " << node.colorValue.g << ", "
                        << node.colorValue.b << ", " << node.colorValue.a << "]";
                }
                else if (node.kind == MaterialNodeKind::Vec2)
                {
                    out << ", \"vec2Value\": [" << node.vec2Value.x << ", " << node.vec2Value.y << "]";
                }
                else if (node.kind == MaterialNodeKind::TextureSample && !node.texturePath.empty())
                {
                    out << ", \"texturePath\": \"" << escapeJson(node.texturePath) << "\"";
                }
                out << " }";
            }
            out << (material.graph.nodes.empty() ? "],\n" : "\n        ],\n");
            out << "        \"links\": [";
            for (std::size_t i = 0; i < material.graph.links.size(); ++i)
            {
                const auto &link = material.graph.links[i];
                out << (i == 0 ? "\n" : ",\n") << "            { \"fromNode\": " << link.fromNode
                    << ", \"fromPin\": " << link.fromPin << ", \"toNode\": " << link.toNode << ", \"toPin\": "
                    << link.toPin << " }";
            }
            out << (material.graph.links.empty() ? "]\n    }\n" : "\n        ]\n    }\n");
        }
        else
        {
            out << "\n";
        }
        out << "}\n";
    });
}

} // namespace Cthulhu::Assets