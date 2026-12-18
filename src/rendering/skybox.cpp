#include <ext/matrix_clip_space.hpp>
#include <ext/matrix_transform.hpp>

#include <stb_image.h>

#include "log_utils.hpp"
#include "pathEncoding.hpp"
#include "skybox.hpp"

using KalaHeaders::KalaLog::Log;
using KalaHeaders::KalaLog::LogType;

namespace Cthulhu::Rendering
{
static float cubeVertices[] = {-1.0f, 1.0f,  -1.0f, -1.0f, -1.0f, -1.0f, 1.0f,  -1.0f, -1.0f,
                               1.0f,  -1.0f, -1.0f, 1.0f,  1.0f,  -1.0f, -1.0f, 1.0f,  -1.0f,

                               -1.0f, -1.0f, 1.0f,  -1.0f, -1.0f, -1.0f, -1.0f, 1.0f,  -1.0f,
                               -1.0f, 1.0f,  -1.0f, -1.0f, 1.0f,  1.0f,  -1.0f, -1.0f, 1.0f,

                               1.0f,  -1.0f, -1.0f, 1.0f,  -1.0f, 1.0f,  1.0f,  1.0f,  1.0f,
                               1.0f,  1.0f,  1.0f,  1.0f,  1.0f,  -1.0f, 1.0f,  -1.0f, -1.0f,

                               -1.0f, -1.0f, 1.0f,  -1.0f, 1.0f,  1.0f,  1.0f,  1.0f,  1.0f,
                               1.0f,  1.0f,  1.0f,  1.0f,  -1.0f, 1.0f,  -1.0f, -1.0f, 1.0f,

                               -1.0f, 1.0f,  -1.0f, 1.0f,  1.0f,  -1.0f, 1.0f,  1.0f,  1.0f,
                               1.0f,  1.0f,  1.0f,  -1.0f, 1.0f,  1.0f,  -1.0f, 1.0f,  -1.0f,

                               -1.0f, -1.0f, -1.0f, -1.0f, -1.0f, 1.0f,  1.0f,  -1.0f, -1.0f,
                               1.0f,  -1.0f, -1.0f, -1.0f, -1.0f, 1.0f,  1.0f,  -1.0f, 1.0f};

bool Skybox::loadHDR(const std::string &path)
{
    stbi_set_flip_vertically_on_load(true);

    int width = 0;
    int height = 0;
    int nrChannels = 0;
    float *data = stbi_loadf(path.c_str(), &width, &height, &nrChannels, 3);

    if (!data)
    {
        Log::Print("FAILED TO LOAD HDR: " + path, "Skybox", LogType::LOG_ERROR);
        return false;
    }

    if (hdrTexture != 0)
    {
        glDeleteTextures(1, &hdrTexture);
        hdrTexture = 0;
    }

    glGenTextures(1, &hdrTexture);
    glBindTexture(GL_TEXTURE_2D, hdrTexture);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGB16F, width, height, 0, GL_RGB, GL_FLOAT, data);

    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glBindTexture(GL_TEXTURE_2D, 0);

    stbi_image_free(data);
    Log::Print("HDR LOADED SUCCESSFULLY: " + path, "Skybox", LogType::LOG_SUCCESS);
    return true;
}

