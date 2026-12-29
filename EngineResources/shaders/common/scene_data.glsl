// Scene Data has to match include\rendering\sceneUniforms.hpp or you will be staring into the abyss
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
    vec4 ambientColorEnergy; // rgb = ambientColor, w = ambientEnergy
    vec4 envSkyParams;       // x = skyRotationRadians, y = ambientSkyMix, z = ambientSource, w = backgroundEnergy
    mat4 cascadeMatrices[4];
    vec4 cascadeSplits;
    vec4 cascadeTexelSizes;
    vec4 shadowParams;
    mat4 spotShadowMatrices[8];
    vec4 fogParams;
};
