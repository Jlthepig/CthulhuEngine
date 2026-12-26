#include <cmath>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <limits>
#include <locale>
#include <string>
#include <string_view>
#include <system_error>
#include <algorithm>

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
    static constexpr char hex[] = "0123456789abcdef";
    std::string out;
    out.reserve(text.size());
    for (char c : text)
    {
        const auto byte = static_cast<unsigned char>(c);
        switch (c)
        {
            case '"': out += "\\\""; break;
            case '\\': out += "\\\\"; break;
            case '\b': out += "\\b"; break;
            case '\f': out += "\\f"; break;
            case '\n': out += "\\n"; break;
            case '\r': out += "\\r"; break;
            case '\t': out += "\\t"; break;
            default:
                if (byte < 0x20)
                {
                    out += "\\u00";
                    out += hex[(byte >> 4) & 0xF];
                    out += hex[byte & 0xF];
                }
                else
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
        else if (key == "normalStrength")
        {
            double value{};
            if (field.value().get_double().get(value))
                return fail("INVALID normalStrength IN MATERIAL ASSET");
            material.normalStrength = static_cast<float>(value);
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
                                float vals[2]{};
                                if (!readFloatArray(nf.value(), vals, 2))
                                    return fail("INVALID NODE position");
                                node.position = glm::vec2(vals[0], vals[1]);
                            }
                            else if (nk == "scalarValue")
                            {
                                double d{};
                                if (nf.value().get_double().get(d))
                                    return fail("INVALID NODE scalarValue");
                                node.scalarValue = static_cast<float>(d);
                            }
                            else if (nk == "colorValue")
                            {
                                float vals[4]{};
                                if (!readFloatArray(nf.value(), vals, 4))
                                    return fail("INVALID NODE colorValue");
                                node.colorValue = glm::vec4(vals[0], vals[1], vals[2], vals[3]);
                            }
                            else if (nk == "vec2Value")
                            {
                                float vals[2]{};
                                if (!readFloatArray(nf.value(), vals, 2))
                                    return fail("INVALID NODE vec2Value");
                                node.vec2Value = glm::vec2(vals[0], vals[1]);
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

        out.imbue(std::locale::classic());
        out << std::setprecision(std::numeric_limits<float>::max_digits10);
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

MaterialGraphData buildDefaultMaterialGraph(const MaterialAsset &material)
{
    MaterialGraphData graph{};
    uint32_t nextId = 1;

    // Root Output node (always id = 1)
    MaterialGraphNode outNode{};
    outNode.id = nextId++;
    outNode.kind = MaterialNodeKind::Output;
    outNode.name = "Kraken Material Output";
    outNode.position = glm::vec2(520.0f, 160.0f);
    graph.nodes.push_back(outNode);

    float leftY = 20.0f;
    auto addTexNode = [&](std::string name, const std::string &texPath) -> uint32_t {
        MaterialGraphNode n{};
        n.id = nextId++;
        n.kind = MaterialNodeKind::TextureSample;
        n.name = std::move(name);
        n.position = glm::vec2(30.0f, leftY);
        n.texturePath = texPath;
        leftY += 185.0f;
        graph.nodes.push_back(std::move(n));
        return graph.nodes.back().id;
    };

    // Output input pin indices: 0=BaseColor, 1=Metallic, 2=Roughness, 3=AO, 4=Normal, 5=Emissive, 6=UvTiling
    // TextureSample output pin indices: 0=RGB, 1=R, 2=G, 3=B, 4=A
    if (!material.albedoTexture.empty())
    {
        const uint32_t texId = addTexNode("Albedo Texture", material.albedoTexture);
        const bool tinted = material.baseColorFactor != glm::vec4(1.0f);
        if (tinted)
        {
            MaterialGraphNode tint{};
            tint.id = nextId++;
            tint.kind = MaterialNodeKind::Color;
            tint.name = "Base Tint";
            tint.position = glm::vec2(30.0f, leftY);
            tint.colorValue = material.baseColorFactor;
            leftY += 140.0f;
            graph.nodes.push_back(tint);

            MaterialGraphNode mul{};
            mul.id = nextId++;
            mul.kind = MaterialNodeKind::Multiply;
            mul.name = "Multiply";
            mul.position = glm::vec2(280.0f, 60.0f);
            graph.nodes.push_back(mul);

            graph.links.push_back({texId, 0, mul.id, 0});
            graph.links.push_back({tint.id, 0, mul.id, 1});
            graph.links.push_back({mul.id, 0, outNode.id, 0});
        }
        else
        {
            graph.links.push_back({texId, 0, outNode.id, 0});
        }
    }

    if (!material.ormTexture.empty())
    {
        const uint32_t ormId = addTexNode("ORM Texture", material.ormTexture);
        if (material.aoTexture.empty() && material.aoStrength > 0.0f)
            graph.links.push_back({ormId, 1, outNode.id, 3}); // R -> AO
        if (material.roughnessTexture.empty())
            graph.links.push_back({ormId, 2, outNode.id, 2}); // G -> Roughness
        if (material.metallicTexture.empty())
            graph.links.push_back({ormId, 3, outNode.id, 1}); // B -> Metallic
    }

    if (!material.aoTexture.empty())
    {
        const uint32_t id = addTexNode("AO Map", material.aoTexture);
        graph.links.push_back({id, 1, outNode.id, 3});
    }
    if (!material.roughnessTexture.empty())
    {
        const uint32_t id = addTexNode("Roughness Map", material.roughnessTexture);
        graph.links.push_back({id, 1, outNode.id, 2});
    }
    if (!material.metallicTexture.empty())
    {
        const uint32_t id = addTexNode("Metallic Map", material.metallicTexture);
        graph.links.push_back({id, 1, outNode.id, 1});
    }

    if (!material.normalTexture.empty())
    {
        const uint32_t normId = addTexNode("Normal Map", material.normalTexture);
        if (std::fabs(material.normalStrength - 1.0f) > 0.001f)
        {
            MaterialGraphNode ns{};
            ns.id = nextId++;
            ns.kind = MaterialNodeKind::NormalStrength;
            ns.name = "Normal Strength";
            ns.position = glm::vec2(280.0f, leftY - 140.0f);
            ns.scalarValue = material.normalStrength;
            graph.nodes.push_back(ns);

            graph.links.push_back({normId, 0, ns.id, 0});
            graph.links.push_back({ns.id, 0, outNode.id, 4});
        }
        else
        {
            graph.links.push_back({normId, 0, outNode.id, 4});
        }
    }

    if (!material.emissiveTexture.empty())
    {
        const uint32_t emId = addTexNode("Emissive Map", material.emissiveTexture);
        graph.links.push_back({emId, 0, outNode.id, 5});
    }

    return graph;
}

void compileMaterialGraph(MaterialAsset &material)
{
    if (material.graph.empty())
        return;

    const auto findNode = [&](uint32_t id) -> const MaterialGraphNode * {
        for (const auto &n : material.graph.nodes)
        {
            if (n.id == id)
                return &n;
        }
        return nullptr;
    };

    const MaterialGraphNode *outputNode = nullptr;
    for (const auto &n : material.graph.nodes)
    {
        if (n.kind == MaterialNodeKind::Output)
        {
            outputNode = &n;
            break;
        }
    }
    if (!outputNode)
        return;

    struct SourcePin
    {
        const MaterialGraphNode *node = nullptr;
        uint32_t pin = 0;
    };

    // Follows incoming wire through any chain of Reroute dots (cycle-safe depth cap)
    const auto resolveInput = [&](uint32_t toNode, uint32_t toPin) -> SourcePin {
        uint32_t curNode = toNode;
        uint32_t curPin = toPin;
        for (int hop = 0; hop < 32; ++hop)
        {
            const MaterialGraphLink *found = nullptr;
            for (const auto &l : material.graph.links)
            {
                if (l.toNode == curNode && l.toPin == curPin)
                {
                    found = &l;
                    break;
                }
            }
            if (!found)
                return {};
            const MaterialGraphNode *src = findNode(found->fromNode);
            if (!src)
                return {};
            if (src->kind == MaterialNodeKind::Reroute)
            {
                curNode = src->id;
                curPin = 0;
                continue;
            }
            return {src, found->fromPin};
        }
        return {};
    };

    auto clampFinite = [](float v, float lo, float hi, float fallback) -> float {
        return std::isfinite(v) ? std::clamp(v, lo, hi) : fallback;
    };

    auto evalScalar = [&](const SourcePin &src, float fallback) -> float {
        if (!src.node)
            return fallback;
        if (src.node->kind == MaterialNodeKind::Scalar)
            return std::isfinite(src.node->scalarValue) ? src.node->scalarValue : fallback;
        if (src.node->kind == MaterialNodeKind::Color)
            return std::isfinite(src.node->colorValue.r) ? src.node->colorValue.r : fallback;
        return fallback;
    };

    // 0 Base Color
    material.albedoTexture.clear();
    if (const SourcePin src = resolveInput(outputNode->id, 0); src.node)
    {
        if (src.node->kind == MaterialNodeKind::Color)
        {
            const auto &c = src.node->colorValue;
            material.baseColorFactor = glm::vec4(std::isfinite(c.r) ? std::max(0.0f, c.r) : 1.0f,
                                                 std::isfinite(c.g) ? std::max(0.0f, c.g) : 1.0f,
                                                 std::isfinite(c.b) ? std::max(0.0f, c.b) : 1.0f,
                                                 clampFinite(c.a, 0.0f, 1.0f, 1.0f));
        }
        else if (src.node->kind == MaterialNodeKind::TextureSample)
        {
            material.albedoTexture = src.node->texturePath;
            material.baseColorFactor = glm::vec4(1.0f);
        }
        else if (src.node->kind == MaterialNodeKind::Scalar)
        {
            const float v = std::max(0.0f, src.node->scalarValue);
            material.baseColorFactor = glm::vec4(v, v, v, 1.0f);
        }
        else if (src.node->kind == MaterialNodeKind::Multiply)
        {
            const SourcePin a = resolveInput(src.node->id, 0);
            const SourcePin b = resolveInput(src.node->id, 1);
            glm::vec4 factor(1.0f);
            for (const SourcePin &side : {a, b})
            {
                if (!side.node)
                    continue;
                if (side.node->kind == MaterialNodeKind::TextureSample && material.albedoTexture.empty())
                    material.albedoTexture = side.node->texturePath;
                else if (side.node->kind == MaterialNodeKind::Color)
                    factor *= side.node->colorValue;
                else if (side.node->kind == MaterialNodeKind::Scalar)
                    factor *= glm::vec4(side.node->scalarValue, side.node->scalarValue, side.node->scalarValue, 1.0f);
            }
            material.baseColorFactor = glm::vec4(std::max(0.0f, factor.r), std::max(0.0f, factor.g),
                                                 std::max(0.0f, factor.b), std::clamp(factor.a, 0.0f, 1.0f));
        }
    }

    // 1.3 Metallic (pin 1), Roughness (pin 2), AO (pin 3) >> supported by ORM and separate textures
    struct ChannelEval
    {
        bool connected = false;
        std::string texturePath{};
        uint32_t texturePin = 0; // 1=R, 2=G, 3=B
        float factor = 1.0f;
        bool hasFactor = false;
    };

    const auto evalPbrChannel = [&](uint32_t outPinIdx, float currentManual) -> ChannelEval {
        ChannelEval ch{};
        const SourcePin src = resolveInput(outputNode->id, outPinIdx);
        if (!src.node)
        {
            ch.factor = currentManual;
            return ch;
        }
        ch.connected = true;
        if (src.node->kind == MaterialNodeKind::Scalar)
        {
            ch.factor = clampFinite(src.node->scalarValue, 0.0f, 1.0f, currentManual);
            ch.hasFactor = true;
        }
        else if (src.node->kind == MaterialNodeKind::TextureSample)
        {
            ch.texturePath = src.node->texturePath;
            ch.texturePin = src.pin;
            ch.factor = 1.0f;
            ch.hasFactor = true;
        }
        else if (src.node->kind == MaterialNodeKind::Multiply)
        {
            const SourcePin a = resolveInput(src.node->id, 0);
            const SourcePin b = resolveInput(src.node->id, 1);
            float f = 1.0f;
            for (const SourcePin &side : {a, b})
            {
                if (!side.node)
                    continue;
                if (side.node->kind == MaterialNodeKind::TextureSample && ch.texturePath.empty())
                {
                    ch.texturePath = side.node->texturePath;
                    ch.texturePin = side.pin;
                }
                else
                {
                    f *= evalScalar(side, 1.0f);
                }
            }
            ch.factor = clampFinite(f, 0.0f, 1.0f, currentManual);
            ch.hasFactor = true;
        }
        return ch;
    };

    const ChannelEval metalCh = evalPbrChannel(1, material.metallicFactor);
    const ChannelEval roughCh = evalPbrChannel(2, material.roughnessFactor);
    const ChannelEval aoCh = evalPbrChannel(3, material.aoStrength);

    if (metalCh.hasFactor)
        material.metallicFactor = metalCh.factor;
    if (roughCh.hasFactor)
        material.roughnessFactor = roughCh.factor;
    if (aoCh.hasFactor)
        material.aoStrength = aoCh.factor;

    material.ormTexture.clear();
    material.aoTexture.clear();
    material.roughnessTexture.clear();
    material.metallicTexture.clear();

    // Detect packed ORM usage (G->Roughness and/or B->Metallic from same texture, optionally R->AO)
    std::string ormCandidate;
    if (!roughCh.texturePath.empty() && roughCh.texturePin == 2)
        ormCandidate = roughCh.texturePath;
    else if (!metalCh.texturePath.empty() && metalCh.texturePin == 3)
        ormCandidate = metalCh.texturePath;

    if (!ormCandidate.empty())
    {
        material.ormTexture = ormCandidate;
        if (!aoCh.texturePath.empty() && !(aoCh.texturePath == ormCandidate && aoCh.texturePin == 1))
            material.aoTexture = aoCh.texturePath;
        if (!roughCh.texturePath.empty() && !(roughCh.texturePath == ormCandidate && roughCh.texturePin == 2))
            material.roughnessTexture = roughCh.texturePath;
        if (!metalCh.texturePath.empty() && !(metalCh.texturePath == ormCandidate && metalCh.texturePin == 3))
            material.metallicTexture = metalCh.texturePath;
    }
    else
    {
        material.aoTexture = aoCh.texturePath;
        material.roughnessTexture = roughCh.texturePath;
        material.metallicTexture = metalCh.texturePath;
    }

    // 4 Normal + Normal Strength
    material.normalTexture.clear();
    if (const SourcePin src = resolveInput(outputNode->id, 4); src.node)
    {
        if (src.node->kind == MaterialNodeKind::TextureSample)
        {
            material.normalTexture = src.node->texturePath;
            material.normalStrength = 1.0f;
        }
        else if (src.node->kind == MaterialNodeKind::NormalStrength)
        {
            const SourcePin normIn = resolveInput(src.node->id, 0);
            const SourcePin strIn = resolveInput(src.node->id, 1);
            if (normIn.node && normIn.node->kind == MaterialNodeKind::TextureSample)
                material.normalTexture = normIn.node->texturePath;
            material.normalStrength = std::max(0.0f, strIn.node ? evalScalar(strIn, src.node->scalarValue)
                                                                : src.node->scalarValue);
        }
    }

    // 5 Emissive
    material.emissiveTexture.clear();
    if (const SourcePin src = resolveInput(outputNode->id, 5); src.node)
    {
        if (src.node->kind == MaterialNodeKind::Color)
        {
            material.emissiveColor = glm::max(glm::vec3(src.node->colorValue), glm::vec3(0.0f));
            material.emissiveIntensity = 1.0f;
        }
        else if (src.node->kind == MaterialNodeKind::TextureSample)
        {
            material.emissiveTexture = src.node->texturePath;
            material.emissiveColor = glm::vec3(1.0f);
            material.emissiveIntensity = 1.0f;
        }
        else if (src.node->kind == MaterialNodeKind::Multiply)
        {
            const SourcePin a = resolveInput(src.node->id, 0);
            const SourcePin b = resolveInput(src.node->id, 1);
            glm::vec3 col(1.0f);
            float intensity = 1.0f;
            for (const SourcePin &side : {a, b})
            {
                if (!side.node)
                    continue;
                if (side.node->kind == MaterialNodeKind::TextureSample && material.emissiveTexture.empty())
                    material.emissiveTexture = side.node->texturePath;
                else if (side.node->kind == MaterialNodeKind::Color)
                    col *= glm::max(glm::vec3(side.node->colorValue), glm::vec3(0.0f));
                else if (side.node->kind == MaterialNodeKind::Scalar)
                    intensity *= std::max(0.0f, side.node->scalarValue);
            }
            material.emissiveColor = col;
            material.emissiveIntensity = intensity;
        }
    }

    // 6 UV Tiling
    if (const SourcePin src = resolveInput(outputNode->id, 6); src.node)
    {
        if (src.node->kind == MaterialNodeKind::Vec2)
        {
            material.uvTiling = glm::max(src.node->vec2Value, glm::vec2(0.001f));
        }
        else if (src.node->kind == MaterialNodeKind::Scalar)
        {
            const float s = std::max(0.001f, src.node->scalarValue);
            material.uvTiling = glm::vec2(s, s);
        }
    }
}

} // namespace Cthulhu::Assets