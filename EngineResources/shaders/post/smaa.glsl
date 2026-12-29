#version 430 core

#ifdef STAGE_VERTEX
#include "../common/fullscreen_vert.glsl"
#endif

#ifdef STAGE_FRAGMENT
#ifdef PASS_EDGES
in vec2 TexCoord;
out vec2 OutEdges;

uniform sampler2D uColorTex;
uniform vec4 uRtMetrics; // (1/w, 1/h, w, h)

// Official SMAA 1x Ultra Color Edge Detection (consistent SMAA.hlsl Y-down UV convention)
const float SMAA_THRESHOLD = 0.05;
const float SMAA_LOCAL_CONTRAST_ADAPTATION_FACTOR = 2.0;

void main()
{
    vec2 px = uRtMetrics.xy;
    vec3 C       = texture(uColorTex, TexCoord).rgb;
    vec3 Cleft   = texture(uColorTex, TexCoord + vec2(-px.x, 0.0)).rgb;
    vec3 Ctop    = texture(uColorTex, TexCoord + vec2(0.0, -px.y)).rgb;

    vec4 delta;
    vec3 t = abs(C - Cleft);
    delta.x = max(max(t.r, t.g), t.b);
    t = abs(C - Ctop);
    delta.y = max(max(t.r, t.g), t.b);

    vec2 edges = step(vec2(SMAA_THRESHOLD), delta.xy);
    if (dot(edges, vec2(1.0)) == 0.0)
        discard;

    vec3 Cright  = texture(uColorTex, TexCoord + vec2(px.x, 0.0)).rgb;
    t = abs(C - Cright);
    delta.z = max(max(t.r, t.g), t.b);

    vec3 Cbottom = texture(uColorTex, TexCoord + vec2(0.0, px.y)).rgb;
    t = abs(C - Cbottom);
    delta.w = max(max(t.r, t.g), t.b);

    vec2 maxDelta = max(delta.xy, delta.zw);

    vec3 Cleftleft = texture(uColorTex, TexCoord + vec2(-2.0 * px.x, 0.0)).rgb;
    t = abs(Cleft - Cleftleft);
    delta.z = max(max(t.r, t.g), t.b);

    vec3 Ctoptop = texture(uColorTex, TexCoord + vec2(0.0, -2.0 * px.y)).rgb;
    t = abs(Ctop - Ctoptop);
    delta.w = max(max(t.r, t.g), t.b);

    maxDelta = max(maxDelta.xy, delta.zw);
    float finalDelta = max(maxDelta.x, maxDelta.y);
    edges.xy *= step(finalDelta, SMAA_LOCAL_CONTRAST_ADAPTATION_FACTOR * delta.xy);

    OutEdges = edges;
}
#endif
#ifdef PASS_WEIGHTS
in vec2 TexCoord;
out vec4 OutWeights;

uniform sampler2D uEdgesTex;
uniform sampler2D uAreaTex;
uniform sampler2D uSearchTex;
uniform vec4 uRtMetrics; // (1/w, 1/h, w, h)

// Official SMAA 1x Ultra Blending Weight Calculation (exact SMAA.hlsl Y-down UV convention)
const int SMAA_MAX_SEARCH_STEPS = 32;
const int SMAA_MAX_SEARCH_STEPS_DIAG = 16;
const float SMAA_CORNER_ROUNDING_NORM = 25.0 / 100.0;

const float SMAA_AREATEX_MAX_DISTANCE = 16.0;
const float SMAA_AREATEX_MAX_DISTANCE_DIAG = 20.0;
const vec2 SMAA_AREATEX_PIXEL_SIZE = vec2(1.0 / 160.0, 1.0 / 560.0);
const float SMAA_AREATEX_SUBTEX_SIZE = 1.0 / 7.0;
const vec2 SMAA_SEARCHTEX_SIZE = vec2(66.0, 33.0);
const vec2 SMAA_SEARCHTEX_PACKED_SIZE = vec2(64.0, 16.0);

vec2 sampleEdgesOffset(vec2 uv, vec2 pixelOffset)
{
    return textureLod(uEdgesTex, uv + pixelOffset * uRtMetrics.xy, 0.0).rg;
}

vec2 decodeDiagBilinearAccess(vec2 e)
{
    e.r = e.r * abs(5.0 * e.r - 5.0 * 0.75);
    return round(e);
}

vec4 decodeDiagBilinearAccess4(vec4 e)
{
    e.rb = e.rb * abs(5.0 * e.rb - 5.0 * 0.75);
    return round(e);
}

