#include "DebugDraw.h"
#include "../../Rendering/Shader.h"
#include <cmath>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

DebugDraw& DebugDraw::Instance() {
    static DebugDraw instance;
    return instance;
}

void DebugDraw::Init() {
    if (mInitialized) return;

    // Create a simple line shader inline (no separate files needed)
    const char* vertSrc = R"(
        #version 430 core
        layout (location = 0) in vec3 aPos;
        layout (location = 1) in vec3 aColor;
        out vec3 vColor;
        uniform mat4 viewProjection;
        void main() {
            vColor = aColor;
            gl_Position = viewProjection * vec4(aPos, 1.0);
        }
    )";

    const char* fragSrc = R"(
        #version 430 core
        in vec3 vColor;
        out vec4 FragColor;
        void main() {
            FragColor = vec4(vColor, 1.0);
        }
    )";

    // Compile shader manually
    GLuint vert = glCreateShader(GL_VERTEX_SHADER);
    glShaderSource(vert, 1, &vertSrc, nullptr);
    glCompileShader(vert);

    GLuint frag = glCreateShader(GL_FRAGMENT_SHADER);
    glShaderSource(frag, 1, &fragSrc, nullptr);
    glCompileShader(frag);

    GLuint program = glCreateProgram();
    glAttachShader(program, vert);
    glAttachShader(program, frag);
    glLinkProgram(program);

    glDeleteShader(vert);
    glDeleteShader(frag);

    // Use a Shader wrapper — we need to create one with the existing ID
    // Since Shader doesn't support this, we'll store the raw program ID
    // and use it directly in Render()
    // Store program in a static Shader object (hacky but avoids changing Shader class)
    mShader = new Shader();
    mShader->ID = program;

    // Create VAO/VBO
    glGenVertexArrays(1, &mVAO);
    glGenBuffers(1, &mVBO);

    glBindVertexArray(mVAO);
    glBindBuffer(GL_ARRAY_BUFFER, mVBO);
    glBufferData(GL_ARRAY_BUFFER, MAX_VERTICES * sizeof(DebugVertex), nullptr, GL_DYNAMIC_DRAW);

    // Position
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(DebugVertex), (void*)0);
    // Color
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, sizeof(DebugVertex), (void*)offsetof(DebugVertex, color));

    glBindVertexArray(0);

    mVertices.reserve(4096);
    mInitialized = true;
}

void DebugDraw::Shutdown() {
    if (!mInitialized) return;
    if (mVAO) glDeleteVertexArrays(1, &mVAO);
    if (mVBO) glDeleteBuffers(1, &mVBO);
    if (mShader) {
        glDeleteProgram(mShader->ID);
        delete mShader;
        mShader = nullptr;
    }
    mVAO = mVBO = 0;
    mInitialized = false;
}

void DebugDraw::Line(const glm::vec3& from, const glm::vec3& to, const glm::vec3& color) {
    if (mVertices.size() + 2 > MAX_VERTICES) return;
    mVertices.push_back({from, color});
    mVertices.push_back({to, color});
}

void DebugDraw::AABB(const glm::vec3& mn, const glm::vec3& mx, const glm::vec3& color) {
    // 12 edges of a box
    glm::vec3 corners[8] = {
        {mn.x, mn.y, mn.z}, {mx.x, mn.y, mn.z},
        {mx.x, mn.y, mx.z}, {mn.x, mn.y, mx.z},
        {mn.x, mx.y, mn.z}, {mx.x, mx.y, mn.z},
        {mx.x, mx.y, mx.z}, {mn.x, mx.y, mx.z},
    };
    // Bottom face
    Line(corners[0], corners[1], color); Line(corners[1], corners[2], color);
    Line(corners[2], corners[3], color); Line(corners[3], corners[0], color);
    // Top face
    Line(corners[4], corners[5], color); Line(corners[5], corners[6], color);
    Line(corners[6], corners[7], color); Line(corners[7], corners[4], color);
    // Verticals
    Line(corners[0], corners[4], color); Line(corners[1], corners[5], color);
    Line(corners[2], corners[6], color); Line(corners[3], corners[7], color);
}

void DebugDraw::Sphere(const glm::vec3& center, float radius, const glm::vec3& color, int segments) {
    float step = static_cast<float>(2.0 * M_PI) / segments;
    for (int i = 0; i < segments; i++) {
        float a0 = i * step;
        float a1 = (i + 1) * step;
        float c0 = std::cos(a0), s0 = std::sin(a0);
        float c1 = std::cos(a1), s1 = std::sin(a1);
        // XY circle
        Line(center + glm::vec3(c0, s0, 0) * radius, center + glm::vec3(c1, s1, 0) * radius, color);
        // XZ circle
        Line(center + glm::vec3(c0, 0, s0) * radius, center + glm::vec3(c1, 0, s1) * radius, color);
        // YZ circle
        Line(center + glm::vec3(0, c0, s0) * radius, center + glm::vec3(0, c1, s1) * radius, color);
    }
}

void DebugDraw::Cross(const glm::vec3& center, float size, const glm::vec3& color) {
    float h = size * 0.5f;
    Line(center - glm::vec3(h, 0, 0), center + glm::vec3(h, 0, 0), glm::vec3(1, 0, 0));
    Line(center - glm::vec3(0, h, 0), center + glm::vec3(0, h, 0), glm::vec3(0, 1, 0));
    Line(center - glm::vec3(0, 0, h), center + glm::vec3(0, 0, h), glm::vec3(0, 0, 1));
}

void DebugDraw::Grid(float spacing, int halfExtent, const glm::vec3& color) {
    float extent = halfExtent * spacing;
    for (int i = -halfExtent; i <= halfExtent; i++) {
        float pos = i * spacing;
        Line(glm::vec3(pos, 0, -extent), glm::vec3(pos, 0, extent), color);
        Line(glm::vec3(-extent, 0, pos), glm::vec3(extent, 0, pos), color);
    }
}

void DebugDraw::Render(const glm::mat4& view, const glm::mat4& projection) {
    if (!mInitialized || !mEnabled || mVertices.empty()) {
        mVertices.clear();
        return;
    }

    // Upload vertices
    size_t count = std::min(mVertices.size(), MAX_VERTICES);
    glBindBuffer(GL_ARRAY_BUFFER, mVBO);
    glBufferSubData(GL_ARRAY_BUFFER, 0, count * sizeof(DebugVertex), mVertices.data());

    // Draw
    glUseProgram(mShader->ID);
    glm::mat4 vp = projection * view;
    GLint vpLoc = glGetUniformLocation(mShader->ID, "viewProjection");
    glUniformMatrix4fv(vpLoc, 1, GL_FALSE, &vp[0][0]);

    glBindVertexArray(mVAO);
    glDisable(GL_DEPTH_TEST);
    glLineWidth(1.5f);
    glDrawArrays(GL_LINES, 0, static_cast<GLsizei>(count));
    glEnable(GL_DEPTH_TEST);
    glBindVertexArray(0);

    mVertices.clear();
}
