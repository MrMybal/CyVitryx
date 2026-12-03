// UiEffectsLib.slang — Ready-to-use Slang UI material library implementing IUiMaterial:
// FrostedGlass, Hologram, LiquidGauge, Glitch, DissolveMask, and ColorblindFilter.
// Every uniform slot is directly animatable via UiTimeline and StateTransition!
// Copyright (c) 2026 MrMybal CyberAlien — MIT License
module UiEffectsLib;

import CyVitryxShared;
import UiMaterialInterface;

// ---------------------------------------------------------------------------
// 1. FrostedGlassMaterial (Backdrop Blur + micro-grain + top-edge specular rim)
// ---------------------------------------------------------------------------
public struct FrostedGlassMaterial : IUiMaterial {
    public float4 evaluate(UiSurfaceInput input) {
        float noiseGrain = input.uniforms.scalarParams0.x;
        float edgeHighlight = input.uniforms.scalarParams0.y;
        float tintStrength = input.uniforms.backdropParams.y;
        float sat = max(input.uniforms.backdropParams.z, 0.01);

        float3 bg = input.backdropColor.rgb;
        float luma = dot(bg, float3(0.2126, 0.7152, 0.0722));
        bg = lerp(float3(luma, luma, luma), bg, sat);

        float grain = (uiHash21(input.pixelPos) - 0.5) * noiseGrain;
        float3 tinted = lerp(bg, input.uniforms.tintColor.rgb, saturate(tintStrength)) + grain;

        // Subtle glass rim highlight near SDF edge
        float rim = saturate(1.0 - abs(input.sdfDistance + 1.5) * 0.45) * edgeHighlight;
        float topSheen = (1.0 - input.uv.y) * 0.12 * edgeHighlight;
        float3 rgb = saturate(tinted + float3(rim + topSheen, rim + topSheen, rim + topSheen));
        return float4(rgb, input.uniforms.timeAndOpacity.z * max(input.uniforms.tintColor.a, 0.85));
    }
};

// ---------------------------------------------------------------------------
// 2. HologramMaterial (animated scanlines + flicker + edge Fresnel glow)
// ---------------------------------------------------------------------------
public struct HologramMaterial : IUiMaterial {
    public float4 evaluate(UiSurfaceInput input) {
        float density = max(input.uniforms.scalarParams0.x, 1.0);
        float speed = input.uniforms.scalarParams0.y;
        float flickerAmp = input.uniforms.scalarParams0.z;
        float fresnelGlow = input.uniforms.scalarParams0.w;
        float4 holoCol = (input.uniforms.vecParams0.a > 1e-4) ? input.uniforms.vecParams0
                                                              : float4(0.1, 0.85, 1.0, 1.0);

        float t = input.elapsedTime;
        float scan = 0.72 + 0.28 * sin(input.uv.y * density + t * speed * 6.28318);
        float flicker = 1.0 - flickerAmp * (0.5 + 0.5 * sin(t * 43.0 + sin(t * 17.0)));
        float edge = saturate(exp(input.sdfDistance * 0.12));
        float3 holoRgb = holoCol.rgb * (scan * flicker + edge * fresnelGlow);
        float holoA = saturate((0.45 + 0.55 * edge) * holoCol.a);

        // The hologram is projected onto the widget's own base fill (the material replaces the fill, so it
        // composes the base itself). Both alphas are taken without widget opacity, which is applied once.
        float opacity = input.uniforms.timeAndOpacity.z;
        float baseA = (opacity > 1e-4) ? saturate(input.baseColor.a / opacity) : 0.0;
        float outA = holoA + baseA * (1.0 - holoA);
        float3 rgb = (outA > 1e-5) ? (holoRgb * holoA + input.baseColor.rgb * baseA * (1.0 - holoA)) / outA : holoRgb;
        return float4(rgb, outA * opacity);
    }
};

