#include "TransformGizmo.h"
#include "DebugDraw.h"
#include "../../Core/Camera.h"
#include <glm/gtc/matrix_transform.hpp>
#include <cmath>
#include <algorithm>
#include <iostream>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

TransformGizmo& TransformGizmo::Instance() {
    static TransformGizmo instance;
    return instance;
}

void TransformGizmo::SetTarget(ecs::Entity entity, const glm::vec3& pos,
                                const glm::quat& rot, const glm::vec3& scale) {
    mTarget = entity;
    mPosition = pos;
    mRotation = rot;
    mScale = scale;
}

// ─── Drawing Helpers ─────────────────────────────────────────────────────────

static void BuildPerp(const glm::vec3& dir, glm::vec3& perp1, glm::vec3& perp2) {
    if (std::abs(dir.y) < 0.99f)
        perp1 = glm::normalize(glm::cross(dir, glm::vec3(0, 1, 0)));
    else
        perp1 = glm::normalize(glm::cross(dir, glm::vec3(1, 0, 0)));
    perp2 = glm::cross(dir, perp1);
}

// Translate: thick shaft + solid cone arrowhead
static void DrawTranslateAxis(const glm::vec3& origin, const glm::vec3& axisDir,
                               float len, const glm::vec3& color, bool active, bool hovered) {
    auto& dd = DebugDraw::Instance();
    glm::vec3 c = active ? glm::vec3(1.0f, 1.0f, 0.0f) : (hovered ? glm::mix(color, glm::vec3(1.0f), 0.4f) : color);

    glm::vec3 tip = origin + axisDir * len;
    float coneLen = len * 0.2f;
    float coneRadius = len * 0.06f;
    glm::vec3 coneBase = tip - axisDir * coneLen;

    // Shaft (double line for thickness)
    glm::vec3 p1, p2;
    BuildPerp(axisDir, p1, p2);
    float thickness = len * 0.012f;
    dd.Line(origin, coneBase, c);
    dd.Line(origin + p1 * thickness, coneBase + p1 * thickness, c);
    dd.Line(origin - p1 * thickness, coneBase - p1 * thickness, c);
    dd.Line(origin + p2 * thickness, coneBase + p2 * thickness, c);
    dd.Line(origin - p2 * thickness, coneBase - p2 * thickness, c);

    // Cone arrowhead (8-segment wireframe cone)
    const int coneSegs = 8;
    float step = static_cast<float>(2.0 * M_PI) / coneSegs;
    for (int i = 0; i < coneSegs; i++) {
        float a0 = i * step;
        float a1 = (i + 1) * step;
        glm::vec3 r0 = coneBase + (p1 * std::cos(a0) + p2 * std::sin(a0)) * coneRadius;
        glm::vec3 r1 = coneBase + (p1 * std::cos(a1) + p2 * std::sin(a1)) * coneRadius;
        dd.Line(r0, r1, c);     // base ring
        dd.Line(tip, r0, c);    // tip to base
    }
}

// Rotate: smooth circle with thicker active arc
static void DrawRotateAxis(const glm::vec3& center, const glm::vec3& normal,
                            float radius, const glm::vec3& color, bool active, bool hovered) {
    auto& dd = DebugDraw::Instance();
    glm::vec3 c = active ? glm::vec3(1.0f, 1.0f, 0.0f) : (hovered ? glm::mix(color, glm::vec3(1.0f), 0.4f) : color);

    glm::vec3 tangent, bitangent;
    BuildPerp(normal, tangent, bitangent);

    const int segments = 48;
    float step = static_cast<float>(2.0 * M_PI) / segments;
    float thickness = radius * 0.015f;

    for (int i = 0; i < segments; i++) {
        float a0 = i * step;
        float a1 = (i + 1) * step;
        glm::vec3 p0 = center + (tangent * std::cos(a0) + bitangent * std::sin(a0)) * radius;
        glm::vec3 p1 = center + (tangent * std::cos(a1) + bitangent * std::sin(a1)) * radius;
        dd.Line(p0, p1, c);

        // Double line for visual thickness
        glm::vec3 offset = normal * thickness;
        dd.Line(p0 + offset, p1 + offset, c);
    }
}

