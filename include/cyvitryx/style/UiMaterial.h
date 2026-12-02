// CyVitryx - style/UiMaterial.h
// First-class Slang UI material descriptors, BackdropBlurDesc, and zero-alloc animatable instances.
// Copyright (c) 2026 MrMybal CyberAlien — MIT License
#pragma once

#include "cyvitryx/core/Types.h"
#include "cyvitryx/shared/GpuUiDraw.h"

#include <array>
#include <cysokl/containers/HashMap.h>
#include <cysokl/containers/SlotMap.h>
#include <string>
#include <string_view>
#include <vector>

namespace cyvitryx {

enum class UiMaterialEffect : u32 {
    None = gpu::CYV_EFFECT_NONE,
    FrostedGlass = gpu::CYV_EFFECT_FROSTED_GLASS,
    Hologram = gpu::CYV_EFFECT_HOLOGRAM,
    LiquidGauge = gpu::CYV_EFFECT_LIQUID_GAUGE,
    Glitch = gpu::CYV_EFFECT_GLITCH,
    DissolveMask = gpu::CYV_EFFECT_DISSOLVE_MASK,
    Colorblind = gpu::CYV_EFFECT_COLORBLIND,
    CustomSlang = gpu::CYV_EFFECT_CUSTOM_SLANG,
};

enum class UiMaterialParamType : u8 {
    Float = 0,
    Vec2 = 1,
    Vec4 = 2,
    Color = 3,
    Uint = 4,
};

struct UiMaterialParamValue {
    Vec4 vec{0.0f, 0.0f, 0.0f, 0.0f};
    u32 uintVal = 0;

    [[nodiscard]] static constexpr UiMaterialParamValue fromFloat(f32 v) noexcept { return {{v, 0.0f, 0.0f, 0.0f}, 0}; }
    [[nodiscard]] static constexpr UiMaterialParamValue fromVec2(Vec2 v) noexcept { return {{v.x, v.y, 0.0f, 0.0f}, 0}; }
    [[nodiscard]] static constexpr UiMaterialParamValue fromVec4(Vec4 v) noexcept { return {v, 0}; }
    [[nodiscard]] static constexpr UiMaterialParamValue fromColor(Color c) noexcept { return {c.toVec4(), 0}; }
    [[nodiscard]] static constexpr UiMaterialParamValue fromUint(u32 u) noexcept { return {{0, 0, 0, 0}, u}; }
};

struct UiMaterialParamDesc {
    Name name{};
    UiMaterialParamType type = UiMaterialParamType::Float;
    u8 slotIndex = 0; // [0..7] for Float, [0..3] for Vec2/Vec4/Color
    UiMaterialParamValue defaultValue{};
    f32 minValue = 0.0f;
    f32 maxValue = 1.0f;
};

struct BackdropBlurDesc {
    bool enabled = false;
    f32 blurRadius = 12.0f;
    f32 downsampleFactor = 0.5f;
    u32 kawaseIterations = 3;
    f32 tintStrength = 0.25f;
    f32 saturation = 1.15f;
    f32 chromaticAberration = 0.0f;
    Color tintColor{0.08f, 0.12f, 0.18f, 0.72f};

    friend constexpr bool operator==(const BackdropBlurDesc&, const BackdropBlurDesc&) noexcept = default;
};

struct UiMaterialDesc {
    std::string name;
    std::string slangPath;      // e.g. "cyvitryx/UiEffectsLib.slang" or user shader path
    std::string entryPoint;     // e.g. "evalFrostedGlass" or IUiMaterial implementation type
    UiMaterialEffect effect = UiMaterialEffect::CustomSlang;
    BackdropBlurDesc backdrop{};
    std::vector<UiMaterialParamDesc> params;
    u32 revision = 1; // incremented on Hot-Reload
};

// Fixed-capacity, zero-allocation runtime material instance attached to any Widget.
// Every parameter slot can be directly mutated per-frame by UiTimeline or StateTransition.
struct UiMaterialInstance {
    static constexpr usize kMaxScalars = 8;
    static constexpr usize kMaxVecs = 4;