void Skybox::convertToCubemap()
{
    if (cubemapTexture != 0)
    {
        glDeleteTextures(1, &cubemapTexture);
        cubemapTexture = 0;
    }

    glGenTextures(1, &cubemapTexture);
    glBindTexture(GL_TEXTURE_CUBE_MAP, cubemapTexture);
    for (unsigned int i = 0; i < 6; i++)
    {
        glTexImage2D(GL_TEXTURE_CUBE_MAP_POSITIVE_X + i, 0, GL_RGB16F, 512, 512, 0, GL_RGB, GL_FLOAT, nullptr);
    }
    glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_WRAP_R, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_MAG_FILTER, GL_LINEAR);

    glBindFramebuffer(GL_FRAMEBUFFER, captureFBO);
    glBindRenderbuffer(GL_RENDERBUFFER, captureRBO);
    glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH_COMPONENT24, 512, 512);
    glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, captureRBO);

    const glm::mat4 captureProjection = glm::perspective(glm::radians(90.0f), 1.0f, 0.1f, 10.0f);
    const glm::mat4 captureViews[] = {
        glm::lookAt(glm::vec3(0.0f), glm::vec3(1.0f, 0.0f, 0.0f), glm::vec3(0.0f, -1.0f, 0.0f)),
        glm::lookAt(glm::vec3(0.0f), glm::vec3(-1.0f, 0.0f, 0.0f), glm::vec3(0.0f, -1.0f, 0.0f)),
        glm::lookAt(glm::vec3(0.0f), glm::vec3(0.0f, 1.0f, 0.0f), glm::vec3(0.0f, 0.0f, 1.0f)),
        glm::lookAt(glm::vec3(0.0f), glm::vec3(0.0f, -1.0f, 0.0f), glm::vec3(0.0f, 0.0f, -1.0f)),
        glm::lookAt(glm::vec3(0.0f), glm::vec3(0.0f, 0.0f, 1.0f), glm::vec3(0.0f, -1.0f, 0.0f)),
        glm::lookAt(glm::vec3(0.0f), glm::vec3(0.0f, 0.0f, -1.0f), glm::vec3(0.0f, -1.0f, 0.0f))};

    equirectShader.use();
    equirectShader.setInt("equirectangularMap", 0);
    equirectShader.setMat4("projection", captureProjection);

    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, hdrTexture);

    glViewport(0, 0, 512, 512);
    glBindFramebuffer(GL_FRAMEBUFFER, captureFBO);

    for (unsigned int i = 0; i < 6; i++)
    {
        equirectShader.setMat4("view", captureViews[i]);
        glFramebufferTexture2D(GL_FRAMEBUFFER,
                               GL_COLOR_ATTACHMENT0,
                               GL_TEXTURE_CUBE_MAP_POSITIVE_X + i,
                               cubemapTexture,
                               0);
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
        cubeMesh.draw();
    }

    glBindTexture(GL_TEXTURE_CUBE_MAP, cubemapTexture);
    glGenerateMipmap(GL_TEXTURE_CUBE_MAP);
    glBindTexture(GL_TEXTURE_CUBE_MAP, 0);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
}

void Skybox::load(const std::filesystem::path &engineRoot, const std::filesystem::path &hdrPath)
{
    if (isLoaded)
    {
        Log::Print("SKYBOX ALREADY LOADED", "Skybox", LogType::LOG_WARNING);
        return;
    }

    glEnable(GL_TEXTURE_CUBE_MAP_SEAMLESS);

    std::vector<float> verts(cubeVertices, cubeVertices + sizeof(cubeVertices) / sizeof(float));
    std::vector<unsigned int> indices;
    indices.reserve(36);
    for (unsigned int i = 0; i < 36; i++)
        indices.push_back(i);

    std::vector<Mesh::vertexAttribute> attrs = {{0, 3, 0}};
    cubeMesh.setup(verts, indices, attrs, 3 * sizeof(float));

    engineResourceRoot = engineRoot;

    equirectShader.load(Utils::pathToUtf8(engineResourceRoot / "shaders/equirect.vertex"),
                        Utils::pathToUtf8(engineResourceRoot / "shaders/equirect.fragment"));
    skyboxShader.load(Utils::pathToUtf8(engineResourceRoot / "shaders/skybox.vertex"),
                      Utils::pathToUtf8(engineResourceRoot / "shaders/skybox.fragment"));
    irradianceShader.load(Utils::pathToUtf8(engineResourceRoot / "shaders/irradiance.vertex"),
                          Utils::pathToUtf8(engineResourceRoot / "shaders/irradiance.fragment"));
    prefilterShader.load(Utils::pathToUtf8(engineResourceRoot / "shaders/prefilter.vertex"),
                         Utils::pathToUtf8(engineResourceRoot / "shaders/prefilter.fragment"));

    glGenFramebuffers(1, &captureFBO);
    glGenRenderbuffers(1, &captureRBO);

    isLoaded = true;
    (void)reloadHDR(hdrPath);
}

