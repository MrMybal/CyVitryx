// UiMaterialInterface.slang — First-class IUiMaterial interface + SDF/Noise/Color helpers.
// Copyright (c) 2026 MrMybal CyberAlien — MIT License
module UiMaterialInterface;

import CyVitryxShared;

public struct UiSurfaceInput {
    public float2 pixelPos;
    public float2 uv;
    public float2 localPos;   // centered in [-halfSize, +halfSize]
    public float2 rectSize;
    public float4 baseColor;      // straight alpha, linear, widget opacity already applied to .a
    public float4 backdropColor;  // linear: blurred backdrop for CYV_PRIM_BACKDROP_BLUR, else what lies underneath
    public float sdfDistance; // < 0 inside, > 0 outside (in screen pixels)
    public float elapsedTime;
    public float deltaTime;
    public float dpiScale;
    public GpuUiMaterialUniforms uniforms;
};

// Every built-in or user-authored Slang UI material implements IUiMaterial.
// evaluate() returns a straight-alpha linear color that REPLACES the primitive's base fill (the compositor
// does not blend it over baseColor). Widget opacity is applied exactly once: it is already part of
// baseColor.a, so a material deriving its alpha from baseColor.a must not multiply by
// uniforms.timeAndOpacity.z again; a material whose alpha does not come from baseColor multiplies by it once.
public interface IUiMaterial {
    float4 evaluate(UiSurfaceInput input);
};

public float uiHash21(float2 p) {
    float3 p3 = fract(float3(p.x, p.y, p.x) * 0.1031);
    p3 += dot(p3, p3.yzx + 33.33);
    return fract((p3.x + p3.y) * p3.z);
}

public float uiValueNoise(float2 p) {
    float2 i = floor(p);
    float2 f = fract(p);
    float2 u = f * f * (3.0 - 2.0 * f);
    float a = uiHash21(i + float2(0.0, 0.0));
    float b = uiHash21(i + float2(1.0, 0.0));
    float c = uiHash21(i + float2(0.0, 1.0));
    float d = uiHash21(i + float2(1.0, 1.0));
    return lerp(lerp(a, b, u.x), lerp(c, d, u.x), u.y);
}

public float uiFbm(float2 p) {
    float sum = 0.0;
    float amp = 0.5;
    for (int i = 0; i < 4; ++i) {
        sum += amp * uiValueNoise(p);
        p *= 2.03;
        amp *= 0.5;
    }
    return sum;
}

public float uiSmoothCoverage(float signedDistPx, float aaWidthPx) {
    float w = max(aaWidthPx, 0.5);
    return 1.0 - smoothstep(-w * 0.5, w * 0.5, signedDistPx);
}

// ---------------------------------------------------------------------------
// Alpha conventions. The compositor works in LINEAR light with PREMULTIPLIED alpha; materials receive and
// return straight-alpha colors.
// ---------------------------------------------------------------------------
public float4 uiPremultiply(float4 c) {
    return float4(c.rgb * c.a, c.a);
}

public float4 uiUnpremultiply(float4 c) {
    return (c.a > 1e-6) ? float4(c.rgb / c.a, c.a) : float4(0.0, 0.0, 0.0, 0.0);
}

// Converts a primitive color to premultiplied alpha, honouring CYV_PRIM_FLAG_PREMULTIPLIED.
public float4 uiToPremultiplied(float4 c, bool alreadyPremultiplied) {
    return alreadyPremultiplied ? c : uiPremultiply(c);
}

// Porter-Duff "over" on premultiplied colors.
public float4 uiOverPremultiplied(float4 dst, float4 src) {
    return src + dst * (1.0 - src.a);
}

// Piecewise sRGB transfer functions (IEC 61966-2-1), matching cyskalyr::srgbToLinear / linearToSrgb.
public float uiSrgbToLinear1(float c) {
    return (c <= 0.04045) ? (c / 12.92) : pow((c + 0.055) / 1.055, 2.4);
}

public float uiLinearToSrgb1(float c) {
    c = max(c, 0.0);
    return (c <= 0.0031308) ? (c * 12.92) : (1.055 * pow(c, 1.0 / 2.4) - 0.055);
}

public float3 uiSrgbToLinear(float3 c) {
    return float3(uiSrgbToLinear1(c.r), uiSrgbToLinear1(c.g), uiSrgbToLinear1(c.b));
}

public float3 uiLinearToSrgb(float3 c) {
    return float3(uiLinearToSrgb1(c.r), uiLinearToSrgb1(c.g), uiLinearToSrgb1(c.b));
}

// Porter-Duff straight-alpha over compositing into straight-alpha destination.
public float4 uiAlphaOver(float4 dst, float4 src) {
    float outA = src.a + dst.a * (1.0 - src.a);
    if (outA <= 1e-5) {
        return float4(0.0, 0.0, 0.0, 0.0);
    }
    float3 outRgb = (src.rgb * src.a + dst.rgb * dst.a * (1.0 - src.a)) / outA;
    return float4(outRgb, outA);
}