vec2 searchDiag1(vec2 texcoord, vec2 dir, out vec2 e)
{
    vec4 coord = vec4(texcoord, -1.0, 1.0);
    vec3 t = vec3(uRtMetrics.xy, 1.0);
    while (coord.z < float(SMAA_MAX_SEARCH_STEPS_DIAG - 1) && coord.w > 0.9)
    {
        coord.xyz = vec3(t.xy * dir, t.z) + coord.xyz;
        e = textureLod(uEdgesTex, coord.xy, 0.0).rg;
        coord.w = dot(e, vec2(0.5, 0.5));
    }
    return coord.zw;
}

vec2 searchDiag2(vec2 texcoord, vec2 dir, out vec2 e)
{
    vec4 coord = vec4(texcoord, -1.0, 1.0);
    coord.x += 0.25 * uRtMetrics.x;
    vec3 t = vec3(uRtMetrics.xy, 1.0);
    while (coord.z < float(SMAA_MAX_SEARCH_STEPS_DIAG - 1) && coord.w > 0.9)
    {
        coord.xyz = vec3(t.xy * dir, t.z) + coord.xyz;
        e = textureLod(uEdgesTex, coord.xy, 0.0).rg;
        e = decodeDiagBilinearAccess(e);
        coord.w = dot(e, vec2(0.5, 0.5));
    }
    return coord.zw;
}

vec2 areaDiag(vec2 dist, vec2 e)
{
    vec2 texcoord = vec2(SMAA_AREATEX_MAX_DISTANCE_DIAG) * e + dist;
    texcoord = SMAA_AREATEX_PIXEL_SIZE * texcoord + 0.5 * SMAA_AREATEX_PIXEL_SIZE;
    texcoord.x += 0.5;
    return textureLod(uAreaTex, texcoord, 0.0).rg;
}

vec2 calculateDiagWeights(vec2 texcoord, vec2 e)
{
    vec2 weights = vec2(0.0);
    vec4 d;
    vec2 end;
    if (e.r > 0.0)
    {
        d.xz = searchDiag1(texcoord, vec2(-1.0, 1.0), end);
        d.x += float(end.y > 0.9);
    }
    else
    {
        d.xz = vec2(0.0);
    }
    d.yw = searchDiag1(texcoord, vec2(1.0, -1.0), end);

    if (d.x + d.y > 2.0)
    {
        vec4 coords = vec4(-d.x + 0.25, d.x, d.y, -d.y - 0.25) * uRtMetrics.xyxy + texcoord.xyxy;
        vec4 c;
        c.xy = sampleEdgesOffset(coords.xy, vec2(-1.0, 0.0));
        c.zw = sampleEdgesOffset(coords.zw, vec2(1.0, 0.0));
        c.yxwz = decodeDiagBilinearAccess4(c.xyzw);

        vec2 cc = vec2(2.0, 2.0) * c.xz + c.yw;
        cc *= step(vec2(0.9), d.zw);
        weights += areaDiag(d.xy, cc);
    }

    d.xz = searchDiag2(texcoord, vec2(-1.0, -1.0), end);
    if (sampleEdgesOffset(texcoord, vec2(1.0, 0.0)).r > 0.0)
    {
        d.yw = searchDiag2(texcoord, vec2(1.0, 1.0), end);
        d.y += float(end.y > 0.9);
    }
    else
    {
        d.yw = vec2(0.0);
    }

    if (d.x + d.y > 2.0)
    {
        vec4 coords = vec4(-d.x, -d.x, d.y, d.y) * uRtMetrics.xyxy + texcoord.xyxy;
        vec4 c;
        c.x  = sampleEdgesOffset(coords.xy, vec2(-1.0, 0.0)).g;
        c.y  = sampleEdgesOffset(coords.xy, vec2(0.0, -1.0)).r;
        c.zw = sampleEdgesOffset(coords.zw, vec2(1.0, 0.0)).gr;
        vec2 cc = vec2(2.0, 2.0) * c.xz + c.yw;
        cc *= step(vec2(0.9), d.zw);
        weights += areaDiag(d.xy, cc).gr;
    }

    return weights;
}

float searchLength(vec2 e, float offset)
{
    vec2 scale = SMAA_SEARCHTEX_SIZE * vec2(0.5, -1.0);
    vec2 bias = SMAA_SEARCHTEX_SIZE * vec2(offset, 1.0);
    scale += vec2(-1.0, 1.0);
    bias += vec2(0.5, -0.5);
    scale *= 1.0 / SMAA_SEARCHTEX_PACKED_SIZE;
    bias *= 1.0 / SMAA_SEARCHTEX_PACKED_SIZE;
    return textureLod(uSearchTex, scale * e + bias, 0.0).r;
}

