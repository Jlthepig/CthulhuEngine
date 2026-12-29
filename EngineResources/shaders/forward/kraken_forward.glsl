#version 430 core

#include "../common/scene_data.glsl"

#ifdef STAGE_VERTEX
layout (location = 0) in vec3 aPos;
layout (location = 1) in vec3 aNormal;
layout (location = 2) in vec2 aTexCoord;
layout (location = 3) in vec4 aTangent;

invariant gl_Position;

out vec2 TexCoord;
out vec3 FragPos;
out mat3 TBN;



uniform mat4 model;
uniform mat4 uNormalMatrix;
uniform float uModelHandedness;

void main()
{
    gl_Position = projection * view * model * vec4(aPos, 1.0);
    TexCoord = aTexCoord;
    FragPos = vec3(model * vec4(aPos, 1.0));
    
    vec3 N = mat3(uNormalMatrix) * aNormal;
    N = dot(N, N) > 0.00000001 ? normalize(N) : vec3(0.0, 1.0, 0.0);

    vec3 T = mat3(model) * aTangent.xyz;
    T -= dot(T, N) * N;

    if (dot(T, T) < 0.00000001) {
        vec3 up = abs(N.y) < 0.999
            ? vec3(0.0, 1.0, 0.0)
            : vec3(1.0, 0.0, 0.0);
        T = normalize(cross(up, N));
    } else {
        T = normalize(T);
    }

    float tangentHandedness = aTangent.w < 0.0 ? -1.0 : 1.0;
    vec3 B = cross(N, T) * tangentHandedness * uModelHandedness;

    TBN = mat3(T, B, N);
}
#endif

#ifdef STAGE_FRAGMENT
out vec4 FragColor;

in vec2 TexCoord;
in vec3 FragPos;
in mat3 TBN;

const uint TILE_SIZE = 16u;
const uint MAX_LIGHTS_PER_TILE = 128u;

// Scene Data has to match include\rendering\sceneUniforms.hpp or you will be staring into the abyss

struct PointLight {
    vec4 position;        // xyz = world pos, w = bounding radius
    vec4 colorIntensity;  // rgb = color, w = intensity
    vec4 attenuation;     // constant, linear, quadratic, unused
};

struct SpotLight {
    vec4 positionRange;     // xyz = world pos, w = range
    vec4 directionInnerCos; // xyz = normalized direction, w = cos(innerAngle)
    vec4 colorIntensity;    // rgb = color, w = intensity
    vec4 outerCosShadowPad; // x = cos(outerAngle), y = shadowIndex, z = unused, w = unused
};

struct AreaLight {
    vec4 positionRange;  // xyz = world center, w = bounding sphere radius
    vec4 rightHalfWidth; // xyz = normalized right axis, w = halfWidth
    vec4 upHalfHeight;   // xyz = normalized up axis, w = halfHeight
    vec4 colorIntensity; // rgb = color, w = intensity
    vec4 flags;          // x = twoSided (0.0 or 1.0)
};

struct TileLightList {
    uint count;
    uint indices[MAX_LIGHTS_PER_TILE];
};



layout(std430, binding = 1) readonly buffer PointLightBuffer {
    PointLight pointLights[];
};

layout(std430, binding = 2) readonly buffer SpotLightBuffer {
    SpotLight spotLights[];
};

layout(std430, binding = 3) readonly buffer TilePointLightBuffer {
    TileLightList tilePointLights[];
};

layout(std430, binding = 4) readonly buffer TileSpotLightBuffer {
    TileLightList tileSpotLights[];
};

layout(std430, binding = 5) readonly buffer AreaLightBuffer {
    AreaLight areaLights[];
};

layout(std430, binding = 6) readonly buffer TileAreaLightBuffer {
    TileLightList tileAreaLights[];
};

// MATERIAL UNIFORMS
uniform sampler2D uTexture;
uniform sampler2D uMetallicRoughnessTexture;
uniform sampler2D uNormalMap;
uniform sampler2DArrayShadow uShadowMap;

uniform samplerCube uIrradianceMap;
uniform sampler2D uBRDFLUT;
uniform samplerCube uPrefilterMap;
uniform sampler2D uLTCMat;
uniform sampler2D uLTCMag;