// Scale: shaft + wireframe cube at tip
static void DrawScaleAxis(const glm::vec3& origin, const glm::vec3& axisDir,
                           float len, const glm::vec3& color, bool active, bool hovered) {
    auto& dd = DebugDraw::Instance();
    glm::vec3 c = active ? glm::vec3(1.0f, 1.0f, 0.0f) : (hovered ? glm::mix(color, glm::vec3(1.0f), 0.4f) : color);

    glm::vec3 tip = origin + axisDir * len;

    // Shaft (with thickness)
    glm::vec3 p1, p2;
    BuildPerp(axisDir, p1, p2);
    float thickness = len * 0.012f;
    dd.Line(origin, tip, c);
    dd.Line(origin + p1 * thickness, tip + p1 * thickness, c);
    dd.Line(origin - p1 * thickness, tip - p1 * thickness, c);

    // Wireframe cube at tip
    float s = len * 0.07f;
    glm::vec3 corners[8] = {
        tip + (-p1 - p2 - axisDir) * s, tip + ( p1 - p2 - axisDir) * s,
        tip + ( p1 + p2 - axisDir) * s, tip + (-p1 + p2 - axisDir) * s,
        tip + (-p1 - p2 + axisDir) * s, tip + ( p1 - p2 + axisDir) * s,
        tip + ( p1 + p2 + axisDir) * s, tip + (-p1 + p2 + axisDir) * s,
    };
    // Bottom face
    dd.Line(corners[0], corners[1], c); dd.Line(corners[1], corners[2], c);
    dd.Line(corners[2], corners[3], c); dd.Line(corners[3], corners[0], c);
    // Top face
    dd.Line(corners[4], corners[5], c); dd.Line(corners[5], corners[6], c);
    dd.Line(corners[6], corners[7], c); dd.Line(corners[7], corners[4], c);
    // Verticals
    dd.Line(corners[0], corners[4], c); dd.Line(corners[1], corners[5], c);
    dd.Line(corners[2], corners[6], c); dd.Line(corners[3], corners[7], c);
}

// Center dot: small wireframe diamond at the gizmo origin
static void DrawCenterDot(const glm::vec3& pos, float size, const glm::vec3& color) {
    auto& dd = DebugDraw::Instance();
    glm::vec3 px = glm::vec3(size, 0, 0);
    glm::vec3 py = glm::vec3(0, size, 0);
    glm::vec3 pz = glm::vec3(0, 0, size);
    // Diamond (octahedron wireframe)
    dd.Line(pos + px, pos + py, color); dd.Line(pos + py, pos - px, color);
    dd.Line(pos - px, pos - py, color); dd.Line(pos - py, pos + px, color);
    dd.Line(pos + pz, pos + py, color); dd.Line(pos + py, pos - pz, color);
    dd.Line(pos - pz, pos - py, color); dd.Line(pos - py, pos + pz, color);
    dd.Line(pos + px, pos + pz, color); dd.Line(pos + pz, pos - px, color);
    dd.Line(pos - px, pos - pz, color); dd.Line(pos - pz, pos + px, color);
}

// ─── Main Draw ───────────────────────────────────────────────────────────────

void TransformGizmo::Draw(const Camera& camera) {
    if (!HasTarget() || !DebugDraw::Instance().IsEnabled()) return;

    // Consistent screen-space size regardless of camera distance
    float dist = glm::length(camera.Position - mPosition);
    float handleLen = HANDLE_LENGTH * dist * 0.08f;
    handleLen = std::clamp(handleLen, 0.3f, 5.0f);

    bool xActive = (mActiveAxis == Axis::X && mDragging);
    bool yActive = (mActiveAxis == Axis::Y && mDragging);
    bool zActive = (mActiveAxis == Axis::Z && mDragging);

    // Dim inactive axes slightly when one is being dragged
    glm::vec3 xColor = mDragging && !xActive ? glm::vec3(0.4f, 0.0f, 0.0f) : glm::vec3(0.9f, 0.2f, 0.2f);
    glm::vec3 yColor = mDragging && !yActive ? glm::vec3(0.0f, 0.4f, 0.0f) : glm::vec3(0.2f, 0.9f, 0.2f);
    glm::vec3 zColor = mDragging && !zActive ? glm::vec3(0.0f, 0.0f, 0.4f) : glm::vec3(0.2f, 0.4f, 0.9f);

    // Center diamond
    DrawCenterDot(mPosition, handleLen * 0.06f, glm::vec3(0.9f));

    switch (mMode) {
        case Mode::Translate:
            DrawTranslateAxis(mPosition, glm::vec3(1, 0, 0), handleLen, xColor, xActive, false);
            DrawTranslateAxis(mPosition, glm::vec3(0, 1, 0), handleLen, yColor, yActive, false);
            DrawTranslateAxis(mPosition, glm::vec3(0, 0, 1), handleLen, zColor, zActive, false);
            break;
        case Mode::Rotate:
            DrawRotateAxis(mPosition, glm::vec3(1, 0, 0), handleLen * 0.8f, xColor, xActive, false);
            DrawRotateAxis(mPosition, glm::vec3(0, 1, 0), handleLen * 0.8f, yColor, yActive, false);
            DrawRotateAxis(mPosition, glm::vec3(0, 0, 1), handleLen * 0.8f, zColor, zActive, false);
            break;
        case Mode::Scale:
            DrawScaleAxis(mPosition, glm::vec3(1, 0, 0), handleLen, xColor, xActive, false);
            DrawScaleAxis(mPosition, glm::vec3(0, 1, 0), handleLen, yColor, yActive, false);
            DrawScaleAxis(mPosition, glm::vec3(0, 0, 1), handleLen, zColor, zActive, false);
            break;
    }
}