bool Skybox::reloadHDR(const std::filesystem::path &hdrPath)
{
    if (!isLoaded)
    {
        return false;
    }

    const std::string utf8Path = Utils::pathToUtf8(hdrPath);
    if (utf8Path.empty() || !loadHDR(utf8Path))
    {
        return false;
    }

    GLint prevViewport[4] = {0, 0, 0, 0};
    GLint prevFbo = 0;
    glGetIntegerv(GL_VIEWPORT, prevViewport);
    glGetIntegerv(GL_FRAMEBUFFER_BINDING, &prevFbo);
    const GLboolean cullWasEnabled = glIsEnabled(GL_CULL_FACE);

    glDisable(GL_CULL_FACE);
    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_LESS);
    glDepthMask(GL_TRUE);

    convertToCubemap();
    generateIrradianceMap();
    generatePrefilterMap();

    glBindFramebuffer(GL_FRAMEBUFFER, static_cast<GLuint>(prevFbo));
    glViewport(prevViewport[0], prevViewport[1], prevViewport[2], prevViewport[3]);
    if (cullWasEnabled)
    {
        glEnable(GL_CULL_FACE);
    }

    activeHdrPath = hdrPath;
    ++reloadCount;
    return true;
}

void Skybox::generateIrradianceMap()
{
    if (irradianceMap != 0)
    {
        glDeleteTextures(1, &irradianceMap);
        irradianceMap = 0;
    }

    glGenTextures(1, &irradianceMap);
    glBindTexture(GL_TEXTURE_CUBE_MAP, irradianceMap);
    for (unsigned int i = 0; i < 6; i++)
    {
        glTexImage2D(GL_TEXTURE_CUBE_MAP_POSITIVE_X + i, 0, GL_RGB16F, 32, 32, 0, GL_RGB, GL_FLOAT, nullptr);
    }
    glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_WRAP_R, GL_CLAMP_TO_EDGE);

    glBindFramebuffer(GL_FRAMEBUFFER, captureFBO);
    glBindRenderbuffer(GL_RENDERBUFFER, captureRBO);
    glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH_COMPONENT24, 32, 32);

    const glm::mat4 captureProjection = glm::perspective(glm::radians(90.0f), 1.0f, 0.1f, 10.0f);
    const glm::mat4 captureViews[] = {
        glm::lookAt(glm::vec3(0.0f), glm::vec3(1.0f, 0.0f, 0.0f), glm::vec3(0.0f, -1.0f, 0.0f)),
        glm::lookAt(glm::vec3(0.0f), glm::vec3(-1.0f, 0.0f, 0.0f), glm::vec3(0.0f, -1.0f, 0.0f)),
        glm::lookAt(glm::vec3(0.0f), glm::vec3(0.0f, 1.0f, 0.0f), glm::vec3(0.0f, 0.0f, 1.0f)),
        glm::lookAt(glm::vec3(0.0f), glm::vec3(0.0f, -1.0f, 0.0f), glm::vec3(0.0f, 0.0f, -1.0f)),
        glm::lookAt(glm::vec3(0.0f), glm::vec3(0.0f, 0.0f, 1.0f), glm::vec3(0.0f, -1.0f, 0.0f)),
        glm::lookAt(glm::vec3(0.0f), glm::vec3(0.0f, 0.0f, -1.0f), glm::vec3(0.0f, -1.0f, 0.0f))};

    irradianceShader.use();
    irradianceShader.setInt("environmentMap", 0);
    irradianceShader.setMat4("projection", captureProjection);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_CUBE_MAP, cubemapTexture);
    glViewport(0, 0, 32, 32);
    glBindFramebuffer(GL_FRAMEBUFFER, captureFBO);
    for (unsigned int i = 0; i < 6; i++)
    {
        irradianceShader.setMat4("view", captureViews[i]);
        glFramebufferTexture2D(GL_FRAMEBUFFER,
                               GL_COLOR_ATTACHMENT0,
                               GL_TEXTURE_CUBE_MAP_POSITIVE_X + i,
                               irradianceMap,
                               0);
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
        cubeMesh.draw();
    }

    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    Log::Print("Irradiance map generated", "Skybox", LogType::LOG_SUCCESS);
}