    MaterialId materialId{};
    UiMaterialEffect effect = UiMaterialEffect::None;
    BackdropBlurDesc backdrop{};
    u32 flags = 0;

    std::array<Name, kMaxScalars> scalarNames{};
    std::array<f32, kMaxScalars> scalarValues{};
    u8 scalarCount = 0;

    std::array<Name, kMaxVecs> vecNames{};
    std::array<Vec4, kMaxVecs> vecValues{};
    u8 vecCount = 0;

    [[nodiscard]] bool isValid() const noexcept {
        return materialId.isValid() || effect != UiMaterialEffect::None || backdrop.enabled;
    }

    // Zero-allocation parameter setters / getters (directly invoked by Timeline & StateTransition)
    bool setScalar(Name paramName, f32 value) noexcept;
    bool setScalarBySlot(u8 slotIndex, f32 value) noexcept;
    [[nodiscard]] f32 getScalar(Name paramName, f32 fallback = 0.0f) const noexcept;
    [[nodiscard]] i32 findScalarSlot(Name paramName) const noexcept;

    bool setVec4(Name paramName, Vec4 value) noexcept;
    bool setVec4BySlot(u8 slotIndex, Vec4 value) noexcept;
    [[nodiscard]] Vec4 getVec4(Name paramName, Vec4 fallback = {}) const noexcept;
    [[nodiscard]] i32 findVecSlot(Name paramName) const noexcept;

    bool setColor(Name paramName, Color c) noexcept { return setVec4(paramName, c.toVec4()); }
    [[nodiscard]] Color getColor(Name paramName, Color fallback = Color::white()) const noexcept {
        return Color(getVec4(paramName, fallback.toVec4()));
    }

    // Packs into the 160-byte 16B-aligned GPU uniform buffer struct (zero allocations).
    [[nodiscard]] gpu::GpuUiMaterialUniforms packUniforms(f32 elapsedTime, f32 deltaTime, f32 opacity,
                                                          f32 dpiScale) const noexcept;
};

class UiMaterialLibrary {
public:
    UiMaterialLibrary();

    // Registers a built-in or custom Slang UI material descriptor.
    MaterialId registerMaterial(UiMaterialDesc desc);

    // Hot-reload update for an existing material descriptor (preserves MaterialId, bumps revision).
    Status reloadMaterial(MaterialId id, UiMaterialDesc updatedDesc);

    [[nodiscard]] const UiMaterialDesc* find(MaterialId id) const noexcept;
    [[nodiscard]] MaterialId findByName(std::string_view name) const noexcept;

    // Creates a runtime instance initialized with the descriptor's defaults.
    [[nodiscard]] UiMaterialInstance instantiate(MaterialId id) const noexcept;
    [[nodiscard]] UiMaterialInstance instantiateByName(std::string_view name) const noexcept;

    // Built-in material IDs registered automatically on construction.
    [[nodiscard]] MaterialId frostedGlassId() const noexcept { return frostedGlassId_; }
    [[nodiscard]] MaterialId hologramId() const noexcept { return hologramId_; }
    [[nodiscard]] MaterialId liquidGaugeId() const noexcept { return liquidGaugeId_; }
    [[nodiscard]] MaterialId glitchId() const noexcept { return glitchId_; }
    [[nodiscard]] MaterialId dissolveMaskId() const noexcept { return dissolveMaskId_; }
    [[nodiscard]] MaterialId colorblindId() const noexcept { return colorblindId_; }

    [[nodiscard]] usize count() const noexcept { return materials_.size(); }

    template <typename Fn>
    void forEach(Fn&& fn) const {
        for (const auto& entry : materials_) {
            fn(entry.id, entry.desc);
        }
    }

private:
    struct Entry {
        MaterialId id{};
        UiMaterialDesc desc{};
    };

    cysokl::SlotMap<MaterialId, Entry> materials_;
    cysokl::HashMap<Name, MaterialId> byName_;

    MaterialId frostedGlassId_{};
    MaterialId hologramId_{};
    MaterialId liquidGaugeId_{};
    MaterialId glitchId_{};
    MaterialId dissolveMaskId_{};
    MaterialId colorblindId_{};
};

} // namespace cyvitryx
