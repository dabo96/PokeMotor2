#pragma once
#include <glad/glad.h>
#include <glm/glm.hpp>
#include <vector>
#include "../Core/ECS/CommonComponents.h"

class Shader;

// GPU-side particle (matches GLSL layout, std430)
struct GPUParticle {
    glm::vec4 position;   // xyz = pos, w = size
    glm::vec4 velocity;   // xyz = vel, w = lifetime remaining
    glm::vec4 color;      // rgba
    glm::vec4 params;     // x = maxLifetime, y = startSize, z = endSize, w = alive (1/0)
    glm::vec4 extra;      // xyz = gravity, w = unused
};

class ParticleSystem {
public:
    ParticleSystem() = default;
    ~ParticleSystem();

    void Init(int maxTotalParticles = 65536);

    int AddEmitter(const ecs::ParticleEmitterConfig& config);
    void RemoveEmitter(int emitterID);
    void SetEmitterPosition(int emitterID, const glm::vec3& pos);

    void Update(float deltaTime);
    void Render(const glm::mat4& view, const glm::mat4& projection,
                const glm::vec3& cameraPos);

private:
    struct EmitterState {
        ecs::ParticleEmitterConfig config;
        glm::vec3 position{0.0f};
        int particleOffset = 0;
        int particleCount = 0;
        float emitAccumulator = 0.0f;
        bool active = true;
    };

    GLuint mParticleSSBO = 0;
    GLuint mQuadVAO = 0;

    Shader* mComputeShader = nullptr;
    Shader* mRenderShader = nullptr;

    std::vector<EmitterState> mEmitters;
    int mMaxParticles = 65536;
    int mAllocatedParticles = 0;

    void EmitParticles(EmitterState& emitter, float deltaTime);
    void Cleanup();
};