uniform vec4 uBaseColorFactor;
uniform float uMetallicFactor;
uniform float uRoughnessFactor;
uniform float uNormalStrength;
uniform int uAlphaMode;
uniform float uAlphaCutoff;
uniform int uSkipAlphaMaskTest;
uniform int uUseTiledLighting;

uniform samplerCubeArray uPointShadowMaps;
uniform sampler2DArrayShadow uSpotShadowMaps;
uniform sampler2D uAOTexture;
uniform sampler2D uSSRTexture;
uniform sampler2D uEmissiveMap;
uniform vec2 uUvTiling;
uniform float uAoStrength;
uniform vec3 uEmissiveFactor;

const float PI = 3.14159265359;

// PBR and Shadow Helper Functions

float DistributionGGX(vec3 N, vec3 H, float roughness) {
    float a = roughness * roughness;
    float a2 = a * a;
    float NdotH = max(dot(N, H), 0.0);
    float NdotH2 = NdotH * NdotH;
    float denom = (NdotH2 * (a2 - 1.0) + 1.0);
    return a2 / (PI * denom * denom + 0.0000001);
}

float GeometrySchlickGGX(float NdotV, float roughness) {
    float r = (roughness + 1.0);
    float k = (r * r) / 8.0; 
    return NdotV / (NdotV * (1.0 - k) + k + 0.0000001);
}

float GeometrySmith(vec3 N, vec3 V, vec3 L, float roughness) {
    float NdotV = max(dot(N, V), 0.0);
    float NdotL = max(dot(N, L), 0.0);
    return GeometrySchlickGGX(NdotV, roughness) * GeometrySchlickGGX(NdotL, roughness);
}

vec3 fresnelSchlick(float cosTheta, vec3 F0) {
    return F0 + (1.0 - F0) * pow(clamp(1.0 - cosTheta, 0.0, 1.0), 5.0);
}

vec3 fresnelSchlickRoughness(float cosTheta, vec3 F0, float roughness) {
    return F0 + (max(vec3(1.0 - roughness), F0) - F0) * pow(clamp(1.0 - cosTheta, 0.0, 1.0), 5.0);
}

const vec2 POISSON_DISK[16] = vec2[16](
    vec2(-0.94201624, -0.39906216), vec2( 0.94558609, -0.76890725),
    vec2(-0.09418410, -0.92938870), vec2( 0.34495938,  0.29387760),
    vec2(-0.91588581,  0.45771432), vec2(-0.81544232, -0.87912464),
    vec2(-0.38277543,  0.27676845), vec2( 0.97484398,  0.75648379),
    vec2( 0.44323325, -0.97511554), vec2( 0.53742981, -0.47373420),
    vec2(-0.26496911, -0.41893023), vec2( 0.79197514,  0.19090188),
    vec2(-0.24188840,  0.99706507), vec2(-0.81409955,  0.91437590),
    vec2( 0.19984126,  0.78641367), vec2( 0.14383161, -0.14100790));

float interleavedGradientNoise(vec2 pixel) {
    vec3 magic = vec3(0.06711056, 0.00583715, 52.9829189);
    return fract(magic.z * fract(dot(pixel, magic.xy)));
}

float sampleCascadePCF(int layer, vec3 fragPos, vec3 Ng, vec3 L, float angle) {
    float NdotL = clamp(dot(Ng, L), 0.0, 1.0);
    float slopeScale = sqrt(max(1.0 - NdotL * NdotL, 0.0));
    float texelWorld = cascadeTexelSizes[layer];
    vec3 biasedPos = fragPos + Ng * (texelWorld * (1.25 + 2.25 * slopeScale));
    vec4 lsPos = cascadeMatrices[layer] * vec4(biasedPos, 1.0);
    vec3 proj = (lsPos.xyz / lsPos.w) * 0.5 + 0.5;
    if (proj.z > 1.0 || proj.z < 0.0 || proj.x < 0.0 || proj.x > 1.0 || proj.y < 0.0 || proj.y > 1.0) {
        return 0.0;
    }
    vec2 texelUV = 1.0 / vec2(textureSize(uShadowMap, 0).xy);
    vec2 radiusUV = texelUV * 1.75;
    float c = cos(angle);
    float s = sin(angle);
    mat2 rot = mat2(c, -s, s, c);
    float depthRef = proj.z - 0.0005;
    float lit = 0.0;
    for (int i = 0; i < 16; ++i) {
        vec2 offset = (rot * POISSON_DISK[i]) * radiusUV;
        lit += texture(uShadowMap, vec4(proj.xy + offset, float(layer), depthRef));
    }
    return 1.0 - (lit / 16.0);
}

