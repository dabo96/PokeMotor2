#pragma once
#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>
#include "../ECS/Entity.h"

class Camera;

class TransformGizmo {
public:
    enum class Mode { Translate, Rotate, Scale };
    enum class Axis { None, X, Y, Z };

    static TransformGizmo& Instance();

    // Set/get the active transform mode (W/E/R keys)
    void SetMode(Mode mode) { mMode = mode; }
    Mode GetMode() const { return mMode; }

    // Target entity
    void SetTarget(ecs::Entity entity, const glm::vec3& pos, const glm::quat& rot, const glm::vec3& scale);
    void ClearTarget() { mTarget = ecs::NULL_ENTITY; mDragging = false; }
    ecs::Entity GetTarget() const { return mTarget; }
    bool HasTarget() const { return mTarget != ecs::NULL_ENTITY; }

    // Draw the gizmo handles using DebugDraw
    void Draw(const Camera& camera);

    // Interaction — returns true if gizmo consumed the click
    bool OnMouseDown(float mouseX, float mouseY, int viewportW, int viewportH,
                     const Camera& camera);
    void OnMouseDrag(float mouseX, float mouseY, int viewportW, int viewportH,
                     const Camera& camera);
    void OnMouseUp();

    bool IsDragging() const { return mDragging; }

    // Get current transformed values (read after drag)
    const glm::vec3& GetPosition() const { return mPosition; }
    const glm::quat& GetRotation() const { return mRotation; }
    const glm::vec3& GetScale() const { return mScale; }

private:
    TransformGizmo() = default;

    // Ray from screen coordinates
    struct Ray { glm::vec3 origin, direction; };
    Ray ScreenToRay(float mx, float my, int vpW, int vpH, const Camera& camera) const;

    // Closest point on ray to a line segment (for axis picking)
    float RayAxisDistance(const Ray& ray, const glm::vec3& axisOrigin, const glm::vec3& axisDir, float axisLen) const;

    // Project mouse movement onto an axis for translation/scale
    float ProjectOnAxis(const Ray& ray, const glm::vec3& axisDir) const;

    ecs::Entity mTarget = ecs::NULL_ENTITY;
    Mode mMode = Mode::Translate;
    Axis mActiveAxis = Axis::None;
    bool mDragging = false;

    glm::vec3 mPosition{0.0f};
    glm::quat mRotation{1, 0, 0, 0};
    glm::vec3 mScale{1.0f};

    // Drag start state
    glm::vec3 mDragStartPos{0.0f};
    glm::quat mDragStartRot{1, 0, 0, 0};
    glm::vec3 mDragStartScale{1.0f};
    float mDragStartProjection = 0.0f;
    float mDragStartAngle = 0.0f;

    glm::vec3 GetAxisVector() const {
        switch (mActiveAxis) {
            case Axis::X: return glm::vec3(1, 0, 0);
            case Axis::Y: return glm::vec3(0, 1, 0);
            case Axis::Z: return glm::vec3(0, 0, 1);
            default: return glm::vec3(0);
        }
    }

    // Handle sizing
    static constexpr float HANDLE_LENGTH = 1.5f;
    static constexpr float PICK_THRESHOLD = 0.15f;
};
