#pragma once

#include <string>
#include <unordered_map>

#include <mat4x4.hpp>
#include <vec3.hpp>

#include <glad.h>

namespace Cthulhu::Rendering
{

class Shader
{
  public:
    bool load(const std::string &vertexPath, const std::string &fragmentPath);
    bool loadCompute(const std::string &computePath);
    void use();
    void dispatch(GLuint groupsX, GLuint groupsY = 1, GLuint groupsZ = 1) const;
    void setInt(const std::string &name, int value);
    void setMat4(const std::string &name, const glm::mat4 &matrix);
    void setVec3(const std::string &name, const glm::vec3 &value);
    void setVec4(const std::string &name, const glm::vec4 &value);
    void setFloat(const std::string &name, float value);
    void destroy();
    unsigned int getId() const;

  private:
    unsigned int shaderProgram = 0;
    bool isLoaded = false;
    std::unordered_map<std::string, GLint> uniformCache;
    GLint getUniformLocation(const std::string &name);
};
} // namespace Cthulhu::Rendering