float calculateCascadedShadow(vec3 fragPos, vec3 Ng, vec3 L) {
    if (shadowParams.y < 0.5) {
        return 0.0;
    }
    int cascadeCount = clamp(int(shadowParams.x + 0.5), 1, 4);
    float viewDepth = -(view * vec4(fragPos, 1.0)).z;
    float shadowFar = max(shadowParams.z, 1.0);
    if (viewDepth <= 0.0 || viewDepth >= shadowFar) {
        return 0.0;
    }
    int layer = cascadeCount - 1;
    for (int i = 0; i < cascadeCount; ++i) {
        if (viewDepth <= cascadeSplits[i]) {
            layer = i;
            break;
        }
    }
    float angle = interleavedGradientNoise(gl_FragCoord.xy) * 6.2831853;
    float shadow = sampleCascadePCF(layer, fragPos, Ng, L, angle);
    if (layer + 1 < cascadeCount) {
        float prevSplit = (layer == 0) ? 0.0 : cascadeSplits[layer - 1];
        float curSplit = cascadeSplits[layer];
        float blendBand = (curSplit - prevSplit) * 0.12;
        if (blendBand > 0.001 && viewDepth > curSplit - blendBand) {
            float t = clamp((viewDepth - (curSplit - blendBand)) / blendBand, 0.0, 1.0);
            float nextShadow = sampleCascadePCF(layer + 1, fragPos, Ng, L, angle);
            shadow = mix(shadow, nextShadow, t);
        }
    }
    float fadeStart = shadowFar * 0.9;
    if (viewDepth > fadeStart) {
        shadow *= 1.0 - clamp((viewDepth - fadeStart) / max(shadowFar - fadeStart, 0.001), 0.0, 1.0);
    }
    return shadow;
}

vec3 evaluateDirectPBR(vec3 N, vec3 V, vec3 L, vec3 albedo, float metallic, float roughness, vec3 F0, vec3 radiance) {
    vec3 H = normalize(V + L);
    float NDF = DistributionGGX(N, H, roughness);
    float G = GeometrySmith(N, V, L, roughness);
    vec3 F = fresnelSchlick(max(dot(H, V), 0.0), F0);
    vec3 numerator = NDF * G * F;
    float denominator = 4.0 * max(dot(N, V), 0.0) * max(dot(N, L), 0.0) + 0.0001;
    vec3 specular = numerator / denominator;
    vec3 kS = F;
    vec3 kD = (vec3(1.0) - kS) * (1.0 - metallic);
    float NdotL = max(dot(N, L), 0.0);
    return (kD * albedo / PI + specular) * radiance * NdotL;
}

float calculatePointShadow(int shadowSlot, vec3 fragPos, vec3 lightPos, float lightRadius, vec3 Ng) {
    if (shadowSlot < 0 || shadowSlot >= pointShadowCount) {
        return 0.0;
    }
    vec3 toLight = lightPos - fragPos;
    float dist = length(toLight);
    if (dist <= 0.0001 || dist >= lightRadius) {
        return 0.0;
    }
    vec3 L = toLight / dist;
    float NdotL = clamp(dot(Ng, L), 0.0, 1.0);
    float slopeScale = sqrt(max(1.0 - NdotL * NdotL, 0.0));
    float normalBias = 0.015 + 0.035 * slopeScale;
    vec3 biasedPos = fragPos + Ng * normalBias;
    vec3 fragToLight = biasedPos - lightPos;
    float currentDepth = length(fragToLight);
    float farPlane = max(lightRadius, 0.5);
    float viewDist = length(viewPos - fragPos);
    float diskRadius = (0.012 + (viewDist / max(farPlane, 1.0)) * 0.035);
    float bias = max(0.015 * (1.0 - NdotL), 0.005) + currentDepth * 0.004;

    // Build an orthonormal basis perpendicular to fragToLight and rotate an 8-tap Poisson disk
    vec3 dir = fragToLight / max(currentDepth, 0.0001);
    vec3 upVec = abs(dir.y) < 0.99 ? vec3(0.0, 1.0, 0.0) : vec3(1.0, 0.0, 0.0);
    vec3 tangent = normalize(cross(upVec, dir));
    vec3 bitangent = cross(dir, tangent);
    float angle = interleavedGradientNoise(gl_FragCoord.xy) * 6.2831853;
    float c = cos(angle);
    float s = sin(angle);
    mat2 rot = mat2(c, -s, s, c);

    float shadow = 0.0;
    for (int i = 0; i < 8; ++i) {
        vec2 o = (rot * POISSON_DISK[i * 2]) * diskRadius;
        vec3 sampleDir = fragToLight + tangent * o.x + bitangent * o.y;
        float closestDepth = texture(uPointShadowMaps, vec4(sampleDir, float(shadowSlot))).r * farPlane;
        if (currentDepth - bias > closestDepth) {
            shadow += 1.0;
        }
    }
    return shadow * 0.125;
}

