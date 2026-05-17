#version 460 core

struct Particle {
    vec4 position;   // xyz = pos, w = size
    vec4 velocity;   // xyz = vel, w = lifetime remaining
    vec4 color;      // rgba
    vec4 params;     // x = maxLifetime, y = startSize, z = endSize, w = alive
    vec4 extra;      // xyz = gravity, w = unused
};

layout(std430, binding = 0) buffer ParticleBuffer {
    Particle particles[];
};

uniform mat4 uView;
uniform mat4 uProjection;
uniform vec3 uCameraRight;
uniform vec3 uCameraUp;

out vec2 vTexCoord;
out vec4 vColor;

const vec2 QUAD[4] = vec2[4](
    vec2(-0.5, -0.5),
    vec2( 0.5, -0.5),
    vec2(-0.5,  0.5),
    vec2( 0.5,  0.5)
);

void main() {
    Particle p = particles[gl_InstanceID];

    // Kill dead particles (degenerate triangle)
    if (p.params.w < 0.5) {
        gl_Position = vec4(0.0);
        vTexCoord = vec2(0.0);
        vColor = vec4(0.0);
        return;
    }

    vec2 corner = QUAD[gl_VertexID];
    float size = p.position.w;

    vec3 worldPos = p.position.xyz
                  + uCameraRight * corner.x * size
                  + uCameraUp * corner.y * size;

    gl_Position = uProjection * uView * vec4(worldPos, 1.0);
    vTexCoord = corner + 0.5;
    vColor = p.color;
}