void Skybox::renderCube()
{
    if (cubeVAO == 0)
    {
        float vertices[] = {// back face
                            -1.0f,
                            -1.0f,
                            -1.0f,
                            1.0f,
                            -1.0f,
                            -1.0f,
                            1.0f,
                            1.0f,
                            -1.0f,
                            1.0f,
                            1.0f,
                            -1.0f,
                            -1.0f,
                            1.0f,
                            -1.0f,
                            -1.0f,
                            -1.0f,
                            -1.0f,
                            // front face
                            -1.0f,
                            -1.0f,
                            1.0f,
                            1.0f,
                            -1.0f,
                            1.0f,
                            1.0f,
                            1.0f,
                            1.0f,
                            1.0f,
                            1.0f,
                            1.0f,
                            -1.0f,
                            1.0f,
                            1.0f,
                            -1.0f,
                            -1.0f,
                            1.0f,
                            // left face
                            -1.0f,
                            1.0f,
                            1.0f,
                            -1.0f,
                            1.0f,
                            -1.0f,
                            -1.0f,
                            -1.0f,
                            -1.0f,
                            -1.0f,
                            -1.0f,
                            -1.0f,
                            -1.0f,
                            -1.0f,
                            1.0f,
                            -1.0f,
                            1.0f,
                            1.0f,
                            // right face
                            1.0f,
                            1.0f,
                            1.0f,
                            1.0f,
                            -1.0f,
                            -1.0f,
                            1.0f,
                            1.0f,
                            -1.0f,
                            1.0f,
                            -1.0f,
                            -1.0f,
                            1.0f,
                            -1.0f,
                            1.0f,
                            1.0f,
                            1.0f,
                            1.0f,
                            // bottom face
                            -1.0f,
                            -1.0f,
                            -1.0f,
                            1.0f,
                            -1.0f,
                            -1.0f,
                            1.0f,
                            -1.0f,
                            1.0f,
                            1.0f,
                            -1.0f,
                            1.0f,
                            -1.0f,
                            -1.0f,
                            1.0f,
                            -1.0f,
                            -1.0f,
                            -1.0f,
                            // top face
                            -1.0f,
                            1.0f,
                            -1.0f,
                            1.0f,
                            1.0f,
                            1.0f,
                            1.0f,
                            1.0f,
                            -1.0f,
                            1.0f,
                            1.0f,
                            1.0f,
                            -1.0f,
                            1.0f,
                            -1.0f,
                            -1.0f,
                            1.0f,
                            1.0f};
        glGenVertexArrays(1, &cubeVAO);
        glGenBuffers(1, &cubeVBO);
        glBindVertexArray(cubeVAO);
        glBindBuffer(GL_ARRAY_BUFFER, cubeVBO);
        glBufferData(GL_ARRAY_BUFFER, sizeof(vertices), vertices, GL_STATIC_DRAW);
        glEnableVertexAttribArray(0);
        glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 3 * sizeof(float), (void *)0);
        glBindVertexArray(0);
    }

    glBindVertexArray(cubeVAO);
    glDrawArrays(GL_TRIANGLES, 0, 36);
    glBindVertexArray(0);
}

