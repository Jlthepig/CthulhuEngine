#version 430 core

#ifdef STAGE_VERTEX
#include "../common/fullscreen_vert.glsl"
#endif

#ifdef STAGE_FRAGMENT
in vec2 TexCoord;
out vec4 FragColor;

uniform sampler2D uHdrScene;
uniform sampler2D uBloomTex;
uniform float uBloomIntensity;
uniform int uTonemapMode;   // 0 = Linear, 1 = AgX, 2 = ACES, 3 = PBR Neutral
uniform float uExposure;
uniform float uWhitePoint;
uniform int uColorCorrectionEnabled;
uniform float uBrightness;
uniform float uContrast;
uniform float uSaturation;
uniform vec3 uColorTint;

vec3 linearToSrgb(vec3 linear)
{
    vec3 c = clamp(linear, 0.0, 1.0);
    vec3 low = c * 12.92;
    vec3 high = 1.055 * pow(c, vec3(1.0 / 2.4)) - 0.055;
    return mix(low, high, step(vec3(0.0031308), c));
}

// Troy Sobotka / Blender 4.0 AgX default contrast polynomial approximation
vec3 agxDefaultContrastApprox(vec3 x)
{
    vec3 x2 = x * x;
    vec3 x4 = x2 * x2;
    return + 15.5     * x4 * x2
           - 40.14    * x4 * x
           + 31.96    * x4
           - 6.868    * x2 * x
           + 0.4298   * x2
           + 0.1191   * x
           - 0.00232;
}

vec3 tonemapAgX(vec3 color)
{
    const mat3 agxMat = mat3(
        0.842479062253094,  0.0423282422610123, 0.0423756549057051,
        0.0784335999999992, 0.878468636469772,  0.0784336,
        0.0792237451477643, 0.0791661274605434, 0.879142973793104);

    const mat3 agxMatInv = mat3(
         1.19687900512017,   -0.0528968517574562, -0.0529716355144438,
        -0.0980208811401368,  1.15190312990417,   -0.0980434501171241,
        -0.0990297440797205, -0.0989611768448433,  1.15107367264116);

    const float minEv = -12.47393;
    const float maxEv = 4.026069;

    vec3 val = agxMat * color;
    val = clamp(log2(max(val, vec3(1e-10))), minEv, maxEv);
    val = (val - minEv) / (maxEv - minEv);
    val = agxDefaultContrastApprox(val);
    val = agxMatInv * val;
    // Polynomial outputs ~2.2 display-encoded values; convert back to linear before sRGB OETF
    return pow(clamp(val, 0.0, 1.0), vec3(2.2));
}

// Stephen Hill RRT + ODT fitted ACES Filmic
vec3 acesRRTAndODTFit(vec3 v)
{
    vec3 a = v * (v + 0.0245786) - 0.000090537;
    vec3 b = v * (0.983729 * v + 0.4329510) + 0.238081;
    return a / b;
}

vec3 tonemapACES(vec3 color, float whitePoint)
{
    const mat3 acesInput = mat3(
        0.59719, 0.07600, 0.02840,
        0.35458, 0.90834, 0.13383,
        0.04823, 0.01566, 0.83777);

    const mat3 acesOutput = mat3(
         1.60475, -0.10208, -0.00327,
        -0.53108,  1.10813, -0.07276,
        -0.07367, -0.00605,  1.07602);

    vec3 v = acesOutput * acesRRTAndODTFit(acesInput * color);
    vec3 whiteScale = acesOutput * acesRRTAndODTFit(acesInput * vec3(max(whitePoint, 1.0)));
    return clamp(v / max(whiteScale, vec3(1e-4)), 0.0, 1.0);
}

// Khronos PBR Neutral Tone Mapper (2024)
vec3 tonemapPBRNeutral(vec3 color)
{
    const float startCompression = 0.8 - 0.04;
    const float desaturation = 0.15;

    float x = min(color.r, min(color.g, color.b));
    float offset = x < 0.08 ? x - 6.25 * x * x : 0.04;
    color -= offset;

    float peak = max(color.r, max(color.g, color.b));
    if (peak < startCompression)
    {
        return clamp(color, 0.0, 1.0);
    }

    const float d = 1.0 - startCompression;
    float newPeak = 1.0 - d * d / (peak + d - startCompression);
    color *= newPeak / peak;

    float g = 1.0 - 1.0 / (desaturation * (peak - newPeak) + 1.0);
    return clamp(mix(color, vec3(newPeak), g), 0.0, 1.0);
}

void main()
{
    vec3 color = max(texture(uHdrScene, TexCoord).rgb, vec3(0.0));
    if (uBloomIntensity > 0.0)
    {
        vec3 bloom = max(texture(uBloomTex, TexCoord).rgb, vec3(0.0));
        color += bloom * uBloomIntensity;
    }
    color *= max(uExposure, 0.0);

    if (uTonemapMode == 1)
    {
        color = tonemapAgX(color);
    }
    else if (uTonemapMode == 2)
    {
        color = tonemapACES(color, uWhitePoint);
    }
    else if (uTonemapMode == 3)
    {
        color = tonemapPBRNeutral(color);
    }
    else
    {
        color = clamp(color, 0.0, 1.0);
    }

    if (uColorCorrectionEnabled != 0)
    {
        color *= max(uBrightness, 0.0);
        color = (color - 0.5) * max(uContrast, 0.0) + 0.5;
        float luma = dot(max(color, vec3(0.0)), vec3(0.2126, 0.7152, 0.0722));
        color = mix(vec3(luma), color, max(uSaturation, 0.0));
        color *= max(uColorTint, vec3(0.0));
    }

    FragColor = vec4(linearToSrgb(color), 1.0);
}
#endif