float calculateSpotShadow(int shadowSlot, vec3 fragPos, vec3 Ng, vec3 L) {
    int spotShadowCount = int(shadowParams.w + 0.5);
    if (shadowSlot < 0 || shadowSlot >= spotShadowCount || shadowSlot >= 8) {
        return 0.0;
    }
    float NdotL = clamp(dot(Ng, L), 0.0, 1.0);
    float slopeScale = sqrt(max(1.0 - NdotL * NdotL, 0.0));
    vec3 biasedPos = fragPos + Ng * (0.012 + 0.03 * slopeScale);
    vec4 lsPos = spotShadowMatrices[shadowSlot] * vec4(biasedPos, 1.0);
    if (lsPos.w <= 0.0001) {
        return 0.0;
    }
    vec3 proj = (lsPos.xyz / lsPos.w) * 0.5 + 0.5;
    if (proj.z > 1.0 || proj.z < 0.0 || proj.x < 0.0 || proj.x > 1.0 || proj.y < 0.0 || proj.y > 1.0) {
        return 0.0;
    }
    vec2 texelUV = 1.0 / vec2(textureSize(uSpotShadowMaps, 0).xy);
    vec2 radiusUV = texelUV * 1.75;
    float angle = interleavedGradientNoise(gl_FragCoord.xy) * 6.2831853;
    float c = cos(angle);
    float s = sin(angle);
    mat2 rot = mat2(c, -s, s, c);
    float depthRef = proj.z - 0.0005;
    float lit = 0.0;
    for (int i = 0; i < 16; ++i) {
        vec2 offset = (rot * POISSON_DISK[i]) * radiusUV;
        lit += texture(uSpotShadowMaps, vec4(proj.xy + offset, float(shadowSlot), depthRef));
    }
    return 1.0 - (lit / 16.0);
}

vec3 shadePointLight(uint idx, vec3 N, vec3 Ng, vec3 V, vec3 albedo, float metallic, float roughness, vec3 F0) {
    vec3 lightOffset = pointLights[idx].position.xyz - FragPos;
    float dist = length(lightOffset);
    float radius = max(pointLights[idx].position.w, 0.001);
    if (dist >= radius) {
        return vec3(0.0);
    }
    vec3 L = lightOffset / max(dist, 0.0001);
    if (dot(N, L) <= 0.0) {
        return vec3(0.0);
    }
    float dOverR = dist / radius;
    float window = clamp(1.0 - dOverR * dOverR * dOverR * dOverR, 0.0, 1.0);
    float attenuation = (window * window) /
                        (pointLights[idx].attenuation.x + pointLights[idx].attenuation.y * dist +
                         pointLights[idx].attenuation.z * (dist * dist));
    int shadowSlot = int(floor(pointLights[idx].attenuation.w + 0.5));
    float pshadow = calculatePointShadow(shadowSlot, FragPos, pointLights[idx].position.xyz, radius, Ng);
    vec3 radiance = pointLights[idx].colorIntensity.rgb * pointLights[idx].colorIntensity.w * attenuation * (1.0 - pshadow);
    return evaluateDirectPBR(N, V, L, albedo, metallic, roughness, F0, radiance);
}