void Skybox::generatePrefilterMap()
{
    glm::mat4 captureProjection = glm::perspective(glm::radians(90.0f), 1.0f, 0.1f, 10.0f);
    glm::mat4 captureViews[] = {
        glm::lookAt(glm::vec3(0.0f, 0.0f, 0.0f), glm::vec3(1.0f, 0.0f, 0.0f), glm::vec3(0.0f, -1.0f, 0.0f)),
        glm::lookAt(glm::vec3(0.0f, 0.0f, 0.0f), glm::vec3(-1.0f, 0.0f, 0.0f), glm::vec3(0.0f, -1.0f, 0.0f)),
        glm::lookAt(glm::vec3(0.0f, 0.0f, 0.0f), glm::vec3(0.0f, 1.0f, 0.0f), glm::vec3(0.0f, 0.0f, 1.0f)),
        glm::lookAt(glm::vec3(0.0f, 0.0f, 0.0f), glm::vec3(0.0f, -1.0f, 0.0f), glm::vec3(0.0f, 0.0f, -1.0f)),
        glm::lookAt(glm::vec3(0.0f, 0.0f, 0.0f), glm::vec3(0.0f, 0.0f, 1.0f), glm::vec3(0.0f, -1.0f, 0.0f)),
        glm::lookAt(glm::vec3(0.0f, 0.0f, 0.0f), glm::vec3(0.0f, 0.0f, -1.0f), glm::vec3(0.0f, -1.0f, 0.0f))};

    if (prefilterMap != 0)
    {
        glDeleteTextures(1, &prefilterMap);
        prefilterMap = 0;
    }

    glGenTextures(1, &prefilterMap);
    glBindTexture(GL_TEXTURE_CUBE_MAP, prefilterMap);
    for (unsigned int i = 0; i < 6; ++i)
    {
        // 128x128 is the perfect balance of quality and memory for specular IBL
        glTexImage2D(GL_TEXTURE_CUBE_MAP_POSITIVE_X + i, 0, GL_RGB16F, 128, 128, 0, GL_RGB, GL_FLOAT, nullptr);
    }
    glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_WRAP_R, GL_CLAMP_TO_EDGE);

    // CRITICAL: We need Mipmaps for roughness levels!
    glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glGenerateMipmap(GL_TEXTURE_CUBE_MAP);

    prefilterShader.use();
    prefilterShader.setInt("environmentMap", 0);
    prefilterShader.setMat4("projection", captureProjection); // Reuse your existing captureProjection

    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_CUBE_MAP,
                  cubemapTexture); // Reuse your existing HDR cubemap

    glBindFramebuffer(GL_FRAMEBUFFER, captureFBO); // Reuse your existing FBO

    unsigned int maxMipLevels = 5;
    for (unsigned int mip = 0; mip < maxMipLevels; ++mip)
    {
        // Shrink the viewport for each mip level
        unsigned int mipWidth = static_cast<unsigned int>(128 * std::pow(0.5f, mip));
        unsigned int mipHeight = static_cast<unsigned int>(128 * std::pow(0.5f, mip));
        glBindRenderbuffer(GL_RENDERBUFFER, captureRBO);
        glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH_COMPONENT24, mipWidth, mipHeight);
        glViewport(0, 0, mipWidth, mipHeight);

        float roughness = (float)mip / (float)(maxMipLevels - 1);
        prefilterShader.setFloat("roughness", roughness);

        for (unsigned int i = 0; i < 6; ++i)
        {
            prefilterShader.setMat4("view",
                                    captureViews[i]); // Reuse your existing 6 views
            glFramebufferTexture2D(GL_FRAMEBUFFER,
                                   GL_COLOR_ATTACHMENT0,
                                   GL_TEXTURE_CUBE_MAP_POSITIVE_X + i,
                                   prefilterMap,
                                   mip);
            glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

            renderCube(); // Call your existing cube drawing function
        }
    }
       glBindFramebuffer(GL_FRAMEBUFFER, 0);
    Log::Print("Pre-filtered Environment Map generated", "Skybox", LogType::LOG_SUCCESS);
}

void Skybox::draw([[maybe_unused]] const glm::mat4 &view,
                  [[maybe_unused]] const glm::mat4 &projection,
                  float rotationRadians,
                  float energy)
{
    if (!isLoaded || cubemapTexture == 0)
    {
        return;
    }

    glDepthFunc(GL_LEQUAL);
    glDepthMask(GL_FALSE);
    glDisable(GL_CULL_FACE);

    skyboxShader.use();
    skyboxShader.setInt("environmentMap", 0);
    skyboxShader.setFloat("uSkyRotation", rotationRadians);
    skyboxShader.setFloat("uSkyEnergy", energy);

    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_CUBE_MAP, cubemapTexture);

    cubeMesh.draw();

    glBindTexture(GL_TEXTURE_CUBE_MAP, 0);
    glEnable(GL_CULL_FACE);
    glDepthMask(GL_TRUE);
    glDepthFunc(GL_LESS);
}

void Skybox::destroy()
{
    if (!isLoaded)
        return;
    glDeleteTextures(1, &hdrTexture);
    glDeleteTextures(1, &cubemapTexture);
    glDeleteTextures(1, &irradianceMap);
    glDeleteTextures(1, &prefilterMap);
    glDeleteFramebuffers(1, &captureFBO);
    glDeleteRenderbuffers(1, &captureRBO);
    glDeleteVertexArrays(1, &cubeVAO);
    glDeleteBuffers(1, &cubeVBO);
    cubeMesh.destroy();
    equirectShader.destroy();
    skyboxShader.destroy();
    irradianceShader.destroy();
    prefilterShader.destroy();
    hdrTexture = 0;
    cubemapTexture = 0;
    irradianceMap = 0;
    prefilterMap = 0;
    captureFBO = 0;
    captureRBO = 0;
    cubeVAO = 0;
    cubeVBO = 0;
    activeHdrPath.clear();
    reloadCount = 0;
    isLoaded = false;
}

} // namespace Cthulhu::Rendering
