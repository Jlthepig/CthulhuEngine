#pragma once

#include <cstdint>
#include <string>
#include <unordered_map>

#include <glad.h>

#include "materialAsset.hpp"
#include "texture.hpp"

namespace Cthulhu::Project
{
class Project;
}

namespace Cthulhu::Editor
{
enum class PreviewShape : uint8_t
{
    Sphere = 0,
    Cube = 1,
    Plane = 2
};

class MaterialPreviewRenderer
{
  public:
    MaterialPreviewRenderer() = default;
    ~MaterialPreviewRenderer() = default;

    MaterialPreviewRenderer(const MaterialPreviewRenderer &) = delete;
    MaterialPreviewRenderer &operator=(const MaterialPreviewRenderer &) = delete;

    void render(const Assets::MaterialAsset &material,
                const Project::Project *project,
                PreviewShape shape,
                float yawRadians,
                float pitchRadians,
                float distance,
                int viewportX,
                int viewportY,
                int viewportWidth,
                int viewportHeight);

    void clearTextureCache();
    void shutdown();

  private:
    struct PreviewMesh
    {
        GLuint vao = 0;
        GLuint vbo = 0;
        GLuint ebo = 0;
        GLsizei indexCount = 0;
    };

    struct CachedTex
    {
        Rendering::Texture texture{};
        bool loaded = false;
    };

    bool ensureInitialized();
    void buildSphereMesh();
    void buildCubeMesh();
    void buildPlaneMesh();
    void uploadMesh(PreviewMesh &mesh, const float *vertices, std::size_t floatCount, const uint32_t *indices, std::size_t indexCount);
    void destroyMesh(PreviewMesh &mesh) noexcept;

    GLuint resolveTexture(const std::string &resourcePath, bool isSRGB, const Project::Project *project, GLuint fallback);
    GLuint resolveOrmTexture(const Assets::MaterialAsset &material, const Project::Project *project);

    bool initialized = false;
    bool initFailed = false;

    GLuint pbrProgram = 0;
    GLuint backdropProgram = 0;
    GLuint emptyVao = 0;
    GLuint defaultWhiteTex = 0;
    GLuint defaultNormalTex = 0;

    PreviewMesh sphereMesh{};
    PreviewMesh cubeMesh{};
    PreviewMesh planeMesh{};

    std::unordered_map<std::string, CachedTex> textureCache{};
};
} // namespace Cthulhu::Editor