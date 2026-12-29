#version 430 core

#ifdef STAGE_VERTEX
layout (location = 0) in vec3 aPos;
layout (location = 1) in vec3 aNormal;
layout (location = 2) in vec2 aTexCoord;
layout (location = 3) in vec4 aTangent;

invariant gl_Position;

out vec2 TexCoord;
out mat3 ViewTBN;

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
    int pad1;
    int pad2;
};

uniform mat4 model;
uniform mat4 uNormalMatrix;
uniform float uModelHandedness;

void main()
{
    gl_Position = projection * view * model * vec4(aPos, 1.0);
    TexCoord = aTexCoord;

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

    mat3 viewRot = mat3(view);
    ViewTBN = mat3(normalize(viewRot * T), normalize(viewRot * B), normalize(viewRot * N));
}
#endif

#ifdef STAGE_FRAGMENT
layout (location = 0) out vec4 OutViewNormalRoughness;

in vec2 TexCoord;
in mat3 ViewTBN;

uniform sampler2D uTexture;
uniform sampler2D uMetallicRoughnessTexture;
uniform sampler2D uNormalMap;
uniform vec4 uBaseColorFactor;
uniform float uRoughnessFactor;
uniform float uNormalStrength;
uniform int uAlphaMode;
uniform float uAlphaCutoff;
uniform int uMsaaSamples;
uniform vec2 uUvTiling;

void main()
{
    vec2 uv = TexCoord * uUvTiling;
    gl_SampleMask[0] = ~0;

    if (uAlphaMode == 1)
    {
        float rawAlpha = texture(uTexture, uv).a * uBaseColorFactor.a;
        // Compensate for box-filtered mipmap alpha attenuation so distant foliage stays full
        float mipLevel = max(textureQueryLod(uTexture, uv).x, 0.0);
        float alpha = clamp(rawAlpha * (1.0 + mipLevel * 0.25), 0.0, 1.0);

        if (uMsaaSamples > 1)
        {
            float cov = clamp((alpha - uAlphaCutoff) / max(fwidth(alpha), 1e-4) + 0.5, 0.0, 1.0);
            // Interleaved Gradient Noise rotates the sample mask per-pixel so stacked leaves never collide
            float ign = fract(52.9829189 * fract(dot(gl_FragCoord.xy, vec2(0.06711056, 0.00583715))));
            int count = int(clamp(floor(cov * float(uMsaaSamples) + ign), 0.0, float(uMsaaSamples)));
            if (count <= 0)
            {
                discard;
            }
            int rot = int(floor(ign * float(uMsaaSamples))) % uMsaaSamples;
            int mask = (1 << count) - 1;
            int allBits = (1 << uMsaaSamples) - 1;
            gl_SampleMask[0] = ((mask << rot) | (mask >> (uMsaaSamples - rot))) & allBits;
        }
        else if (alpha < uAlphaCutoff)
        {
            discard;
        }
    }

    vec3 normalMap = texture(uNormalMap, uv).rgb * 2.0 - 1.0;
    normalMap.xy *= uNormalStrength;
    normalMap = normalize(normalMap);
    vec3 viewNormal = normalize(ViewTBN * normalMap);
    if (!gl_FrontFacing)
    {
        viewNormal = -viewNormal;
    }
    float roughness = max(texture(uMetallicRoughnessTexture, uv).g * uRoughnessFactor, 0.04);

    OutViewNormalRoughness = vec4(viewNormal, roughness);
}
#endif
