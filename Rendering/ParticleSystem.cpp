#include "ParticleSystem.h"
#include "Shader.h"
#include <glm/gtc/matrix_transform.hpp>
#include <iostream>
#include <cstdlib>
#include <cmath>

// Random float in [0, 1]
static float RandF() {
    return static_cast<float>(rand()) / static_cast<float>(RAND_MAX);
}

// Random float in [min, max]
static float RandRange(float mn, float mx) {
    return mn + RandF() * (mx - mn);
}

// Random direction within a cone around `dir` with half-angle `spread`
static glm::vec3 RandConeDirection(const glm::vec3& dir, float spread) {
    glm::vec3 d = glm::normalize(dir);

    // Build orthonormal basis
    glm::vec3 up = (std::abs(d.y) < 0.99f) ? glm::vec3(0, 1, 0) : glm::vec3(1, 0, 0);
    glm::vec3 right = glm::normalize(glm::cross(up, d));
    up = glm::cross(d, right);

    // Random angle within cone
    float angle = RandF() * spread;
    float phi = RandF() * 6.28318530718f;

    float sinA = std::sin(angle);
    return glm::normalize(d * std::cos(angle) + right * sinA * std::cos(phi) + up * sinA * std::sin(phi));
}

ParticleSystem::~ParticleSystem() {
    Cleanup();
}

void ParticleSystem::Init(int maxTotalParticles) {
    mMaxParticles = maxTotalParticles;

    // Create SSBO with all particles initialized to dead
    std::vector<GPUParticle> initial(mMaxParticles);
    for (auto& p : initial) {
        p.position = glm::vec4(0.0f, 0.0f, 0.0f, 0.0f);
        p.velocity = glm::vec4(0.0f, 0.0f, 0.0f, 0.0f);
        p.color = glm::vec4(0.0f, 0.0f, 0.0f, 0.0f);
        p.params = glm::vec4(0.0f, 0.0f, 0.0f, 0.0f); // w=0 means dead
        p.extra = glm::vec4(0.0f, 0.0f, 0.0f, 0.0f);
    }

    glGenBuffers(1, &mParticleSSBO);
    glBindBuffer(GL_SHADER_STORAGE_BUFFER, mParticleSSBO);
    glBufferData(GL_SHADER_STORAGE_BUFFER, mMaxParticles * sizeof(GPUParticle),
                 initial.data(), GL_DYNAMIC_DRAW);
    glBindBuffer(GL_SHADER_STORAGE_BUFFER, 0);

    // Create empty VAO for instanced rendering (vertices come from gl_VertexID)
    glGenVertexArrays(1, &mQuadVAO);

    // Load shaders
    mComputeShader = new Shader("Shaders/particle_update.comp");
    mRenderShader = new Shader("Shaders/particle.vert", "Shaders/particle.frag");

    std::cout << "ParticleSystem: Initialized with max " << mMaxParticles << " particles." << std::endl;
}

int ParticleSystem::AddEmitter(const ecs::ParticleEmitterConfig& config) {
    if (mAllocatedParticles + config.maxParticles > mMaxParticles) {
        std::cerr << "ParticleSystem: Not enough particle slots! ("
                  << mAllocatedParticles << "/" << mMaxParticles << ")" << std::endl;
        return -1;
    }

    EmitterState state;
    state.config = config;
    state.particleOffset = mAllocatedParticles;
    state.particleCount = config.maxParticles;
    state.emitAccumulator = 0.0f;
    state.active = true;

    mAllocatedParticles += config.maxParticles;

    int id = static_cast<int>(mEmitters.size());
    mEmitters.push_back(state);
    return id;
}

void ParticleSystem::RemoveEmitter(int emitterID) {
    if (emitterID < 0 || emitterID >= static_cast<int>(mEmitters.size())) return;
    mEmitters[emitterID].active = false;

    // Zero out this emitter's particles on GPU
    glBindBuffer(GL_SHADER_STORAGE_BUFFER, mParticleSSBO);
    std::vector<GPUParticle> dead(mEmitters[emitterID].particleCount);
    glBufferSubData(GL_SHADER_STORAGE_BUFFER,
                    mEmitters[emitterID].particleOffset * sizeof(GPUParticle),
                    dead.size() * sizeof(GPUParticle), dead.data());
    glBindBuffer(GL_SHADER_STORAGE_BUFFER, 0);
}

void ParticleSystem::SetEmitterPosition(int emitterID, const glm::vec3& pos) {
    if (emitterID < 0 || emitterID >= static_cast<int>(mEmitters.size())) return;
    mEmitters[emitterID].position = pos;
}

