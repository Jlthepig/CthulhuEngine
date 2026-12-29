#pragma once

#include <functional>
#include <string>
#include <string_view>
#include <unordered_map>

#include <mat4x4.hpp>
#include <vec2.hpp>
#include <vec3.hpp>
#include <vec4.hpp>

#include <glad.h>

namespace Cthulhu::Rendering
{

class Shader
{
  public:
    Shader() = default;
    ~Shader() { destroy(); }
    Shader(const Shader &) = delete;
    Shader &operator=(const Shader &) = delete;

    bool load(const std::string &shaderPath, std::string_view definesPrefix = {});
    bool loadSeparate(const std::string &vertexPath, const std::string &fragmentPath, std::string_view definesPrefix = {});
    bool loadCompute(const std::string &computePath, std::string_view definesPrefix = {});
    void use();
    void dispatch(GLuint groupsX, GLuint groupsY = 1, GLuint groupsZ = 1) const;
    void setInt(std::string_view name, int value);
    void setMat4(std::string_view name, const glm::mat4 &matrix);
    void setVec2(std::string_view name, const glm::vec2 &value);
    void setVec3(std::string_view name, const glm::vec3 &value);
    void setVec4(std::string_view name, const glm::vec4 &value);
    void setFloat(std::string_view name, float value);
    void destroy();
    unsigned int getId() const;

  private:
    struct TransparentStringHash
    {
        using is_transparent = void;

        std::size_t operator()(std::string_view sv) const noexcept
        {
            return std::hash<std::string_view>{}(sv);
        }
        std::size_t operator()(const std::string &s) const noexcept
        {
            return std::hash<std::string_view>{}(s);
        }
    };

    unsigned int shaderProgram = 0;
    bool isLoaded = false;
    std::unordered_map<std::string, GLint, TransparentStringHash, std::equal_to<>> uniformCache;
    GLint getUniformLocation(std::string_view name);
};
} // namespace Cthulhu::Rendering