// ─── Interaction ────────────────────────────────────────────────────────────

TransformGizmo::Ray TransformGizmo::ScreenToRay(float mx, float my, int vpW, int vpH,
                                                  const Camera& camera) const {
    float ndcX = (2.0f * mx) / static_cast<float>(vpW) - 1.0f;
    float ndcY = 1.0f - (2.0f * my) / static_cast<float>(vpH);

    glm::mat4 proj = glm::perspective(glm::radians(camera.Zoom),
        static_cast<float>(vpW) / vpH, 0.1f, 1000.0f);
    glm::mat4 view = const_cast<Camera&>(camera).GetViewMatrix();
    glm::mat4 invVP = glm::inverse(proj * view);

    glm::vec4 nearPt = invVP * glm::vec4(ndcX, ndcY, -1.0f, 1.0f);
    glm::vec4 farPt  = invVP * glm::vec4(ndcX, ndcY,  1.0f, 1.0f);
    nearPt /= nearPt.w;
    farPt  /= farPt.w;

    Ray r;
    r.origin = glm::vec3(nearPt);
    r.direction = glm::normalize(glm::vec3(farPt) - r.origin);
    return r;
}

float TransformGizmo::RayAxisDistance(const Ray& ray, const glm::vec3& axisOrigin,
                                      const glm::vec3& axisDir, float axisLen) const {
    // Closest approach between ray and axis line segment
    glm::vec3 w0 = ray.origin - axisOrigin;
    float a = glm::dot(ray.direction, ray.direction);
    float b = glm::dot(ray.direction, axisDir);
    float c = glm::dot(axisDir, axisDir);
    float d = glm::dot(ray.direction, w0);
    float e = glm::dot(axisDir, w0);

    float denom = a * c - b * b;
    if (std::abs(denom) < 1e-6f) return 1e30f;

    float tAxis = (a * e - b * d) / denom;
    tAxis = std::clamp(tAxis, 0.0f, axisLen);

    // t1 = (b * t2 - d) / a  (from closest-point-on-two-lines formula)
    float tRay = (b * tAxis - d) / a;
    if (tRay < 0.0f) tRay = 0.0f;

    glm::vec3 closestOnRay = ray.origin + ray.direction * tRay;
    glm::vec3 closestOnAxis = axisOrigin + axisDir * tAxis;

    return glm::length(closestOnRay - closestOnAxis);
}

bool TransformGizmo::OnMouseDown(float mouseX, float mouseY, int vpW, int vpH,
                                  const Camera& camera) {
    if (!HasTarget()) return false;

    Ray ray = ScreenToRay(mouseX, mouseY, vpW, vpH, camera);

    float dist = glm::length(camera.Position - mPosition);
    float handleLen = HANDLE_LENGTH * dist * 0.08f;
    handleLen = std::clamp(handleLen, 0.3f, 5.0f);

    // Threshold scales with handle size (30% of handle length = easy to click)
    float threshold = handleLen * 0.3f;
    threshold = std::clamp(threshold, 0.15f, 1.5f);

    // Test each axis
    float distX = RayAxisDistance(ray, mPosition, glm::vec3(1, 0, 0), handleLen);
    float distY = RayAxisDistance(ray, mPosition, glm::vec3(0, 1, 0), handleLen);
    float distZ = RayAxisDistance(ray, mPosition, glm::vec3(0, 0, 1), handleLen);

    // For rotation, use distance to the ring instead
    if (mMode == Mode::Rotate) {
        float ringRadius = handleLen * 0.8f;
        // Distance from ray to ring — approximate as distance to center plane
        auto ringDist = [&](const glm::vec3& normal) -> float {
            // Find where ray intersects the plane
            float denom = glm::dot(ray.direction, normal);
            if (std::abs(denom) < 1e-6f) return 1e30f;
            float t = glm::dot(mPosition - ray.origin, normal) / denom;
            if (t < 0.0f) return 1e30f;
            glm::vec3 hitPoint = ray.origin + ray.direction * t;
            float distFromCenter = glm::length(hitPoint - mPosition);
            return std::abs(distFromCenter - ringRadius);
        };
        distX = ringDist(glm::vec3(1, 0, 0));
        distY = ringDist(glm::vec3(0, 1, 0));
        distZ = ringDist(glm::vec3(0, 0, 1));
    }

    // Find closest axis within threshold
    mActiveAxis = Axis::None;
    float bestDist = threshold;

    if (distX < bestDist) { bestDist = distX; mActiveAxis = Axis::X; }
    if (distY < bestDist) { bestDist = distY; mActiveAxis = Axis::Y; }
    if (distZ < bestDist) { bestDist = distZ; mActiveAxis = Axis::Z; }

    if (mActiveAxis == Axis::None) return false;

    mDragging = true;
    mDragStartPos = mPosition;
    mDragStartRot = mRotation;
    mDragStartScale = mScale;
    mDragStartProjection = ProjectOnAxis(ray, GetAxisVector());

    // For rotation: compute starting angle
    if (mMode == Mode::Rotate) {
        glm::vec3 normal = GetAxisVector();
        float denom = glm::dot(ray.direction, normal);
        if (std::abs(denom) > 1e-6f) {
            float t = glm::dot(mPosition - ray.origin, normal) / denom;
            glm::vec3 hitPoint = ray.origin + ray.direction * t;
            glm::vec3 dir = glm::normalize(hitPoint - mPosition);
            // Compute angle in the plane
            glm::vec3 tangent, bitangent;
            if (std::abs(normal.y) < 0.99f) {
                tangent = glm::normalize(glm::cross(normal, glm::vec3(0, 1, 0)));
            } else {
                tangent = glm::normalize(glm::cross(normal, glm::vec3(1, 0, 0)));
            }
            bitangent = glm::cross(normal, tangent);
            mDragStartAngle = std::atan2(glm::dot(dir, bitangent), glm::dot(dir, tangent));
        }
    }

    return true;
}