void ParticleSystem::EmitParticles(EmitterState& emitter, float deltaTime) {
    if (!emitter.active) return;

    auto& cfg = emitter.config;
    emitter.emitAccumulator += cfg.emitRate * deltaTime;
    int toEmit = static_cast<int>(emitter.emitAccumulator);
    if (toEmit <= 0) return;
    emitter.emitAccumulator -= static_cast<float>(toEmit);

    // Map the emitter's particle range
    glBindBuffer(GL_SHADER_STORAGE_BUFFER, mParticleSSBO);
    GPUParticle* particles = static_cast<GPUParticle*>(
        glMapBufferRange(GL_SHADER_STORAGE_BUFFER,
                         emitter.particleOffset * sizeof(GPUParticle),
                         emitter.particleCount * sizeof(GPUParticle),
                         GL_MAP_READ_BIT | GL_MAP_WRITE_BIT));

    if (!particles) {
        glBindBuffer(GL_SHADER_STORAGE_BUFFER, 0);
        return;
    }

    int emitted = 0;
    for (int i = 0; i < emitter.particleCount && emitted < toEmit; i++) {
        if (particles[i].params.w > 0.5f) continue; // still alive, skip

        glm::vec3 dir = RandConeDirection(cfg.direction, cfg.spread);
        float speed = RandRange(cfg.minSpeed, cfg.maxSpeed);
        float lifetime = RandRange(cfg.minLifetime, cfg.maxLifetime);

        glm::vec3 pos = emitter.position;
        particles[i].position = glm::vec4(pos.x, pos.y, pos.z, cfg.startSize);
        glm::vec3 vel = dir * speed;
        particles[i].velocity = glm::vec4(vel.x, vel.y, vel.z, lifetime);
        particles[i].color = cfg.startColor;
        particles[i].params = glm::vec4(lifetime, cfg.startSize, cfg.endSize, 1.0f);
        particles[i].extra = glm::vec4(cfg.gravity.x, cfg.gravity.y, cfg.gravity.z, 0.0f);

        emitted++;
    }

    glUnmapBuffer(GL_SHADER_STORAGE_BUFFER);
    glBindBuffer(GL_SHADER_STORAGE_BUFFER, 0);
}

void ParticleSystem::Update(float deltaTime) {
    // Emit new particles from active emitters
    for (auto& emitter : mEmitters) {
        EmitParticles(emitter, deltaTime);
    }

    if (mAllocatedParticles == 0) return;

    // Dispatch compute shader to update all particles
    mComputeShader->Use();
    mComputeShader->SetFloat("uDeltaTime", deltaTime);

    glBindBufferBase(GL_SHADER_STORAGE_BUFFER, 0, mParticleSSBO);

    int groups = (mAllocatedParticles + 255) / 256;
    glDispatchCompute(groups, 1, 1);
    glMemoryBarrier(GL_SHADER_STORAGE_BARRIER_BIT | GL_VERTEX_ATTRIB_ARRAY_BARRIER_BIT);
}

void ParticleSystem::Render(const glm::mat4& view, const glm::mat4& projection,
                             const glm::vec3& cameraPos) {
    if (mAllocatedParticles == 0) return;

    mRenderShader->Use();
    mRenderShader->SetMat4("uView", view);
    mRenderShader->SetMat4("uProjection", projection);

    // Extract camera right and up from view matrix for billboarding
    glm::vec3 right = glm::vec3(view[0][0], view[1][0], view[2][0]);
    glm::vec3 up = glm::vec3(view[0][1], view[1][1], view[2][1]);
    mRenderShader->SetVec3("uCameraRight", right);
    mRenderShader->SetVec3("uCameraUp", up);

    glBindBufferBase(GL_SHADER_STORAGE_BUFFER, 0, mParticleSSBO);
    glBindVertexArray(mQuadVAO);
    glDrawArraysInstanced(GL_TRIANGLE_STRIP, 0, 4, mAllocatedParticles);
    glBindVertexArray(0);
}

void ParticleSystem::Cleanup() {
    if (mParticleSSBO) { glDeleteBuffers(1, &mParticleSSBO); mParticleSSBO = 0; }
    if (mQuadVAO) { glDeleteVertexArrays(1, &mQuadVAO); mQuadVAO = 0; }
    delete mComputeShader; mComputeShader = nullptr;
    delete mRenderShader; mRenderShader = nullptr;
    mEmitters.clear();
    mAllocatedParticles = 0;
}