vec3 shadeSpotLight(uint idx, vec3 N, vec3 Ng, vec3 V, vec3 albedo, float metallic, float roughness, vec3 F0) {
    vec3 lightOffset = spotLights[idx].positionRange.xyz - FragPos;
    float dist = length(lightOffset);
    float range = max(spotLights[idx].positionRange.w, 0.001);
    if (dist >= range) {
        return vec3(0.0);
    }
    vec3 L = lightOffset / max(dist, 0.0001);
    if (dot(N, L) <= 0.0) {
        return vec3(0.0);
    }
    vec3 spotDir = normalize(spotLights[idx].directionInnerCos.xyz);
    float cosTheta = dot(-L, spotDir);
    float innerCos = spotLights[idx].directionInnerCos.w;
    float outerCos = spotLights[idx].outerCosShadowPad.x;
    float spotCone = clamp((cosTheta - outerCos) / max(innerCos - outerCos, 0.0001), 0.0, 1.0);
    spotCone *= spotCone;
    if (spotCone <= 0.0) {
        return vec3(0.0);
    }
    float dOverR = dist / range;
    float window = clamp(1.0 - dOverR * dOverR * dOverR * dOverR, 0.0, 1.0);
    float attenuation = (window * window) / (1.0 + 0.09 * dist + 0.032 * dist * dist);
    int shadowSlot = int(floor(spotLights[idx].outerCosShadowPad.y + 0.5));
    float sshadow = calculateSpotShadow(shadowSlot, FragPos, Ng, L);
    vec3 radiance = spotLights[idx].colorIntensity.rgb * spotLights[idx].colorIntensity.w * attenuation * spotCone * (1.0 - sshadow);
    return evaluateDirectPBR(N, V, L, albedo, metallic, roughness, F0, radiance);
}

const float LTC_LUT_SIZE = 64.0;
const float LTC_LUT_SCALE = (LTC_LUT_SIZE - 1.0) / LTC_LUT_SIZE;
const float LTC_LUT_BIAS = 0.5 / LTC_LUT_SIZE;

vec3 integrateEdgeVec(vec3 v1, vec3 v2) {
    float x = dot(v1, v2);
    float y = abs(x);
    float a = 0.8543985 + (0.4965155 + 0.0145206 * y) * y;
    float b = 3.4175940 + (4.1616724 + y) * y;
    float v = a / b;
    float theta_sintheta = (x > 0.0) ? v : 0.5 * inversesqrt(max(1.0 - x * x, 1e-7)) - v;
    return cross(v1, v2) * theta_sintheta;
}

float evaluateLTC(vec3 N, vec3 V, vec3 P, mat3 Minv, vec3 points[4], bool twoSided) {
    vec3 lightNormal = cross(points[1] - points[0], points[3] - points[0]);
    bool behind = (dot(P - points[0], lightNormal) <= 0.0);
    if (!twoSided && behind) {
        return 0.0;
    }

    vec3 T1 = V - N * dot(V, N);
    if (dot(T1, T1) < 1e-7) {
        vec3 upVec = abs(N.y) < 0.999 ? vec3(0.0, 1.0, 0.0) : vec3(1.0, 0.0, 0.0);
        T1 = normalize(cross(upVec, N));
    } else {
        T1 = normalize(T1);
    }
    vec3 T2 = cross(N, T1);

    mat3 basisInv = Minv * transpose(mat3(T1, T2, N));

    vec3 p0 = basisInv * (points[0] - P);
    vec3 p1 = basisInv * (points[1] - P);
    vec3 p2 = basisInv * (points[2] - P);
    vec3 p3 = basisInv * (points[3] - P);
    vec3 L[4];
    L[0] = p0 / max(length(p0), 1e-6);
    L[1] = p1 / max(length(p1), 1e-6);
    L[2] = p2 / max(length(p2), 1e-6);
    L[3] = p3 / max(length(p3), 1e-6);

    vec3 vsum = vec3(0.0);
    vsum += integrateEdgeVec(L[0], L[1]);
    vsum += integrateEdgeVec(L[1], L[2]);
    vsum += integrateEdgeVec(L[2], L[3]);
    vsum += integrateEdgeVec(L[3], L[0]);

    float len = length(vsum);
    if (len < 1e-6) {
        return 0.0;
    }

    float z = clamp((behind ? vsum.z : -vsum.z) / len, -1.0, 1.0);
    vec2 uv = clamp(vec2(z * 0.5 + 0.5, len), 0.0, 1.0);
    uv = uv * LTC_LUT_SCALE + LTC_LUT_BIAS;
    float scale = max(texture(uLTCMag, uv).w, 0.0);

    return max(len * scale, 0.0);
}

