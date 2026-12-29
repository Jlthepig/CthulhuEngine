#version 430 core

#ifdef PASS_DEBUG_LINE
#ifdef STAGE_VERTEX
layout (location = 0) in vec3 aPos;
layout (location = 1) in vec3 aColor;

out vec3 vColor;

uniform mat4 projection;
uniform mat4 view;

void main()
{
    vColor = aColor;
    gl_Position = projection * view * vec4(aPos,1.0);
}
#endif
#ifdef STAGE_FRAGMENT
out vec4 FragColor;
in vec3 vColor;

void main()
{
    FragColor = vec4(vColor, 1.0);
}
#endif
#endif

#ifdef PASS_OUTLINE
#ifdef STAGE_VERTEX
layout(location = 0) in vec3 aPos;

uniform mat4 mvp;
uniform vec3 clipOffset;

void main()
{
    gl_Position = mvp * vec4(aPos, 1.0);
    gl_Position.xy += clipOffset.xy * gl_Position.w;
}
#endif
#ifdef STAGE_FRAGMENT
out vec4 FragColor;

uniform vec3 outlineColor;

void main()
{
    FragColor = vec4(outlineColor, 1.0);
}
#endif
#endif

#ifdef PASS_OVERLAY
#ifdef STAGE_VERTEX
layout(location = 0) in vec3 aPosition;
layout(location = 1) in vec4 aColor;

uniform mat4 viewProjection;

out vec4 vertexColor;

void main()
{
    vertexColor = aColor;
    gl_Position = viewProjection * vec4(aPosition, 1.0);
}
#endif
#ifdef STAGE_FRAGMENT
in vec4 vertexColor;
out vec4 FragColor;

void main()
{
    FragColor = vertexColor;
}
#endif
#endif

#ifdef PASS_GIZMO_BILLBOARD
#ifdef STAGE_VERTEX
layout (location = 0) in vec3 aPos;
layout (location = 1) in vec2 aUv;
layout (location = 2) in vec4 aColor;

out vec2 vUv;
out vec4 vColor;

uniform mat4 viewProjection;

void main()
{
    vUv = aUv;
    vColor = aColor;
    gl_Position = viewProjection * vec4(aPos, 1.0);
}
#endif
#ifdef STAGE_FRAGMENT
in vec2 vUv;
in vec4 vColor;
out vec4 FragColor;

uniform sampler2D uIconAtlas;

void main()
{
    vec4 tex = texture(uIconAtlas, vUv);
    if (tex.a < 0.05)
    {
        discard;
    }

    // Keep dark outline halo dark; tint only the bright white icon stroke by the light color.
    float strokeMask = smoothstep(0.35, 0.75, tex.r);
    vec3 rgb = mix(tex.rgb, tex.rgb * vColor.rgb, strokeMask);
    FragColor = vec4(rgb, tex.a * vColor.a);
}
#endif
#endif
