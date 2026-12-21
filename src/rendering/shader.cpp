#include <filesystem>
#include <gtc/type_ptr.hpp>

#include "fileReader.hpp"
#include "log_utils.hpp"
#include "shader.hpp"

using KalaHeaders::KalaLog::Log;
using KalaHeaders::KalaLog::LogType;
namespace
{
std::string preprocessGlslIncludes(const std::string &source, const std::filesystem::path &baseDir, std::string_view definesPrefix, int depth = 0)
{
    if (depth > 8)
    {
        return source;
    }

    std::istringstream stream(source);
    std::ostringstream out;
    std::string line;
    bool definesInjected = definesPrefix.empty();

    while (std::getline(stream, line))
    {
        if (!line.empty() && line.back() == '\r')
        {
            line.pop_back();
        }

        const std::size_t firstNonWs = line.find_first_not_of(" \t");
        if (firstNonWs != std::string::npos && line.compare(firstNonWs, 8, "#include") == 0)
        {
            const std::size_t q1 = line.find_first_of("\"<", firstNonWs + 8);
            const std::size_t q2 = (q1 != std::string::npos) ? line.find_first_of("\">", q1 + 1) : std::string::npos;
            if (q1 != std::string::npos && q2 != std::string::npos && q2 > q1 + 1)
            {
                const std::string incName = line.substr(q1 + 1, q2 - q1 - 1);
                const std::filesystem::path incPath = (baseDir / incName).lexically_normal();
                const std::string incSource = Cthulhu::Utils::FileReader::readFile(incPath.string());
                if (!incSource.empty())
                {
                    out << preprocessGlslIncludes(incSource, incPath.parent_path(), {}, depth + 1) << '\n';
                    continue;
                }
            }
        }

        out << line << '\n';

        if (!definesInjected && firstNonWs != std::string::npos && line.compare(firstNonWs, 8, "#version") == 0)
        {
            out << definesPrefix << '\n';
            definesInjected = true;
        }
    }

    return out.str();
}
} // namespace

