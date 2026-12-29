#version 430 core

#ifdef STAGE_VERTEX
#include "../common/fullscreen_vert.glsl"
#endif

#ifdef STAGE_FRAGMENT
#ifdef PASS_COLOR
in vec2 TexCoord;
out vec4 FragColor;

uniform sampler2DMS uMsaaColor;
uniform int uSampleCount;

// Brian Karis / AMD GPUOpen reversible-tonemap weighted HDR MSAA resolve.
// Prevents bright HDR samples from overpowering dark neighbors and breaking edge AA.
void main()
{
    ivec2 coord = ivec2(gl_FragCoord.xy);
    int samples = max(uSampleCount, 1);

    vec3 accumColor = vec3(0.0);
    float accumWeight = 0.0;

    for (int i = 0; i < samples; ++i)
    {
        vec3 c = max(texelFetch(uMsaaColor, coord, i).rgb, vec3(0.0));
        float peak = max(c.r, max(c.g, c.b));
        float w = 1.0 / (1.0 + peak);
        accumColor += c * w;
        accumWeight += w;
    }

    vec3 resolved = accumColor / max(accumWeight, 1e-5);
    FragColor = vec4(resolved, 1.0);
}
#endif
#ifdef PASS_PREPASS
layout (location = 0) out vec4 OutViewNormalRoughness;

uniform sampler2DMS uMsaaNormal;
uniform sampler2DMS uMsaaDepth;
uniform int uSampleCount;

// Resolve MSAA prepass by selecting the closest (foreground) sample's depth and exact
// un-averaged unit view-space normal. Avoids opposing-normal cancellation in SSAO/CORTAO.
void main()
{
    ivec2 coord = ivec2(gl_FragCoord.xy);
    int samples = max(uSampleCount, 1);

    float bestDepth = 1.0;
    int bestSample = 0;

    for (int i = 0; i < samples; ++i)
    {
        float d = texelFetch(uMsaaDepth, coord, i).r;
        if (d < bestDepth)
        {
            bestDepth = d;
            bestSample = i;
        }
    }

    OutViewNormalRoughness = texelFetch(uMsaaNormal, coord, bestSample);
    gl_FragDepth = bestDepth;
}
#endif
#endif