vec3 shadeAreaLight(uint idx, vec3 N, vec3 V, vec3 albedo, float metallic, float roughness, vec3 F0, mat3 ltcMinv, vec4 ltcT2) {
    AreaLight area = areaLights[idx];
    vec3 toCenter = area.positionRange.xyz - FragPos;
    float dist = length(toCenter);
    float range = max(area.positionRange.w, 0.001);
    if (dist >= range) {
        return vec3(0.0);
    }

    vec3 rightVec = area.rightHalfWidth.xyz * area.rightHalfWidth.w;
    vec3 upVec = area.upHalfHeight.xyz * area.upHalfHeight.w;
    vec3 center = area.positionRange.xyz;

    vec3 points[4];
    points[0] = center - rightVec - upVec;
    points[1] = center + rightVec - upVec;
    points[2] = center + rightVec + upVec;
    points[3] = center - rightVec + upVec;

    bool twoSided = area.flags.x > 0.5;
    float specIntegral = evaluateLTC(N, V, FragPos, ltcMinv, points, twoSided);
    float diffIntegral = evaluateLTC(N, V, FragPos, mat3(1.0), points, twoSided);

    vec3 specTint = max(F0 * max(ltcT2.x, 0.0) + (vec3(1.0) - F0) * max(ltcT2.y, 0.0), vec3(0.0));
    vec3 specular = specTint * specIntegral;
    vec3 diffuse = albedo * (1.0 - metallic) * diffIntegral;

    float dOverR = dist / range;
    float window = clamp(1.0 - dOverR * dOverR * dOverR * dOverR, 0.0, 1.0);
    float rangeFade = window * window;

    vec3 radiance = area.colorIntensity.rgb * area.colorIntensity.w * rangeFade;
    vec3 result = (diffuse + specular) * radiance;
    return any(isnan(result)) || any(isinf(result)) ? vec3(0.0) : max(result, vec3(0.0));
}

vec3 rotateY(float angle, vec3 v) {
    float c = cos(angle);
    float s = sin(angle);
    return vec3(c * v.x + s * v.z, v.y, -s * v.x + c * v.z);
}

