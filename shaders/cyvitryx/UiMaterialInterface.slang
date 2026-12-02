// UiMaterialInterface.slang — First-class IUiMaterial interface + SDF/Noise/Color helpers.
// Copyright (c) 2026 MrMybal CyberAlien — MIT License
module UiMaterialInterface;

import CyVitryxShared;

public struct UiSurfaceInput {
    public float2 pixelPos;
    public float2 uv;
    public float2 localPos;   // centered in [-halfSize, +halfSize]
    public float2 rectSize;
    public float4 baseColor;
    public float4 backdropColor;
    public float sdfDistance; // < 0 inside, > 0 outside (in pixels)
    public float elapsedTime;
    public float deltaTime;
    public float dpiScale;
    public GpuUiMaterialUniforms uniforms;
};

// Every built-in or user-authored Slang UI material implements IUiMaterial.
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

// Porter-Duff straight-alpha over compositing into straight-alpha destination.
public float4 uiAlphaOver(float4 dst, float4 src) {
    float outA = src.a + dst.a * (1.0 - src.a);
    if (outA <= 1e-5) {
        return float4(0.0, 0.0, 0.0, 0.0);
    }
    float3 outRgb = (src.rgb * src.a + dst.rgb * dst.a * (1.0 - src.a)) / outA;
    return float4(outRgb, outA);
}
