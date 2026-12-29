#version 430 core

#ifdef PASS_STANDARD
#ifdef STAGE_VERTEX
layout (location = 0) in vec3 aPos;

uniform mat4 lightSpaceMatrix;
uniform mat4 model;

void main()
{
    gl_Position = lightSpaceMatrix * model * vec4(aPos,1.0);
}
#endif
#ifdef STAGE_FRAGMENT
void main()
{
    // OpenGL writes depth automatically
    // don't do anything here
}
#endif
#endif

#ifdef PASS_POINT
#ifdef STAGE_VERTEX
layout (location = 0) in vec3 aPos;

uniform mat4 model;
uniform mat4 view;
uniform mat4 projection;

out vec3 FragPos;

void main()
{
    FragPos = vec3(model * vec4(aPos, 1.0));
    gl_Position = projection * view * model * vec4(aPos, 1.0);
}
#endif
#ifdef STAGE_FRAGMENT
out vec4 FragColor;

in vec3 FragPos;

uniform vec3 lightPos;
uniform float farPlane;

void main()
{
    float lightDistance = length(FragPos - lightPos);
    FragColor = vec4(lightDistance / farPlane, 0.0, 0.0, 1.0);
}
#endif
#endif
