#pragma once

#include <glm.hpp>

namespace Cthulhu::Rendering
{
struct DirectionalLight
{
    glm::vec3 direction = glm::vec3(-0.2f, -1.0f, -0.3f);
    glm::vec3 color = glm::vec3(1.0f);
    float intensity = 1.0f;
    bool castShadows = true;
};

struct PointLight
{
    glm::vec3 position = glm::vec3(3.0f, 2.0f, 3.0f);
    glm::vec3 color = glm::vec3(1.0f, 0.5f, 0.5f);
    float intensity = 4.0f;
    float radius = 10.0f;

    // Attenuation factors
    float constant = 1.0f;
    float linear = 0.09f;
    float quadratic = 0.032f;
    bool castShadows = false;
};

struct SpotLight
{
    glm::vec3 position = glm::vec3(0.0f, 3.0f, 0.0f);
    glm::vec3 direction = glm::vec3(0.0f, -1.0f, 0.0f);
    glm::vec3 color = glm::vec3(1.0f);
    float intensity = 8.0f;
    float range = 12.0f;
    float innerConeDegrees = 20.0f;
    float outerConeDegrees = 35.0f;
    bool castShadows = false;
};

struct AreaLight
{
    glm::vec3 position = glm::vec3(0.0f, 3.0f, 0.0f);
    glm::vec3 right = glm::vec3(1.0f, 0.0f, 0.0f);
    glm::vec3 up = glm::vec3(0.0f, 0.0f, 1.0f);
    glm::vec3 color = glm::vec3(1.0f);
    float intensity = 6.0f;
    float width = 2.0f;
    float height = 1.0f;
    float range = 12.0f;
    bool twoSided = false;
};
} // namespace Cthulhu::Rendering
