#version 430 core

#ifdef STAGE_VERTEX
layout (location = 0) in vec3 aPos;

out vec3 localPos;
out vec3 worldDir;

// Pull camera matrices directly from the global Scene UBO
layout(std140, binding = 0) uniform SceneData {
    mat4 view;
    mat4 projection;
    vec3 viewPos;
    vec3 lightDir;
    float lightIntensity;
    float fogDensity;
    float fogHeightFalloff;
    int pointLightCount;
    vec3 lightColor;
    vec3 fogColor;
    int pointShadowCount;
    float pointShadowFarPlane;
    int spotLightCount;
    int tileCountX;
    int tileCountY;
    int tiledCullingEnabled;
    int screenWidth;
    int screenHeight;
    int areaLightCount;
    vec4 ambientColorEnergy;
    vec4 envSkyParams;
    mat4 cascadeMatrices[4];
    vec4 cascadeSplits;
    vec4 cascadeTexelSizes;
    vec4 shadowParams;
    mat4 spotShadowMatrices[8];
    vec4 fogParams;
};

uniform float uSkyRotation;

vec3 rotateY(float angle, vec3 v)
{
    float c = cos(angle);
    float s = sin(angle);
    return vec3(c * v.x + s * v.z, v.y, -s * v.x + c * v.z);
}

void main()
{
    localPos = rotateY(-uSkyRotation, aPos);
    worldDir = aPos;
    // Remove translation from view matrix so skybox follows camera
    vec4 clipPos = projection * mat4(mat3(view)) * vec4(aPos, 1.0);
    // Force depth to 1.0 so skybox is always behind everything
    gl_Position = clipPos.xyww;
}
#endif

#ifdef STAGE_FRAGMENT
out vec4 FragColor;

in vec3 localPos;
in vec3 worldDir;

layout(std140, binding = 0) uniform SceneData {
    mat4 view;
    mat4 projection;
    vec3 viewPos;
    vec3 lightDir;
    float lightIntensity;
    float fogDensity;
    float fogHeightFalloff;
    int pointLightCount;
    vec3 lightColor;
    vec3 fogColor;
    int pointShadowCount;
    float pointShadowFarPlane;
    int spotLightCount;
    int tileCountX;
    int tileCountY;
    int tiledCullingEnabled;
    int screenWidth;
    int screenHeight;
    int areaLightCount;
    vec4 ambientColorEnergy;
    vec4 envSkyParams;
    mat4 cascadeMatrices[4];
    vec4 cascadeSplits;
    vec4 cascadeTexelSizes;
    vec4 shadowParams;
    mat4 spotShadowMatrices[8];
    vec4 fogParams;          // x = fogStart, y = fogHeight, z = fogSunScatter, w = fogSkyAffect
};

uniform samplerCube environmentMap;
uniform float uSkyEnergy;

void main()
{
    vec3 color = texture(environmentMap, localPos).rgb * max(uSkyEnergy, 0.0);

    float skyAffect = clamp(fogParams.w, 0.0, 1.0);
    if (fogDensity > 0.0 && skyAffect > 0.0)
    {
        vec3 dir = normalize(worldDir);
        float elevation = max(dir.y, 0.0);
        // Stronger density / shallower height falloff pushes horizon fog higher into the sky
        float horizonTightness = mix(3.5, 14.0, clamp(fogHeightFalloff * 0.5, 0.0, 1.0));
        float densityWeight = 1.0 - exp(-fogDensity * 25.0);
        float horizonFactor = exp(-elevation * horizonTightness) * densityWeight * skyAffect;

        vec3 finalFogColor = fogColor;
        float sunScatter = clamp(fogParams.z, 0.0, 1.0);
        if (sunScatter > 0.0 && lightIntensity > 0.0)
        {
            vec3 sunDir = normalize(-lightDir);
            float sunDot = max(dot(dir, sunDir), 0.0);
            float scatterAmt = pow(sunDot, 8.0) * sunScatter;
            finalFogColor = mix(fogColor, lightColor * min(lightIntensity, 4.0), clamp(scatterAmt, 0.0, 1.0));
        }

        color = mix(color, finalFogColor, clamp(horizonFactor, 0.0, 1.0));
    }

    FragColor = vec4(color, 1.0);
}
#endif