// ---------------------------------------------------------------------------
// 3. LiquidGaugeMaterial (animated sine wave surface + foam + rising bubbles)
// ---------------------------------------------------------------------------
public struct LiquidGaugeMaterial : IUiMaterial {
    public float4 evaluate(UiSurfaceInput input) {
        float fillRatio = saturate(input.uniforms.scalarParams0.x);
        float waveAmp = input.uniforms.scalarParams0.y;
        float waveFreq = max(input.uniforms.scalarParams0.z, 1.0);
        float bubbleDensity = input.uniforms.scalarParams0.w;
        float4 liquidCol = (input.uniforms.vecParams0.a > 1e-4) ? input.uniforms.vecParams0
                                                                : float4(0.95, 0.15, 0.22, 1.0);
        float4 foamCol = (input.uniforms.vecParams1.a > 1e-4) ? input.uniforms.vecParams1
                                                              : float4(1.0, 0.78, 0.82, 1.0);

        float t = input.elapsedTime;
        float wave = sin(input.uv.x * waveFreq * 6.28318 + t * 4.5) * waveAmp +
                     cos(input.uv.x * waveFreq * 3.14159 - t * 2.8) * (waveAmp * 0.5);
        float heightFromBottom = 1.0 - input.uv.y;
        float surfaceY = fillRatio + wave;

        float liquidMask = 1.0 - smoothstep(surfaceY - 0.015, surfaceY + 0.015, heightFromBottom);
        float foamBand = smoothstep(surfaceY - 0.045, surfaceY - 0.01, heightFromBottom) * liquidMask;

        // Rising bubbles inside liquid
        float bubbleField = uiValueNoise(float2(input.uv.x * 16.0, heightFromBottom * 16.0 - t * 2.4));
        float bubbles = smoothstep(0.84, 0.94, bubbleField) * bubbleDensity * liquidMask;

        float3 emptyBg = input.baseColor.rgb;
        float3 fillRgb = lerp(liquidCol.rgb * (0.75 + 0.25 * heightFromBottom), foamCol.rgb, saturate(foamBand + bubbles * 0.6));
        float3 rgb = lerp(emptyBg, fillRgb, liquidMask);
        // baseColor.a already carries the widget opacity: only the liquid term gets it here.
        float alpha = max(input.baseColor.a, liquidMask * liquidCol.a * input.uniforms.timeAndOpacity.z);
        return float4(rgb, alpha);
    }
};

// ---------------------------------------------------------------------------
// 4. GlitchMaterial (block shift + chromatic RGB split)
// ---------------------------------------------------------------------------
public struct GlitchMaterial : IUiMaterial {
    public float4 evaluate(UiSurfaceInput input) {
        float intensity = saturate(input.uniforms.scalarParams0.x);
        float blockSize = max(input.uniforms.scalarParams0.y, 2.0);
        float rgbSplit = input.uniforms.scalarParams0.z;

        float t = floor(input.elapsedTime * 15.0);
        float rowId = floor(input.pixelPos.y / blockSize);
        float n = uiHash21(float2(rowId, t));
        float shift = (n > (1.0 - intensity * 0.45)) ? ((n - 0.5) * rgbSplit * 2.0) : 0.0;

        float3 baseRgb = input.baseColor.rgb;
        float r = baseRgb.r * (0.85 + 0.3 * sin((input.uv.x + shift * 0.01) * 20.0));
        float g = baseRgb.g;
        float b = baseRgb.b * (0.85 + 0.3 * cos((input.uv.x - shift * 0.01) * 20.0));
        float scan = 0.92 + 0.08 * sin(input.pixelPos.y * 3.14159);
        return float4(float3(r, g, b) * scan, input.baseColor.a); // opacity already in baseColor.a
    }
};

// ---------------------------------------------------------------------------
// 5. DissolveMaskMaterial (FBM noise dissolve with emissive burn edge)
// ---------------------------------------------------------------------------
public struct DissolveMaskMaterial : IUiMaterial {
    public float4 evaluate(UiSurfaceInput input) {
        float progress = saturate(input.uniforms.scalarParams0.x);
        float edgeWidth = max(input.uniforms.scalarParams0.y, 0.005);
        float noiseScale = max(input.uniforms.scalarParams0.z, 1.0);
        float4 edgeCol = (input.uniforms.vecParams0.a > 1e-4) ? input.uniforms.vecParams0
                                                              : float4(1.0, 0.55, 0.1, 1.0);

        float noise = uiFbm(input.uv * noiseScale);
        float mask = smoothstep(progress - 0.01, progress + 0.01, noise);
        float burn = (1.0 - smoothstep(progress, progress + edgeWidth, noise)) * mask;
        float3 rgb = lerp(input.baseColor.rgb, edgeCol.rgb * 1.6, burn);
        return float4(rgb, input.baseColor.a * mask); // opacity already in baseColor.a
    }
};

