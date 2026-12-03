// CyVitryx - world/WorldSpaceUi.h
// Diegetic 3D UI Panel (cockpits, terminals, VR menus) using CySkalyr LWC poses and Ray3f -> local UV raycasting.
// Convention (CySkalyr): +X forward (panel normal), +Y right (panel +U), +Z up (panel -V), left-handed, 1 unit = 1 cm.
// Copyright (c) 2026 MrMybal CyberAlien — MIT License
#pragma once

#include "cyvitryx/core/Types.h"
#include "cyvitryx/input/UiInput.h"

#include <cyskalyr/geom/Plane.h>
#include <cyskalyr/geom/Ray.h>
#include <cyskalyr/linear/Mat4.h>
#include <cyskalyr/linear/Quat.h>
#include <cyskalyr/linear/RigidTransform.h>
#include <cyskalyr/lwc/WorldRigidTransform.h>

namespace cyvitryx {

struct WorldUiRayHit {
    bool hit = false;
    f32 distance = 0.0f;            // along the normalized ray direction (cm)
    Vec2 uv{0.0f, 0.0f};            // [0..1] x [0..1], (0,0) = top-left, (1,1) = bottom-right
    Vec2 pixelPos{0.0f, 0.0f};      // logical UI pixel coordinates
    cyskalyr::Vec3 localPoint{};    // hit point in panel local frame (cm)
    cyskalyr::DVec3 worldPoint{};   // hit point in f64 world space (cm)
    cyskalyr::Vec3 worldNormal{};   // panel front normal in world space
    bool frontFace = true;
};

struct WorldSpacePanelDesc {
    cyskalyr::WorldRigidTransform worldPose{}; // f64 position (cm) + f32 Quat orientation
    f32 widthCm = 80.0f;                       // physical panel width in centimeters
    f32 heightCm = 45.0f;                      // physical panel height in centimeters
    f32 pixelWidth = 1280.0f;                  // logical UI resolution width
    f32 pixelHeight = 720.0f;                  // logical UI resolution height
    bool twoSided = false;                     // allow hitting from back face
    f32 maxInteractionDistanceCm = 500.0f;     // max ray interaction distance
};

class WorldSpacePanel {
public:
    WorldSpacePanel() = default;
    explicit WorldSpacePanel(const WorldSpacePanelDesc& desc) noexcept : desc_(desc) {}

    void setDesc(const WorldSpacePanelDesc& desc) noexcept { desc_ = desc; }
    [[nodiscard]] const WorldSpacePanelDesc& desc() const noexcept { return desc_; }

    void setWorldPose(const cyskalyr::WorldRigidTransform& pose) noexcept { desc_.worldPose = pose; }
    [[nodiscard]] const cyskalyr::WorldRigidTransform& worldPose() const noexcept { return desc_.worldPose; }

    // Camera-relative f32 raycast (preferred for rendering/picking precision around floating origin).
    // Panel pose is converted to camera-relative using `cameraOrigin`. The ray direction need not be normalized;
    // zero / non-finite rays (NaN, Inf) never report a hit.
    [[nodiscard]] bool raycastCameraRelative(const cyskalyr::Ray& cameraRelativeRay,
                                             const cyskalyr::DVec3& cameraOrigin,
                                             WorldUiRayHit& outHit) const noexcept;

    // Direct f64 world-space raycast (using CySkalyr DRay & widened DRigidTransform).
    [[nodiscard]] bool raycastWorld(const cyskalyr::DRay& worldRay, WorldUiRayHit& outHit) const noexcept;

    // Convenience: direct f32 raycast assuming world origin = (0,0,0).
    [[nodiscard]] bool raycast(const cyskalyr::Ray& ray, WorldUiRayHit& outHit) const noexcept {
        return raycastCameraRelative(ray, cyskalyr::DVec3::zero(), outHit);
    }

    // Projects normalized UV (0..1, top-left origin) to a 3D f64 world position (cm).
    [[nodiscard]] cyskalyr::DVec3 uvToWorldPoint(Vec2 uv) const noexcept;

    // Computes camera-relative model matrix (4x4, cm) for rendering this diegetic quad in Cyveyl.
    [[nodiscard]] cyskalyr::Mat4 cameraRelativeModelMatrix(const cyskalyr::DVec3& cameraOrigin) const noexcept;

    // Converts a valid ray hit into a standard UiInputEvent::pointerMove / pointerDown / pointerUp.
    [[nodiscard]] static UiInputEvent makePointerEvent(const WorldUiRayHit& hit, UiInputEventKind kind,
                                                       u8 button = 0) noexcept;

private:
    WorldSpacePanelDesc desc_{};
};

} // namespace cyvitryx