// Main logic
void main() {

    vec2 uv = TexCoord * uUvTiling;

    vec4 baseSample = texture(uTexture, uv) * uBaseColorFactor;
    if (uAlphaMode == 1 && uSkipAlphaMaskTest == 0)
    {
        float mipLevel = max(textureQueryLod(uTexture, uv).x, 0.0);
        float alpha = clamp(baseSample.a * (1.0 + mipLevel * 0.25), 0.0, 1.0);
        if (alpha < uAlphaCutoff)
        {
            discard;
        }
    }
    vec3 albedo = baseSample.rgb;

    // Normal Mapping Calculation
    vec3 normalMap = texture(uNormalMap, uv).rgb;
    normalMap = normalMap * 2.0 - 1.0; 
    normalMap.xy *= uNormalStrength;
    normalMap = normalize(normalMap);
    vec3 N = normalize(TBN * normalMap); 
    if (!gl_FrontFacing)
    {
        N = -N;
    }

    // Pulled directly from UBO
    vec3 V = normalize(viewPos - FragPos);

    vec4 ormSample = texture(uMetallicRoughnessTexture, uv);
    float materialAO = mix(1.0, ormSample.r, clamp(uAoStrength, 0.0, 1.0));
    float roughness = ormSample.g * uRoughnessFactor;
    float metallic = ormSample.b * uMetallicFactor;
    roughness = max(roughness, 0.04);

    // 2. F0
    vec3 F0 = vec3(0.04); 
    F0 = mix(F0, albedo, metallic);

    vec3 Lo = vec3(0.0);

    vec3 Ng = normalize(TBN[2]);
    if (!gl_FrontFacing) {
        Ng = -Ng;
    }

        // 3. Directional Light
    if (lightIntensity > 0.0) {
        vec3 L = normalize(-lightDir);
        if (dot(N, L) > 0.0) {
            float shadow = calculateCascadedShadow(FragPos, Ng, L);
            vec3 radiance = lightColor * lightIntensity * (1.0 - shadow);
            Lo += evaluateDirectPBR(N, V, L, albedo, metallic, roughness, F0, radiance);
        }
    }

    // 4. Local Lights (Kraken Tiled Forward+ Point, Spot & Area)
    if (uUseTiledLighting != 0 && tiledCullingEnabled != 0 && tileCountX > 0 && tileCountY > 0) {
        uvec2 tileCoord = min(uvec2(gl_FragCoord.xy) / uvec2(TILE_SIZE), uvec2(uint(tileCountX - 1), uint(tileCountY - 1)));
        uint tileIndex = tileCoord.y * uint(tileCountX) + tileCoord.x;

        uint tilePointCount = min(tilePointLights[tileIndex].count, MAX_LIGHTS_PER_TILE);
        for (uint i = 0u; i < tilePointCount; ++i) {
            Lo += shadePointLight(tilePointLights[tileIndex].indices[i], N, Ng, V, albedo, metallic, roughness, F0);
        }

        uint tileSpotCount = min(tileSpotLights[tileIndex].count, MAX_LIGHTS_PER_TILE);
        for (uint i = 0u; i < tileSpotCount; ++i) {
            Lo += shadeSpotLight(tileSpotLights[tileIndex].indices[i], N, Ng, V, albedo, metallic, roughness, F0);
        }

        uint tileAreaCount = min(tileAreaLights[tileIndex].count, MAX_LIGHTS_PER_TILE);
        if (tileAreaCount > 0u) {
            float ltcNdotV = clamp(dot(N, V), 0.0, 1.0);
            vec2 ltcUv = vec2(roughness, sqrt(1.0 - ltcNdotV)) * LTC_LUT_SCALE + LTC_LUT_BIAS;
            vec4 ltcT1 = texture(uLTCMat, ltcUv);
            vec4 ltcT2 = texture(uLTCMag, ltcUv);
            mat3 ltcMinv = mat3(
                vec3(ltcT1.x, 0.0, ltcT1.y),
                vec3(    0.0, 1.0,     0.0),
                vec3(ltcT1.z, 0.0, ltcT1.w)
            );
            for (uint i = 0u; i < tileAreaCount; ++i) {
                Lo += shadeAreaLight(tileAreaLights[tileIndex].indices[i], N, V, albedo, metallic, roughness, F0, ltcMinv, ltcT2);
            }
        }
    } else {
        for (uint i = 0u; i < uint(max(pointLightCount, 0)); ++i) {
            Lo += shadePointLight(i, N, Ng, V, albedo, metallic, roughness, F0);
        }
        for (uint i = 0u; i < uint(max(spotLightCount, 0)); ++i) {
            Lo += shadeSpotLight(i, N, Ng, V, albedo, metallic, roughness, F0);
        }
        uint totalArea = uint(max(areaLightCount, 0));
        if (totalArea > 0u) {
            float ltcNdotV = clamp(dot(N, V), 0.0, 1.0);
            vec2 ltcUv = vec2(roughness, sqrt(1.0 - ltcNdotV)) * LTC_LUT_SCALE + LTC_LUT_BIAS;
            vec4 ltcT1 = texture(uLTCMat, ltcUv);
            vec4 ltcT2 = texture(uLTCMag, ltcUv);
            mat3 ltcMinv = mat3(
                vec3(ltcT1.x, 0.0, ltcT1.y),
                vec3(    0.0, 1.0,     0.0),
                vec3(ltcT1.z, 0.0, ltcT1.w)
            );
            for (uint i = 0u; i < totalArea; ++i) {
                Lo += shadeAreaLight(i, N, V, albedo, metallic, roughness, F0, ltcMinv, ltcT2);
            }
        }
    }

    // 5. Ambient & IBL + SSR (driven by SceneEnvironment)
    vec3 ambient = vec3(0.0);
    int ambientSource = int(envSkyParams.z + 0.5);
    {
        float NdotV = clamp(dot(N, V), 0.001, 0.999);
        vec2 screenUv = gl_FragCoord.xy / vec2(max(screenWidth, 1), max(screenHeight, 1));
        float screenAO = (uAlphaMode == 2) ? 1.0 : texture(uAOTexture, screenUv).r;
        float ao = screenAO * materialAO;
        float specAO = clamp(pow(NdotV + ao, exp2(-16.0 * roughness - 1.0)) - 1.0 + ao, 0.0, 1.0);

        vec3 F = fresnelSchlickRoughness(NdotV, F0, roughness);
        vec3 kS = F;
        vec3 kD = (1.0 - kS) * (1.0 - metallic);

        vec3 diffuse = vec3(0.0);
        vec3 iblSpecEnv = vec3(0.0);
        if (ambientSource != 2) {
            float skyAngle = envSkyParams.x;
            float skyMix = (ambientSource == 0) ? clamp(envSkyParams.y, 0.0, 1.0) : 0.0;
            float ambientEnergy = max(ambientColorEnergy.w, 0.0);
            vec3 flatAmbient = ambientColorEnergy.rgb;
            vec3 rotatedN = rotateY(-skyAngle, N);
            vec3 rotatedR = rotateY(-skyAngle, reflect(-V, N));
            vec3 irradiance = texture(uIrradianceMap, rotatedN).rgb;
            diffuse = mix(flatAmbient, irradiance, skyMix) * albedo * ambientEnergy;
            const float MAX_REFLECTION_LOD = 4.0;
            vec3 prefilteredColor = textureLod(uPrefilterMap, rotatedR, roughness * MAX_REFLECTION_LOD).rgb;
            iblSpecEnv = mix(flatAmbient, prefilteredColor, skyMix) * ambientEnergy;
        }

        vec4 ssrSample = (uAlphaMode == 2) ? vec4(0.0) : texture(uSSRTexture, screenUv);
        float ssrAlpha = clamp(ssrSample.a, 0.0, 1.0);
        vec3 specularEnv = iblSpecEnv * (1.0 - ssrAlpha) + max(ssrSample.rgb, vec3(0.0));
        vec2 brdf = texture(uBRDFLUT, vec2(NdotV, roughness)).rg;
        vec3 specular = specularEnv * (F * brdf.x + brdf.y);
        ambient = kD * diffuse * ao + specular * specAO;
    }
    
    // Analytical Exponential Height + Distance Fog with Sun In-Scattering (4b.15)
    vec3 emissive = texture(uEmissiveMap, uv).rgb * uEmissiveFactor;
    vec3 color = ambient + Lo + emissive;

    if (fogDensity > 0.0)
    {
        vec3 toFrag = FragPos - viewPos;
        float dist = length(toFrag);
        float fogStart = max(fogParams.x, 0.0);
        float effectiveDist = max(dist - fogStart, 0.0);
        if (effectiveDist > 0.0)
        {
            vec3 viewDir = toFrag / max(dist, 1e-5);
            float falloff = max(fogHeightFalloff, 0.0);
            float heightBase = fogParams.y;
            float opticalDepth = 0.0;

            if (falloff <= 1e-4)
            {
                opticalDepth = fogDensity * effectiveDist;
            }
            else
            {
                float startY = viewPos.y + viewDir.y * min(fogStart, dist);
                float h0 = clamp((startY - heightBase) * falloff, -40.0, 40.0);
                float dh = clamp((FragPos.y - startY) * falloff, -40.0, 40.0);
                float integralFactor = (abs(dh) > 1e-3)
                                           ? ((1.0 - exp(-dh)) / dh)
                                           : (1.0 - 0.5 * dh + (dh * dh) / 6.0);
                opticalDepth = fogDensity * effectiveDist * exp(-h0) * integralFactor;
            }

            float fogFactor = clamp(1.0 - exp(-max(opticalDepth, 0.0)), 0.0, 1.0);
            vec3 finalFogColor = fogColor;
            float sunScatter = clamp(fogParams.z, 0.0, 1.0);
            if (sunScatter > 0.0 && lightIntensity > 0.0)
            {
                vec3 sunDir = normalize(-lightDir);
                float sunDot = max(dot(viewDir, sunDir), 0.0);
                float scatterAmt = pow(sunDot, 8.0) * sunScatter;
                finalFogColor = mix(fogColor, lightColor * min(lightIntensity, 4.0), clamp(scatterAmt, 0.0, 1.0));
            }

            color = mix(color, finalFogColor, fogFactor);
        }
    }

    float outAlpha = (uAlphaMode == 2) ? baseSample.a : 1.0;
    FragColor = vec4(color, outAlpha);
}
#endif
