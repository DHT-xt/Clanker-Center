#version 450
layout(location = 0) in vec3 position;
layout(location = 1) in vec3 normal;
layout(location = 2) in vec2 uv;
layout(location = 3) in vec4 color;
layout(set = 1, binding = 0) uniform Frame { mat4 viewProjection; mat4 model; mat4 normals; };
layout(location = 0) out vec3 worldPosition;
layout(location = 1) out vec3 worldNormal;
layout(location = 2) out vec2 texcoord;
layout(location = 3) out vec4 tint;
void main() {
    vec4 world = model * vec4(position, 1);
    worldPosition = world.xyz;
    worldNormal = mat3(normals) * normal;
    texcoord = uv;
    tint = color;
    gl_Position = viewProjection * world;
}
