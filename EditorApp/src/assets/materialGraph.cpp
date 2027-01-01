#include "materialGraph.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <string>
#include <utility>

namespace Cthulhu::Editor
{
using Assets::MaterialAsset;
using Assets::MaterialGraphData;
using Assets::MaterialGraphLink;
using Assets::MaterialGraphNode;
using Assets::MaterialNodeKind;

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

    // 1..3 Metallic (pin 1), Roughness (pin 2), AO (pin 3) >> supported by ORM and separate textures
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
} // namespace Cthulhu::Editor
