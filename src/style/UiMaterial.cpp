// CyVitryx - src/style/UiMaterial.cpp
// Copyright (c) 2026 MrMybal CyberAlien — MIT License
#include "cyvitryx/style/UiMaterial.h"
#include "debug/Trace.h"

namespace cyvitryx {

i32 UiMaterialInstance::findScalarSlot(Name paramName) const noexcept {
    for (u8 i = 0; i < scalarCount; ++i) {
        if (scalarNames[i] == paramName) {
            return static_cast<i32>(i);
        }
    }
    return -1;
}

bool UiMaterialInstance::setScalar(Name paramName, f32 value) noexcept {
    const i32 slot = findScalarSlot(paramName);
    if (slot >= 0) {
        scalarValues[static_cast<usize>(slot)] = value;
        return true;
    }
    if (scalarCount < kMaxScalars) {
        scalarNames[scalarCount] = paramName;
        scalarValues[scalarCount] = value;
        ++scalarCount;
        return true;
    }
    return false;
}

bool UiMaterialInstance::setScalarBySlot(u8 slotIndex, f32 value) noexcept {
    if (slotIndex >= kMaxScalars) {
        return false;
    }
    scalarValues[slotIndex] = value;
    if (slotIndex >= scalarCount) {
        scalarCount = static_cast<u8>(slotIndex + 1);
    }
    return true;
}

f32 UiMaterialInstance::getScalar(Name paramName, f32 fallback) const noexcept {
    const i32 slot = findScalarSlot(paramName);
    return (slot >= 0) ? scalarValues[static_cast<usize>(slot)] : fallback;
}

i32 UiMaterialInstance::findVecSlot(Name paramName) const noexcept {
    for (u8 i = 0; i < vecCount; ++i) {
        if (vecNames[i] == paramName) {
            return static_cast<i32>(i);
        }
    }
    return -1;
}

bool UiMaterialInstance::setVec4(Name paramName, Vec4 value) noexcept {
    const i32 slot = findVecSlot(paramName);
    if (slot >= 0) {
        vecValues[static_cast<usize>(slot)] = value;
        return true;
    }
    if (vecCount < kMaxVecs) {
        vecNames[vecCount] = paramName;
        vecValues[vecCount] = value;
        ++vecCount;
        return true;
    }
    return false;
}

bool UiMaterialInstance::setVec4BySlot(u8 slotIndex, Vec4 value) noexcept {
    if (slotIndex >= kMaxVecs) {
        return false;
    }
    vecValues[slotIndex] = value;
    if (slotIndex >= vecCount) {
        vecCount = static_cast<u8>(slotIndex + 1);
    }
    return true;
}

Vec4 UiMaterialInstance::getVec4(Name paramName, Vec4 fallback) const noexcept {
    const i32 slot = findVecSlot(paramName);
    return (slot >= 0) ? vecValues[static_cast<usize>(slot)] : fallback;
}

gpu::GpuUiMaterialUniforms UiMaterialInstance::packUniforms(f32 elapsedTime, f32 deltaTime, f32 opacity,
                                                            f32 dpiScale) const noexcept {
    gpu::GpuUiMaterialUniforms u{};
    u.header = {materialId.raw(), static_cast<u32>(effect), flags | (backdrop.enabled ? 1u : 0u),
                static_cast<u32>(scalarCount) | (static_cast<u32>(vecCount) << 8u)};
    u.timeAndOpacity = {elapsedTime, deltaTime, opacity, dpiScale};
    u.backdropParams = {backdrop.enabled ? backdrop.blurRadius : 0.0f, backdrop.tintStrength, backdrop.saturation,
                        backdrop.chromaticAberration};
    u.tintColor = {backdrop.tintColor.r, backdrop.tintColor.g, backdrop.tintColor.b, backdrop.tintColor.a};
    u.scalarParams0 = {scalarValues[0], scalarValues[1], scalarValues[2], scalarValues[3]};
    u.scalarParams1 = {scalarValues[4], scalarValues[5], scalarValues[6], scalarValues[7]};
    u.vecParams0 = {vecValues[0].x, vecValues[0].y, vecValues[0].z, vecValues[0].w};
    u.vecParams1 = {vecValues[1].x, vecValues[1].y, vecValues[1].z, vecValues[1].w};
    u.vecParams2 = {vecValues[2].x, vecValues[2].y, vecValues[2].z, vecValues[2].w};
    u.vecParams3 = {vecValues[3].x, vecValues[3].y, vecValues[3].z, vecValues[3].w};
    return u;
}

UiMaterialLibrary::UiMaterialLibrary() {
    // Register built-in Slang UI effects
    {
        UiMaterialDesc d;
        d.name = "FrostedGlass";
        d.slangPath = "cyvitryx/UiEffectsLib.slang";
        d.entryPoint = "FrostedGlassMaterial";
        d.effect = UiMaterialEffect::FrostedGlass;
        d.backdrop.enabled = true;
        d.backdrop.blurRadius = 14.0f;
        d.backdrop.kawaseIterations = 3;
        d.backdrop.tintStrength = 0.30f;
        d.backdrop.saturation = 1.20f;
        d.backdrop.tintColor = {0.06f, 0.10f, 0.16f, 0.72f};
        d.params = {
            {Name("noiseGrain"), UiMaterialParamType::Float, 0, UiMaterialParamValue::fromFloat(0.03f), 0.0f, 0.25f},
            {Name("edgeHighlight"), UiMaterialParamType::Float, 1, UiMaterialParamValue::fromFloat(0.35f), 0.0f, 1.0f},
        };
        frostedGlassId_ = registerMaterial(std::move(d));
    }
    {
        UiMaterialDesc d;
        d.name = "Hologram";
        d.slangPath = "cyvitryx/UiEffectsLib.slang";
        d.entryPoint = "HologramMaterial";
        d.effect = UiMaterialEffect::Hologram;
        d.params = {
            {Name("scanlineDensity"), UiMaterialParamType::Float, 0, UiMaterialParamValue::fromFloat(120.0f), 10.0f,
             400.0f},
            {Name("scanlineSpeed"), UiMaterialParamType::Float, 1, UiMaterialParamValue::fromFloat(2.5f), 0.0f, 20.0f},
            {Name("flickerIntensity"), UiMaterialParamType::Float, 2, UiMaterialParamValue::fromFloat(0.15f), 0.0f,
             1.0f},
            {Name("fresnelGlow"), UiMaterialParamType::Float, 3, UiMaterialParamValue::fromFloat(0.6f), 0.0f, 2.0f},
            {Name("holoColor"), UiMaterialParamType::Color, 0, UiMaterialParamValue::fromColor({0.1f, 0.85f, 1.0f, 1.0f}),
             0.0f, 1.0f},
        };
        hologramId_ = registerMaterial(std::move(d));
    }
    {
        UiMaterialDesc d;
        d.name = "LiquidGauge";
        d.slangPath = "cyvitryx/UiEffectsLib.slang";
        d.entryPoint = "LiquidGaugeMaterial";
        d.effect = UiMaterialEffect::LiquidGauge;
        d.params = {
            {Name("fillRatio"), UiMaterialParamType::Float, 0, UiMaterialParamValue::fromFloat(0.75f), 0.0f, 1.0f},
            {Name("waveAmplitude"), UiMaterialParamType::Float, 1, UiMaterialParamValue::fromFloat(0.035f), 0.0f, 0.2f},
            {Name("waveFrequency"), UiMaterialParamType::Float, 2, UiMaterialParamValue::fromFloat(6.0f), 1.0f, 24.0f},
            {Name("bubbleDensity"), UiMaterialParamType::Float, 3, UiMaterialParamValue::fromFloat(0.5f), 0.0f, 1.0f},
            {Name("liquidColor"), UiMaterialParamType::Color, 0,
             UiMaterialParamValue::fromColor({0.95f, 0.15f, 0.22f, 1.0f}), 0.0f, 1.0f},
            {Name("foamColor"), UiMaterialParamType::Color, 1,
             UiMaterialParamValue::fromColor({1.0f, 0.72f, 0.75f, 1.0f}), 0.0f, 1.0f},
        };
        liquidGaugeId_ = registerMaterial(std::move(d));
    }
    {
        UiMaterialDesc d;
        d.name = "Glitch";
        d.slangPath = "cyvitryx/UiEffectsLib.slang";
        d.entryPoint = "GlitchMaterial";
        d.effect = UiMaterialEffect::Glitch;
        d.params = {
            {Name("glitchIntensity"), UiMaterialParamType::Float, 0, UiMaterialParamValue::fromFloat(0.45f), 0.0f, 1.0f},
            {Name("blockSize"), UiMaterialParamType::Float, 1, UiMaterialParamValue::fromFloat(16.0f), 2.0f, 128.0f},
            {Name("rgbSplitPx"), UiMaterialParamType::Float, 2, UiMaterialParamValue::fromFloat(4.0f), 0.0f, 32.0f},
        };
        glitchId_ = registerMaterial(std::move(d));
    }
    {
        UiMaterialDesc d;
        d.name = "DissolveMask";
        d.slangPath = "cyvitryx/UiEffectsLib.slang";
        d.entryPoint = "DissolveMaskMaterial";
        d.effect = UiMaterialEffect::DissolveMask;
        d.params = {
            {Name("dissolveProgress"), UiMaterialParamType::Float, 0, UiMaterialParamValue::fromFloat(0.0f), 0.0f, 1.0f},
            {Name("edgeWidth"), UiMaterialParamType::Float, 1, UiMaterialParamValue::fromFloat(0.08f), 0.005f, 0.3f},
            {Name("noiseScale"), UiMaterialParamType::Float, 2, UiMaterialParamValue::fromFloat(8.0f), 1.0f, 64.0f},
            {Name("edgeColor"), UiMaterialParamType::Color, 0,
             UiMaterialParamValue::fromColor({1.0f, 0.55f, 0.1f, 1.0f}), 0.0f, 1.0f},
        };
        dissolveMaskId_ = registerMaterial(std::move(d));
    }
    {
        UiMaterialDesc d;
        d.name = "ColorblindFilter";
        d.slangPath = "cyvitryx/UiEffectsLib.slang";
        d.entryPoint = "ColorblindFilterMaterial";
        d.effect = UiMaterialEffect::Colorblind;
        d.params = {
            {Name("mode"), UiMaterialParamType::Float, 0, UiMaterialParamValue::fromFloat(0.0f), 0.0f, 4.0f},
            {Name("strength"), UiMaterialParamType::Float, 1, UiMaterialParamValue::fromFloat(1.0f), 0.0f, 1.0f},
        };
        colorblindId_ = registerMaterial(std::move(d));
    }
}

MaterialId UiMaterialLibrary::registerMaterial(UiMaterialDesc desc) {
    const Name key(desc.name);
    if (MaterialId* existing = byName_.find(key)) {
        if (Entry* entry = materials_.find(*existing)) {
            const u32 nextRev = entry->desc.revision + 1;
            entry->desc = std::move(desc);
            entry->desc.revision = nextRev;
            return *existing;
        }
    }
    Entry e{};
    e.desc = std::move(desc);
    MaterialId id = materials_.emplace(std::move(e));
    if (Entry* stored = materials_.find(id)) {
        stored->id = id;
    }
    if (!key.empty()) {
        byName_.insertOrAssign(key, id);
    }
    return id;
}

Status UiMaterialLibrary::reloadMaterial(MaterialId id, UiMaterialDesc updatedDesc) {
    CYV_TRACE_SCOPE("CyVitryx.UiMaterialLibrary.reloadMaterial");
    Entry* entry = materials_.find(id);
    if (!entry) {
        return makeError(UiError::InvalidMaterial, "reloadMaterial: unknown MaterialId");
    }
    const u32 nextRev = entry->desc.revision + 1;
    if (entry->desc.name != updatedDesc.name) {
        // Renaming onto a name owned by another material would silently steal its byName_ slot (and leave
        // the other entry unreachable by name): reject it and keep the library unchanged.
        if (!updatedDesc.name.empty()) {
            const MaterialId* owner = byName_.find(Name(updatedDesc.name));
            if (owner && *owner != id && materials_.find(*owner) != nullptr) {
                return makeError(UiError::InvalidMaterial, "reloadMaterial: name already used by another material");
            }
        }
        if (!entry->desc.name.empty()) {
            byName_.erase(Name(entry->desc.name));
        }
        if (!updatedDesc.name.empty()) {
            byName_.insertOrAssign(Name(updatedDesc.name), id);
        }
    }
    entry->desc = std::move(updatedDesc);
    entry->desc.revision = nextRev;
    return Status::success();
}

const UiMaterialDesc* UiMaterialLibrary::find(MaterialId id) const noexcept {
    const Entry* entry = materials_.find(id);
    return entry ? &entry->desc : nullptr;
}

MaterialId UiMaterialLibrary::findByName(std::string_view name) const noexcept {
    const Name key(name);
    const MaterialId* id = byName_.find(key);
    return id ? *id : MaterialId::invalid();
}

UiMaterialInstance UiMaterialLibrary::instantiate(MaterialId id) const noexcept {
    UiMaterialInstance inst{};
    const UiMaterialDesc* desc = find(id);
    if (!desc) {
        return inst;
    }
    inst.materialId = id;
    inst.effect = desc->effect;
    inst.backdrop = desc->backdrop;
    for (const auto& p : desc->params) {
        if (p.type == UiMaterialParamType::Float || p.type == UiMaterialParamType::Uint) {
            if (p.slotIndex < UiMaterialInstance::kMaxScalars) {
                inst.scalarNames[p.slotIndex] = p.name;
                inst.scalarValues[p.slotIndex] =
                    (p.type == UiMaterialParamType::Uint) ? static_cast<f32>(p.defaultValue.uintVal) : p.defaultValue.vec.x;
                if (p.slotIndex >= inst.scalarCount) {
                    inst.scalarCount = static_cast<u8>(p.slotIndex + 1);
                }
            }
        } else {
            if (p.slotIndex < UiMaterialInstance::kMaxVecs) {
                inst.vecNames[p.slotIndex] = p.name;
                inst.vecValues[p.slotIndex] = p.defaultValue.vec;
                if (p.slotIndex >= inst.vecCount) {
                    inst.vecCount = static_cast<u8>(p.slotIndex + 1);
                }
            }
        }
    }
    return inst;
}

UiMaterialInstance UiMaterialLibrary::instantiateByName(std::string_view name) const noexcept {
    return instantiate(findByName(name));
}

} // namespace cyvitryx
