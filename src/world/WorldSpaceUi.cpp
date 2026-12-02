// CyVitryx - src/world/WorldSpaceUi.cpp
// Copyright (c) 2026 MrMybal CyberAlien — MIT License
#include "cyvitryx/world/WorldSpaceUi.h"

#include <cyskalyr/core/Math.h>
#include <cyskalyr/core/Scalar.h>

namespace cyvitryx {

bool WorldSpacePanel::raycastCameraRelative(const cyskalyr::Ray& cameraRelativeRay, const cyskalyr::DVec3& cameraOrigin,
                                            WorldUiRayHit& outHit) const noexcept {
    outHit = WorldUiRayHit{};
    if (!(desc_.widthCm > 0.0f) || !(desc_.heightCm > 0.0f)) {
        return false;
    }

    const cyskalyr::RigidTransform relPose = cyskalyr::toCameraRelative(desc_.worldPose, cameraOrigin);
    // Transform ray into panel local frame: plane is x == 0, front normal = +X, right = +Y, up = +Z
    const cyskalyr::Vec3 localOrigin = cyskalyr::inverseTransformPoint(relPose, cameraRelativeRay.origin);
    const cyskalyr::Vec3 localDir = cyskalyr::inverseTransformDirection(relPose, cameraRelativeRay.direction);

    // Check parallelism with plane x = 0
    if (cyskalyr::abs(localDir.x) < 1e-6f) {
        return false;
    }
    const bool frontFace = (localDir.x < 0.0f); // approaching +X front face from +X side
    if (!desc_.twoSided && !frontFace) {
        return false;
    }

    const f32 t = -localOrigin.x / localDir.x;
    if (t < 0.0f || t > desc_.maxInteractionDistanceCm) {
        return false;
    }

    const cyskalyr::Vec3 localHit = localOrigin + localDir * t;
    const f32 halfW = desc_.widthCm * 0.5f;
    const f32 halfH = desc_.heightCm * 0.5f;
    if (localHit.y < -halfW || localHit.y > halfW || localHit.z < -halfH || localHit.z > halfH) {
        return false;
    }

    // Local +Y goes left->right across U [0..1]; local +Z goes bottom->top so V=0 is top (+halfH), V=1 is bottom (-halfH)
    const f32 u = (localHit.y + halfW) / desc_.widthCm;
    const f32 v = (halfH - localHit.z) / desc_.heightCm;

    outHit.hit = true;
    outHit.distance = t;
    outHit.uv = {u, v};
    outHit.pixelPos = {u * desc_.pixelWidth, v * desc_.pixelHeight};
    outHit.localPoint = localHit;
    outHit.worldPoint = cyskalyr::transformPoint(desc_.worldPose, localHit);
    outHit.worldNormal = cyskalyr::transformDirection(desc_.worldPose, cyskalyr::Vec3::forward());
    outHit.frontFace = frontFace;
    return true;
}

bool WorldSpacePanel::raycastWorld(const cyskalyr::DRay& worldRay, WorldUiRayHit& outHit) const noexcept {
    // Rebase ray relative to panel origin for exact f64->f32 precision even 10,000 km from world origin!
    const cyskalyr::DVec3 origin = desc_.worldPose.translation;
    const cyskalyr::Vec3 relOrig = cyskalyr::toCameraRelative(worldRay.origin, origin);
    const cyskalyr::Vec3 dirF32 = cyskalyr::normalizeOr(cyskalyr::Vec3(worldRay.direction), cyskalyr::Vec3::forward());
    return raycastCameraRelative(cyskalyr::Ray(relOrig, dirF32), origin, outHit);
}

cyskalyr::DVec3 WorldSpacePanel::uvToWorldPoint(Vec2 uv) const noexcept {
    const f32 localY = (uv.x - 0.5f) * desc_.widthCm;
    const f32 localZ = (0.5f - uv.y) * desc_.heightCm;
    return cyskalyr::transformPoint(desc_.worldPose, cyskalyr::Vec3{0.0f, localY, localZ});
}

cyskalyr::Mat4 WorldSpacePanel::cameraRelativeModelMatrix(const cyskalyr::DVec3& cameraOrigin) const noexcept {
    const cyskalyr::RigidTransform rel = cyskalyr::toCameraRelative(desc_.worldPose, cameraOrigin);
    const cyskalyr::Transform tr{rel.translation, rel.rotation, cyskalyr::Vec3{1.0f, desc_.widthCm, desc_.heightCm}};
    return tr.toMat4();
}

UiInputEvent WorldSpacePanel::makePointerEvent(const WorldUiRayHit& hit, UiInputEventKind kind, u8 button) noexcept {
    UiInputEvent ev{};
    ev.kind = kind;
    ev.device = UiInputDevice::KeyboardMouse;
    ev.position = hit.pixelPos;
    ev.button = button;
    return ev;
}

} // namespace cyvitryx
