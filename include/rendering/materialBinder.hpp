#pragma once

#include <string>
#include <unordered_map>

#include <glad.h>

#include "shader.hpp"
#include "texture.hpp"

namespace Cthulhu::Assets
{
struct MaterialAsset;
}

namespace Cthulhu::Project
{
class Project;
}

namespace Cthulhu::Rendering
{

struct Material;
struct Renderable;

class MaterialBinder
{
  public:
    MaterialBinder() = default;
    ~MaterialBinder() = default;

    MaterialBinder(const MaterialBinder &) = delete;
    MaterialBinder &operator=(const MaterialBinder &) = delete;
    MaterialBinder(MaterialBinder &&) = delete;
    MaterialBinder &operator=(MaterialBinder &&) = delete;

    void init(GLuint defaultDataTex, GLuint defaultNormalTex) noexcept;
    void beginFrame();
    void shutdown();

    void resetBindCache() noexcept;
    void invalidateTextureCache() noexcept
    {
        textureCacheDirty = true;
    }

    void bind(Shader &shader, const Renderable &renderable, std::size_t meshIndex, const Project::Project *project, bool prepassOnly = false);

  private:
    struct CachedMaterialTexture
    {
        Texture texture{};
        bool loaded = false;
    };

    GLuint resolveMaterialTexture(const std::string &resourcePath,
                                  bool isSRGB,
                                  const Project::Project *project,
                                  GLuint fallback);
    GLuint resolveMaterialOrmTexture(const Assets::MaterialAsset &asset, const Project::Project *project);
    void clearTextureCache();

    GLuint defaultDataTexture = 0;
    GLuint defaultNormalTexture = 0;

    unsigned int cachedMaterialShader = 0;
    const Material *cachedMaterialPtr = nullptr;
    const Assets::MaterialAsset *cachedMaterialAssetPtr = nullptr;
    bool cachedDefaultMaterial = false;
    bool cachedPrepassOnly = false;
    GLuint cachedBaseTex = 0;
    GLuint cachedMrTex = 0;
    GLuint cachedNormalTex = 0;
    GLuint cachedEmissiveTex = 0;

    std::unordered_map<std::string, CachedMaterialTexture> textureCache{};
    bool textureCacheDirty = false;
};
} // namespace Cthulhu::Rendering
