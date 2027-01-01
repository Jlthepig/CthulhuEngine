#include "materialBinder.hpp"
#include "model.hpp"
#include "renderTypes.hpp"

#include <cstddef>
#include <filesystem>

#include "materialAsset.hpp"
#include "project.hpp"

namespace Cthulhu::Rendering
{
void MaterialBinder::init(GLuint defaultDataTex, GLuint defaultNormalTex) noexcept
{
    defaultDataTexture = defaultDataTex;
    defaultNormalTexture = defaultNormalTex;
    resetBindCache();
}

void MaterialBinder::beginFrame()
{
    if (textureCacheDirty)
    {
        clearTextureCache();
        textureCacheDirty = false;
    }
    resetBindCache();
}

void MaterialBinder::shutdown()
{
    clearTextureCache();
    textureCacheDirty = false;
    defaultDataTexture = 0;
    defaultNormalTexture = 0;
    resetBindCache();
}

void MaterialBinder::resetBindCache() noexcept
{
    cachedMaterialShader = 0;
    cachedMaterialPtr = nullptr;
    cachedMaterialAssetPtr = nullptr;
    cachedDefaultMaterial = false;
    cachedPrepassOnly = false;
    cachedBaseTex = 0;
    cachedMrTex = 0;
    cachedNormalTex = 0;
    cachedEmissiveTex = 0;
}

void MaterialBinder::bind(Shader &shader, const Renderable &renderable, std::size_t meshIndex, const Project::Project *project, bool prepassOnly)
{
    const Assets::MaterialAsset *asset = renderable.materialOverride;
    const Material *mat = nullptr;
    if (!asset && renderable.model && meshIndex < renderable.model->meshes.size())
    {
        const int matIdx = renderable.model->meshes[meshIndex].materialIndex;
        if (matIdx >= 0 && matIdx < static_cast<int>(renderable.model->materials.size()))
        {
            mat = &renderable.model->materials[static_cast<std::size_t>(matIdx)];
        }
    }

    const bool isDefault = !asset && !mat;
    const unsigned int shaderId = shader.getId();
    if (cachedMaterialShader == shaderId && cachedPrepassOnly == prepassOnly && cachedDefaultMaterial == isDefault
        && cachedMaterialPtr == mat && cachedMaterialAssetPtr == asset)
    {
        return;
    }

    cachedMaterialShader = shaderId;
    cachedPrepassOnly = prepassOnly;
    cachedDefaultMaterial = isDefault;
    cachedMaterialPtr = mat;
    cachedMaterialAssetPtr = asset;

    glm::vec4 baseColorFactor(1.0f);
    float metallicFactor = 0.0f;
    float roughnessFactor = 1.0f;
    AlphaMode alphaMode = AlphaMode::Opaque;
    float alphaCutoff = 0.5f;
    glm::vec2 uvTiling(1.0f);
    float aoStrength = 0.0f;
    float normalStrength = 1.0f;
    glm::vec3 emissiveFactor(0.0f);

    GLuint baseTex = defaultDataTexture;
    GLuint mrTex = defaultDataTexture;
    GLuint normalTex = defaultNormalTexture;
    GLuint emissiveTex = defaultDataTexture;

    if (asset)
    {
        baseColorFactor = asset->baseColorFactor;
        metallicFactor = asset->metallicFactor;
        roughnessFactor = asset->roughnessFactor;
        alphaMode = asset->alphaMode;
        alphaCutoff = asset->alphaCutoff;
        uvTiling = asset->uvTiling;
        aoStrength = asset->aoStrength;
        normalStrength = asset->normalStrength;
        emissiveFactor = asset->emissiveColor * asset->emissiveIntensity;

        if (!prepassOnly || alphaMode == AlphaMode::Mask)
        {
            baseTex = resolveMaterialTexture(asset->albedoTexture, true, project, defaultDataTexture);
            mrTex = resolveMaterialOrmTexture(*asset, project);
            normalTex = resolveMaterialTexture(asset->normalTexture, false, project, defaultNormalTexture);
            emissiveTex = resolveMaterialTexture(asset->emissiveTexture, true, project, defaultDataTexture);
        }
    }
    else if (mat)
    {
        const auto &modelTextures = renderable.model->textures;
        const auto texAt = [&](int idx, GLuint fallback) -> GLuint
        {
            return (idx >= 0 && idx < static_cast<int>(modelTextures.size())
                        ? modelTextures[static_cast<std::size_t>(idx)].getID()
                        : fallback);
        };

        baseColorFactor = mat->baseColorFactor;
        metallicFactor = mat->metallicFactor;
        roughnessFactor = mat->roughnessFactor;
        alphaMode = mat->alphaMode;
        alphaCutoff = mat->alphaCutoff;

        if (!prepassOnly || alphaMode == AlphaMode::Mask)
        {
            baseTex = texAt(mat->baseColorTextureIndex, defaultDataTexture);
            mrTex = texAt(mat->metallicRoughnessTextureIndex, defaultDataTexture);
            normalTex = texAt(mat->normalTextureIndex, defaultNormalTexture);
        }
    }

    shader.setVec4("uBaseColorFactor", baseColorFactor);
    shader.setFloat("uRoughnessFactor", roughnessFactor);
    shader.setInt("uAlphaMode", static_cast<int>(alphaMode));
    shader.setFloat("uAlphaCutoff", alphaCutoff);
    shader.setVec2("uUvTiling", uvTiling);
    shader.setFloat("uNormalStrength", normalStrength);
    if (!prepassOnly)
    {
        shader.setFloat("uMetallicFactor", metallicFactor);
        shader.setFloat("uAoStrength", aoStrength);
        shader.setVec3("uEmissiveFactor", emissiveFactor);
    }

    const auto bindSlot = [](GLenum unit, GLuint tex, GLuint &cached)
    {
        if (cached != tex)
        {
            glActiveTexture(unit);
            glBindTexture(GL_TEXTURE_2D, tex);
            cached = tex;
        }
    };

    if (!prepassOnly || alphaMode == AlphaMode::Mask)
        bindSlot(GL_TEXTURE0, baseTex, cachedBaseTex);
    bindSlot(GL_TEXTURE6, mrTex, cachedMrTex);
    bindSlot(GL_TEXTURE7, normalTex, cachedNormalTex);

    if (!prepassOnly)
        bindSlot(GL_TEXTURE13, emissiveTex, cachedEmissiveTex);
}

void MaterialBinder::clearTextureCache()
{
    textureCache.clear();
}

GLuint MaterialBinder::resolveMaterialTexture(const std::string &resourcePath,
                                              bool isSRGB,
                                              const Project::Project *project,
                                              GLuint fallback)
{
    if (resourcePath.empty() || !project)
        return fallback;

    const std::string cacheKey = (isSRGB ? "srgb|" : "lin|") + resourcePath;
    if (const auto it = textureCache.find(cacheKey); it != textureCache.end())
        return it->second.loaded ? it->second.texture.getID() : fallback;

    CachedMaterialTexture entry{};
    if (const auto file = project->resolveResourcePath(resourcePath))
    {
        glActiveTexture(GL_TEXTURE0);
        cachedBaseTex = 0;
        entry.loaded = entry.texture.loadFromFile(*file, isSRGB);
    }

    const GLuint id = entry.loaded ? entry.texture.getID() : fallback;
    textureCache.emplace(cacheKey, std::move(entry));
    return id;
}

GLuint MaterialBinder::resolveMaterialOrmTexture(const Assets::MaterialAsset &asset, const Project::Project *project)
{
    const bool hasSeparate =
        !asset.aoTexture.empty() || !asset.roughnessTexture.empty() || !asset.metallicTexture.empty();
    if (!hasSeparate)
    {
        return resolveMaterialTexture(asset.ormTexture, false, project, defaultDataTexture);
    }

    if (!project)
        return defaultDataTexture;

    const std::string cacheKey =
        "pack|" + asset.ormTexture + "|" + asset.aoTexture + "|" + asset.roughnessTexture + "|" + asset.metallicTexture;
    if (const auto it = textureCache.find(cacheKey); it != textureCache.end())
        return it->second.loaded ? it->second.texture.getID() : defaultDataTexture;

    const auto resolveOrEmpty = [project](const std::string &res) -> std::filesystem::path {
        if (res.empty())
            return {};
        const auto resolved = project->resolveResourcePath(res);
        return resolved ? *resolved : std::filesystem::path{};
    };

    CachedMaterialTexture entry{};
    glActiveTexture(GL_TEXTURE0);
    cachedBaseTex = 0;
    entry.loaded = entry.texture.loadPackedORM(resolveOrEmpty(asset.ormTexture),
                                               resolveOrEmpty(asset.aoTexture),
                                               resolveOrEmpty(asset.roughnessTexture),
                                               resolveOrEmpty(asset.metallicTexture));

    const GLuint id = entry.loaded ? entry.texture.getID() : defaultDataTexture;
    textureCache.emplace(cacheKey, std::move(entry));
    return id;
}
} // namespace Cthulhu::Rendering