float TransformGizmo::ProjectOnAxis(const Ray& ray, const glm::vec3& axisDir) const {
    // Project the ray onto the axis through the DRAG START position (fixed reference)
    glm::vec3 w0 = ray.origin - mDragStartPos;
    float a = glm::dot(ray.direction, ray.direction);
    float b = glm::dot(ray.direction, axisDir);
    float c = glm::dot(axisDir, axisDir);
    float d = glm::dot(ray.direction, w0);
    float e = glm::dot(axisDir, w0);

    float denom = a * c - b * b;
    if (std::abs(denom) < 1e-6f) return 0.0f;

    return (a * e - b * d) / denom;
}

void TransformGizmo::OnMouseDrag(float mouseX, float mouseY, int vpW, int vpH,
                                  const Camera& camera) {
    if (!mDragging || mActiveAxis == Axis::None) return;

    Ray ray = ScreenToRay(mouseX, mouseY, vpW, vpH, camera);
    glm::vec3 axisDir = GetAxisVector();

    switch (mMode) {
        case Mode::Translate: {
            float currentProj = ProjectOnAxis(ray, axisDir);
            float delta = currentProj - mDragStartProjection;
            mPosition = mDragStartPos + axisDir * delta;
            break;
        }
        case Mode::Rotate: {
            glm::vec3 normal = axisDir;
            float denom = glm::dot(ray.direction, normal);
            if (std::abs(denom) < 1e-6f) break;
            float t = glm::dot(mPosition - ray.origin, normal) / denom;
            glm::vec3 hitPoint = ray.origin + ray.direction * t;
            glm::vec3 dir = hitPoint - mPosition;
            if (glm::length(dir) < 1e-4f) break;
            dir = glm::normalize(dir);

            glm::vec3 tangent, bitangent;
            if (std::abs(normal.y) < 0.99f) {
                tangent = glm::normalize(glm::cross(normal, glm::vec3(0, 1, 0)));
            } else {
                tangent = glm::normalize(glm::cross(normal, glm::vec3(1, 0, 0)));
            }
            bitangent = glm::cross(normal, tangent);

            float currentAngle = std::atan2(glm::dot(dir, bitangent), glm::dot(dir, tangent));
            float deltaAngle = currentAngle - mDragStartAngle;

            mRotation = glm::angleAxis(deltaAngle, normal) * mDragStartRot;
            break;
        }
        case Mode::Scale: {
            float currentProj = ProjectOnAxis(ray, axisDir);
            float delta = currentProj - mDragStartProjection;
            float scaleFactor = 1.0f + delta * 0.5f;
            scaleFactor = std::clamp(scaleFactor, 0.01f, 100.0f);

            mScale = mDragStartScale;
            if (mActiveAxis == Axis::X) mScale.x = mDragStartScale.x * scaleFactor;
            if (mActiveAxis == Axis::Y) mScale.y = mDragStartScale.y * scaleFactor;
            if (mActiveAxis == Axis::Z) mScale.z = mDragStartScale.z * scaleFactor;
            break;
        }
    }
}

void TransformGizmo::OnMouseUp() {
    mDragging = false;
    mActiveAxis = Axis::None;
}