float searchXLeft(vec2 texcoord, float end)
{
    vec2 e = vec2(0.0, 1.0);
    while (texcoord.x > end && e.g > 0.8281 && e.r == 0.0)
    {
        e = textureLod(uEdgesTex, texcoord, 0.0).rg;
        texcoord -= vec2(2.0 * uRtMetrics.x, 0.0);
    }
    float offset = -(255.0 / 127.0) * searchLength(e, 0.0) + 3.25;
    return texcoord.x + uRtMetrics.x * offset;
}

float searchXRight(vec2 texcoord, float end)
{
    vec2 e = vec2(0.0, 1.0);
    while (texcoord.x < end && e.g > 0.8281 && e.r == 0.0)
    {
        e = textureLod(uEdgesTex, texcoord, 0.0).rg;
        texcoord += vec2(2.0 * uRtMetrics.x, 0.0);
    }
    float offset = -(255.0 / 127.0) * searchLength(e, 0.5) + 3.25;
    return texcoord.x - uRtMetrics.x * offset;
}

float searchYUp(vec2 texcoord, float end)
{
    vec2 e = vec2(1.0, 0.0);
    while (texcoord.y > end && e.r > 0.8281 && e.g == 0.0)
    {
        e = textureLod(uEdgesTex, texcoord, 0.0).rg;
        texcoord -= vec2(0.0, 2.0 * uRtMetrics.y);
    }
    float offset = -(255.0 / 127.0) * searchLength(e.gr, 0.0) + 3.25;
    return texcoord.y + uRtMetrics.y * offset;
}

float searchYDown(vec2 texcoord, float end)
{
    vec2 e = vec2(1.0, 0.0);
    while (texcoord.y < end && e.r > 0.8281 && e.g == 0.0)
    {
        e = textureLod(uEdgesTex, texcoord, 0.0).rg;
        texcoord += vec2(0.0, 2.0 * uRtMetrics.y);
    }
    float offset = -(255.0 / 127.0) * searchLength(e.gr, 0.5) + 3.25;
    return texcoord.y - uRtMetrics.y * offset;
}

vec2 sampleArea(vec2 dist, float e1, float e2)
{
    vec2 texcoord = vec2(SMAA_AREATEX_MAX_DISTANCE) * round(4.0 * vec2(e1, e2)) + dist;
    texcoord = SMAA_AREATEX_PIXEL_SIZE * texcoord + 0.5 * SMAA_AREATEX_PIXEL_SIZE;
    return textureLod(uAreaTex, texcoord, 0.0).rg;
}

void detectHorizontalCornerPattern(inout vec2 weights, vec4 texcoord, vec2 d)
{
    vec2 leftRight = step(d.xy, d.yx);
    vec2 rounding = (1.0 - SMAA_CORNER_ROUNDING_NORM) * leftRight;
    rounding /= leftRight.x + leftRight.y;

    vec2 factor = vec2(1.0);
    factor.x -= rounding.x * sampleEdgesOffset(texcoord.xy, vec2(0.0, 1.0)).r;
    factor.x -= rounding.y * sampleEdgesOffset(texcoord.zw, vec2(1.0, 1.0)).r;
    factor.y -= rounding.x * sampleEdgesOffset(texcoord.xy, vec2(0.0, -2.0)).r;
    factor.y -= rounding.y * sampleEdgesOffset(texcoord.zw, vec2(1.0, -2.0)).r;
    weights *= clamp(factor, 0.0, 1.0);
}

void detectVerticalCornerPattern(inout vec2 weights, vec4 texcoord, vec2 d)
{
    vec2 leftRight = step(d.xy, d.yx);
    vec2 rounding = (1.0 - SMAA_CORNER_ROUNDING_NORM) * leftRight;
    rounding /= leftRight.x + leftRight.y;

    vec2 factor = vec2(1.0);
    factor.x -= rounding.x * sampleEdgesOffset(texcoord.xy, vec2(1.0, 0.0)).g;
    factor.x -= rounding.y * sampleEdgesOffset(texcoord.zw, vec2(1.0, 1.0)).g;
    factor.y -= rounding.x * sampleEdgesOffset(texcoord.xy, vec2(-2.0, 0.0)).g;
    factor.y -= rounding.y * sampleEdgesOffset(texcoord.zw, vec2(-2.0, 1.0)).g;
    weights *= clamp(factor, 0.0, 1.0);
}

