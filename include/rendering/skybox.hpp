#pragma once

#include <cstdint>
#include <filesystem>
#include <string>

#include <glad.h>

#include "mesh.hpp"
#include "shader.hpp"

namespace Cthulhu::Rendering
{
class Skybox
{
  public:
    void load(const std::filesystem::path &engineRoot, const std::filesystem::path &hdrPath);
    bool reloadHDR(const std::filesystem::path &hdrPath);
    void draw(const glm::mat4 &view,
              const glm::mat4 &projection,
              float rotationRadians = 0.0f,
              float energy = 1.0f);

    unsigned int getIrradianceMap() const
    {
        return irradianceMap;
    }

    unsigned int getPrefilterMap() const
    {
        return prefilterMap;
    }

    const std::filesystem::path &getActiveHdrPath() const noexcept
    {
        return activeHdrPath;
    }

    std::uint64_t getReloadCount() const noexcept
    {
        return reloadCount;
    }

    void destroy();

  private:
    unsigned int hdrTexture = 0;
    unsigned int cubemapTexture = 0;
    unsigned int captureFBO = 0;
    unsigned int captureRBO = 0;
    unsigned int irradianceMap = 0;
    unsigned int prefilterMap = 0;
    unsigned int cubeVAO = 0;
    unsigned int cubeVBO = 0;

    Mesh cubeMesh;
    Shader equirectShader;
    Shader skyboxShader;
    Shader irradianceShader;
    Shader prefilterShader;

    bool loadHDR(const std::string &path);
    void convertToCubemap();
    void generateIrradianceMap();
    void generatePrefilterMap();
    void renderCube();

    std::filesystem::path engineResourceRoot;
    std::filesystem::path activeHdrPath;
    std::uint64_t reloadCount = 0;

    bool isLoaded = false;
};

} // namespace Cthulhu::Rendering