// ---------------------------------------------------------------------------
// 6. ColorblindFilterMaterial (Daltonization / Accessibility Color Transforms)
// ---------------------------------------------------------------------------
public float3 applyColorblindTransform(float3 rgb, uint mode, float strength) {
    if (mode == 0 || strength <= 1e-4) {
        return rgb;
    }
    float3 simulated = rgb;
    if (mode == 1) {
        // Protanopia
        simulated = float3(
            0.567 * rgb.r + 0.433 * rgb.g + 0.000 * rgb.b,
            0.558 * rgb.r + 0.442 * rgb.g + 0.000 * rgb.b,
            0.000 * rgb.r + 0.242 * rgb.g + 0.758 * rgb.b
        );
    } else if (mode == 2) {
        // Deuteranopia
        simulated = float3(
            0.625 * rgb.r + 0.375 * rgb.g + 0.000 * rgb.b,
            0.700 * rgb.r + 0.300 * rgb.g + 0.000 * rgb.b,
            0.000 * rgb.r + 0.300 * rgb.g + 0.700 * rgb.b
        );
    } else if (mode == 3) {
        // Tritanopia
        simulated = float3(
            0.950 * rgb.r + 0.050 * rgb.g + 0.000 * rgb.b,
            0.000 * rgb.r + 0.433 * rgb.g + 0.567 * rgb.b,
            0.000 * rgb.r + 0.475 * rgb.g + 0.525 * rgb.b
        );
    } else if (mode == 4) {
        // Achromatopsia
        float y = dot(rgb, float3(0.2126, 0.7152, 0.0722));
        simulated = float3(y, y, y);
    }
    return lerp(rgb, saturate(simulated), saturate(strength));
}

public struct ColorblindFilterMaterial : IUiMaterial {
    public float4 evaluate(UiSurfaceInput input) {
        uint mode = uint(round(input.uniforms.scalarParams0.x));
        float strength = input.uniforms.scalarParams0.y;
        return float4(applyColorblindTransform(input.baseColor.rgb, mode, strength), input.baseColor.a);
    }
};

// Generic polymorphic evaluator helper using Slang generics constrained on IUiMaterial.
public float4 evaluateMaterial<M : IUiMaterial>(M mat, UiSurfaceInput input) {
    return mat.evaluate(input);
}

// Dispatches any built-in effect ID (or custom material fallback) via IUiMaterial.
public float4 evalBuiltInUiMaterial(UiSurfaceInput input) {
    uint eff = input.uniforms.header.y;
    if (eff == CYV_EFFECT_FROSTED_GLASS) {
        FrostedGlassMaterial m;
        return evaluateMaterial(m, input);
    } else if (eff == CYV_EFFECT_HOLOGRAM) {
        HologramMaterial m;
        return evaluateMaterial(m, input);
    } else if (eff == CYV_EFFECT_LIQUID_GAUGE) {
        LiquidGaugeMaterial m;
        return evaluateMaterial(m, input);
    } else if (eff == CYV_EFFECT_GLITCH) {
        GlitchMaterial m;
        return evaluateMaterial(m, input);
    } else if (eff == CYV_EFFECT_DISSOLVE_MASK) {
        DissolveMaskMaterial m;
        return evaluateMaterial(m, input);
    } else if (eff == CYV_EFFECT_COLORBLIND) {
        ColorblindFilterMaterial m;
        return evaluateMaterial(m, input);
    }
    // Custom Slang material fallback: animated energy pulse using scalarParams0.x & vecParams0
    float pulse = 0.5 + 0.5 * sin(input.elapsedTime * 6.0 + input.uv.x * 12.0 + input.uniforms.scalarParams0.x * 6.28318);
    float3 customRgb = lerp(input.baseColor.rgb, input.uniforms.vecParams0.rgb, saturate(input.uniforms.scalarParams0.x));
    return float4(customRgb * (0.8 + 0.25 * pulse), input.baseColor.a); // opacity already in baseColor.a
}