void main()
{
    vec4 weights = vec4(0.0);
    vec2 e = texture(uEdgesTex, TexCoord).rg;
    vec2 pixcoord = TexCoord * uRtMetrics.zw;
    vec2 px = uRtMetrics.xy;

    if (e.g > 0.0) // Horizontal edge (top)
    {
        weights.rg = calculateDiagWeights(TexCoord, e);

        if (weights.r == -weights.g)
        {
            vec2 d;
            vec3 coords;
            coords.x = searchXLeft(TexCoord + vec2(-0.25 * px.x, -0.125 * px.y),
                                   TexCoord.x - float(SMAA_MAX_SEARCH_STEPS) * 2.0 * px.x);
            coords.y = TexCoord.y - 0.25 * px.y;
            d.x = coords.x;
            float e1 = textureLod(uEdgesTex, coords.xy, 0.0).r;

            coords.z = searchXRight(TexCoord + vec2(1.25 * px.x, -0.125 * px.y),
                                    TexCoord.x + float(SMAA_MAX_SEARCH_STEPS) * 2.0 * px.x);
            d.y = coords.z;

            d = abs(round(uRtMetrics.zz * d - pixcoord.xx));
            vec2 sqrtD = sqrt(d);
            float e2 = sampleEdgesOffset(coords.zy, vec2(1.0, 0.0)).r;
            weights.rg = sampleArea(sqrtD, e1, e2);

            vec4 cornerCoords = vec4(coords.x, TexCoord.y, coords.z, TexCoord.y);
            detectHorizontalCornerPattern(weights.rg, cornerCoords, d);
        }
        else
        {
            e.r = 0.0; // Skip vertical processing when diagonal was found
        }
    }

    if (e.r > 0.0) // Vertical edge (left)
    {
        vec2 d;
        vec3 coords;
        coords.y = searchYUp(TexCoord + vec2(-0.125 * px.x, -0.25 * px.y),
                             TexCoord.y - float(SMAA_MAX_SEARCH_STEPS) * 2.0 * px.y);
        coords.x = TexCoord.x - 0.25 * px.x;
        d.x = coords.y;
        float e1 = textureLod(uEdgesTex, coords.xy, 0.0).g;

        coords.z = searchYDown(TexCoord + vec2(-0.125 * px.x, 1.25 * px.y),
                               TexCoord.y + float(SMAA_MAX_SEARCH_STEPS) * 2.0 * px.y);
        d.y = coords.z;

        d = abs(round(uRtMetrics.ww * d - pixcoord.yy));
        vec2 sqrtD = sqrt(d);
        float e2 = sampleEdgesOffset(coords.xz, vec2(0.0, 1.0)).g;
        weights.ba = sampleArea(sqrtD, e1, e2);

        vec4 cornerCoords = vec4(TexCoord.x, coords.y, TexCoord.x, coords.z);
        detectVerticalCornerPattern(weights.ba, cornerCoords, d);
    }

    OutWeights = weights;
}
#endif
#ifdef PASS_BLEND
in vec2 TexCoord;
out vec4 FragColor;

uniform sampler2D uColorTex;
uniform sampler2D uBlendTex;
uniform vec4 uRtMetrics; // (1/w, 1/h, w, h)

// Official SMAA 1x Neighborhood Blending (consistent SMAA.hlsl Y-down UV convention)
void main()
{
    vec2 px = uRtMetrics.xy;
    vec4 a;
    a.x  = texture(uBlendTex, TexCoord + vec2(px.x, 0.0)).a;  // Right
    a.y  = texture(uBlendTex, TexCoord + vec2(0.0, px.y)).g;  // Bottom
    a.wz = texture(uBlendTex, TexCoord).xz;                   // Top / Left

    if (dot(a, vec4(1.0)) < 1e-5)
    {
        FragColor = textureLod(uColorTex, TexCoord, 0.0);
        return;
    }

    bool h = max(a.x, a.z) > max(a.y, a.w);
    vec4 blendingOffset = vec4(0.0, a.y, 0.0, a.w);
    vec2 blendingWeight = a.yw;
    if (h)
    {
        blendingOffset = vec4(a.x, 0.0, a.z, 0.0);
        blendingWeight = a.xz;
    }
    blendingWeight /= dot(blendingWeight, vec2(1.0));

    vec4 blendingCoord = blendingOffset * vec4(px.xy, -px.xy) + TexCoord.xyxy;

    vec4 color = blendingWeight.x * textureLod(uColorTex, blendingCoord.xy, 0.0);
    color += blendingWeight.y * textureLod(uColorTex, blendingCoord.zw, 0.0);
    FragColor = color;
}
#endif
#endif
