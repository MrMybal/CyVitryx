// CyVitryx - src/world/WorldSpaceUi.cpp
// Copyright (c) 2026 MrMybal CyberAlien — MIT License
#include "cyvitryx/world/WorldSpaceUi.h"
#include "debug/Trace.h"

#include <cyskalyr/core/Math.h>
#include <cyskalyr/core/Scalar.h>

#include <cmath>

namespace cyvitryx {

bool WorldSpacePanel::raycastCameraRelative(const cyskalyr::Ray& cameraRelativeRay, const cyskalyr::DVec3& cameraOrigin,
                                            WorldUiRayHit& outHit) const noexcept {
    CYV_TRACE_SCOPE("CyVitryx.WorldSpacePanel.raycastCameraRelative");
    outHit = WorldUiRayHit{};
    if (!(desc_.widthCm > 0.0f) || !(desc_.heightCm > 0.0f)) {
        return false;
    }

    // Distances are reported along a unit direction: normalize the incoming ray (callers may pass any length).
    // A zero / non-finite direction yields no hit.
    const cyskalyr::Vec3 rawDir = cameraRelativeRay.direction;
    const f32 dirLenSq = rawDir.x * rawDir.x + rawDir.y * rawDir.y + rawDir.z * rawDir.z;
    if (!(dirLenSq > 1e-12f) || !std::isfinite(dirLenSq)) {
        return false;
    }
    const cyskalyr::Vec3 unitDir = rawDir * (1.0f / std::sqrt(dirLenSq));

    const cyskalyr::RigidTransform relPose = cyskalyr::toCameraRelative(desc_.worldPose, cameraOrigin);
    // Transform ray into panel local frame: plane is x == 0, front normal = +X, right = +Y, up = +Z
    const cyskalyr::Vec3 localOrigin = cyskalyr::inverseTransformPoint(relPose, cameraRelativeRay.origin);
    const cyskalyr::Vec3 localDir = cyskalyr::inverseTransformDirection(relPose, unitDir);

    // Check parallelism with plane x = 0 (NaN-safe: every comparison below is written so NaN rejects)
    if (!(cyskalyr::abs(localDir.x) >= 1e-6f)) {
        return false;
    }
    const bool frontFace = (localDir.x < 0.0f); // approaching +X front face from +X side
    if (!desc_.twoSided && !frontFace) {
        return false;
    }

    const f32 t = -localOrigin.x / localDir.x;
    if (!(t >= 0.0f && t <= desc_.maxInteractionDistanceCm)) {
        return false;
    }

    const cyskalyr::Vec3 localHit = localOrigin + localDir * t;
    const f32 halfW = desc_.widthCm * 0.5f;
    const f32 halfH = desc_.heightCm * 0.5f;
    if (!(localHit.y >= -halfW && localHit.y <= halfW && localHit.z >= -halfH && localHit.z <= halfH)) {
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
    CYV_TRACE_SCOPE("CyVitryx.WorldSpacePanel.raycastWorld");
    // Rebase ray relative to panel origin for exact f64->f32 precision even 10,000 km from world origin!
    const cyskalyr::DVec3 origin = desc_.worldPose.translation;
    const cyskalyr::Vec3 relOrig = cyskalyr::toCameraRelative(worldRay.origin, origin);
    // Normalize in f64 before narrowing (huge or tiny directions stay representable). A zero or NaN direction
    // must not silently fall back to some default axis: it is rejected as a miss.
    const cyskalyr::DVec3& d = worldRay.direction;
    const f64 lenSq = d.x * d.x + d.y * d.y + d.z * d.z;
    if (!(lenSq > 0.0) || !std::isfinite(lenSq)) {
        outHit = WorldUiRayHit{};
        return false;
    }
    const f64 inv = 1.0 / std::sqrt(lenSq);
    const cyskalyr::Vec3 dirF32{static_cast<f32>(d.x * inv), static_cast<f32>(d.y * inv), static_cast<f32>(d.z * inv)};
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