namespace Cthulhu::Rendering
{
bool Shader::load(const std::string &vertexPath, const std::string &fragmentPath)
{
    if (isLoaded)
    {
        Log::Print("SHADER IS ALREADY LOADED, DESTROY BEFORE RELOADING: " + vertexPath + " | " + fragmentPath,
                   "Shader",
                   LogType::LOG_WARNING);
        return false;
    }

    uniformCache.clear();
    std::string vertexShaderSource = Utils::FileReader::readFile(vertexPath);
    std::string fragmentShaderSource = Utils::FileReader::readFile(fragmentPath);

    if (vertexShaderSource.empty() || fragmentShaderSource.empty())
    {
        Log::Print("SHADER SOURCE FILE IS EMPTY OR MISSING: " + vertexPath + " | " + fragmentPath,
                   "Shader",
                   LogType::LOG_ERROR);
        return false;
    }

    unsigned int vertexShader;
    unsigned int fragmentShader;
    const char *rawVertex = vertexShaderSource.c_str();
    const char *rawFragment = fragmentShaderSource.c_str();

    // Vertex Shader
    vertexShader = glCreateShader(GL_VERTEX_SHADER);
    glShaderSource(vertexShader, 1, &rawVertex, NULL);
    glCompileShader(vertexShader);

    // Fragment Shader
    fragmentShader = glCreateShader(GL_FRAGMENT_SHADER);
    glShaderSource(fragmentShader, 1, &rawFragment, NULL);
    glCompileShader(fragmentShader);

    GLint success;
    GLchar infoLog[512];

    glGetShaderiv(vertexShader, GL_COMPILE_STATUS, &success);
    if (!success)
    {
        Log::Print("VERTEX SHADER COMPILE FAILED: " + vertexPath, "Shader", LogType::LOG_ERROR);
        glGetShaderInfoLog(vertexShader, 512, NULL, infoLog);
        printf("%s\n", infoLog);

        glDeleteShader(vertexShader);
        glDeleteShader(fragmentShader);
        return false;
    }
    else
    {
        Log::Print("VERTEX SHADER COMPILE SUCCESS: " + vertexPath, "Shader", LogType::LOG_SUCCESS);
    }

    glGetShaderiv(fragmentShader, GL_COMPILE_STATUS, &success);
    if (!success)
    {
        Log::Print("FRAGMENT SHADER COMPILE FAILED: " + fragmentPath, "Shader", LogType::LOG_ERROR);
        glGetShaderInfoLog(fragmentShader, 512, NULL, infoLog);
        printf("%s\n", infoLog);

        glDeleteShader(vertexShader);
        glDeleteShader(fragmentShader);
        return false;
    }
    else
    {
        Log::Print("FRAGMENT SHADER COMPILE SUCCESS: " + fragmentPath, "Shader", LogType::LOG_SUCCESS);
    }

    // Program Linking
    shaderProgram = glCreateProgram();
    glAttachShader(shaderProgram, vertexShader);
    glAttachShader(shaderProgram, fragmentShader);
    glLinkProgram(shaderProgram);

    glGetProgramiv(shaderProgram, GL_LINK_STATUS, &success);
    if (!success)
    {
        Log::Print("SHADER PROGRAM LINKING FAILED: " + vertexPath + " | " + fragmentPath,
                   "ShaderProgram",
                   LogType::LOG_ERROR);
        glGetProgramInfoLog(shaderProgram, 512, NULL, infoLog);
        printf("%s\n", infoLog);

        glDeleteShader(vertexShader);
        glDeleteShader(fragmentShader);

        glDeleteProgram(shaderProgram);
        shaderProgram = 0;

        return false;
    }
    else
    {
        Log::Print("SHADER PROGRAM LINKING SUCCESS ID: " + std::to_string(shaderProgram) + " (" + vertexPath + ")",
                   "ShaderProgram",
                   LogType::LOG_SUCCESS);
    }

    glDeleteShader(vertexShader);
    glDeleteShader(fragmentShader);

    isLoaded = true;
    return true;
}

bool Shader::loadCompute(const std::string &computePath, std::string_view definesPrefix)
{
    if (isLoaded)
    {
        Log::Print("SHADER IS ALREADY LOADED, DESTROY BEFORE RELOADING: " + computePath,
                   "Shader",
                   LogType::LOG_WARNING);
        return false;
    }

    uniformCache.clear();
    
    const std::string rawSource = Utils::FileReader::readFile(computePath);
    if (rawSource.empty())
    {
        Log::Print("COMPUTE SHADER SOURCE FILE IS EMPTY OR MISSING: " + computePath, "Shader", LogType::LOG_ERROR);
        return false;
    }

    const std::filesystem::path shaderDir = std::filesystem::path(computePath).parent_path();
    const std::string computeSource = preprocessGlslIncludes(rawSource, shaderDir, definesPrefix);
    const char *rawCompute = computeSource.c_str();

    const GLuint computeShader = glCreateShader(GL_COMPUTE_SHADER);
    glShaderSource(computeShader, 1, &rawCompute, nullptr);
    glCompileShader(computeShader);

    GLint success = 0;
    GLchar infoLog[512]{};
    glGetShaderiv(computeShader, GL_COMPILE_STATUS, &success);
    if (!success)
    {
        Log::Print("COMPUTE SHADER COMPILE FAILED: " + computePath, "Shader", LogType::LOG_ERROR);
        glGetShaderInfoLog(computeShader, 512, nullptr, infoLog);
        printf("%s\n", infoLog);
        glDeleteShader(computeShader);
        return false;
    }
    Log::Print("COMPUTE SHADER COMPILE SUCCESS: " + computePath, "Shader", LogType::LOG_SUCCESS);

    shaderProgram = glCreateProgram();
    glAttachShader(shaderProgram, computeShader);
    glLinkProgram(shaderProgram);

    glGetProgramiv(shaderProgram, GL_LINK_STATUS, &success);
    if (!success)
    {
        Log::Print("COMPUTE SHADER LINKING FAILED: " + computePath, "ShaderProgram", LogType::LOG_ERROR);
        glGetProgramInfoLog(shaderProgram, 512, nullptr, infoLog);
        printf("%s\n", infoLog);
        glDeleteShader(computeShader);
        glDeleteProgram(shaderProgram);
        shaderProgram = 0;
        return false;
    }

    Log::Print("COMPUTE SHADER LINKING SUCCESS ID: " + std::to_string(shaderProgram) + " (" + computePath + ")",
               "ShaderProgram",
               LogType::LOG_SUCCESS);

    glDeleteShader(computeShader);
    isLoaded = true;
    return true;
}

void Shader::dispatch(GLuint groupsX, GLuint groupsY, GLuint groupsZ) const
{
    if (!isLoaded || shaderProgram == 0)
        return;

    glDispatchCompute(groupsX, groupsY, groupsZ);
}

void Shader::use()
{
    glUseProgram(shaderProgram);
}

GLint Shader::getUniformLocation(std::string_view name)
{
    auto it = uniformCache.find(name);
    if (it != uniformCache.end())
        return it->second;

    std::string key(name);
    GLint loc = glGetUniformLocation(shaderProgram, key.c_str());
    uniformCache.emplace(std::move(key), loc);
    return loc;
}

void Shader::setInt(std::string_view name, int value)
{
    glUniform1i(getUniformLocation(name), value);
}

void Shader::setMat4(std::string_view name, const glm::mat4 &matrix)
{
    glUniformMatrix4fv(getUniformLocation(name), 1, GL_FALSE, glm::value_ptr(matrix));
}

void Shader::setVec2(std::string_view name, const glm::vec2 &value)
{
    glUniform2fv(getUniformLocation(name), 1, glm::value_ptr(value));
}

void Shader::setVec3(std::string_view name, const glm::vec3 &value)
{
    glUniform3fv(getUniformLocation(name), 1, glm::value_ptr(value));
}

void Shader::setVec4(std::string_view name, const glm::vec4 &value)
{
    glUniform4fv(getUniformLocation(name), 1, glm::value_ptr(value));
}

void Shader::setFloat(std::string_view name, float value)
{
    glUniform1f(getUniformLocation(name), value);
}

void Shader::destroy()
{
    if (!isLoaded)
        return;
    glDeleteProgram(shaderProgram);
    shaderProgram = 0;
    isLoaded = false;
    uniformCache.clear();
}

unsigned int Shader::getId() const
{
    return shaderProgram;
}
} // namespace Cthulhu::Rendering
