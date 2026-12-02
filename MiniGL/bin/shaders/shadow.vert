#version 460

layout(location = 0) in vec3 iPos;

uniform mat4 modelMatrix = mat4(1.0);
uniform mat4 lightSpaceMatrix;

void main() {
    gl_Position = lightSpaceMatrix * modelMatrix * vec4(iPos, 1.0);
}
