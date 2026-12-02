// UiBackdropBlur.slang — Dual-Filter Kawase Blur compute passes for real-time Frosted Glass UI panels.
// Copyright (c) 2026 MrMybal CyberAlien — MIT License
module UiBackdropBlur;

import CyVitryxShared;

public struct KawasePushConstants {
    public float2 invDstSize;
    public float offsetPx;
    public float saturation;
};

[[vk::push_constant]] ConstantBuffer<KawasePushConstants> gKawase;
[[vk::binding(0, 0)]] Texture2D<float4> gSrcTex;
[[vk::binding(1, 0)]] SamplerState gLinearSampler;
[[vk::binding(2, 0)]] RWTexture2D<float4> gDstTex;

// 5-tap Dual Kawase Downsample filter
[shader("compute")]
[numthreads(8, 8, 1)]
public void csKawaseDownsample(uint3 tid : SV_DispatchThreadID) {
    uint dstW, dstH;
    gDstTex.GetDimensions(dstW, dstH);
    if (tid.x >= dstW || tid.y >= dstH) {
        return;
    }

    float2 uv = (float2(tid.xy) + 0.5) * gKawase.invDstSize;
    float2 halfPixel = gKawase.invDstSize * (0.5 + gKawase.offsetPx);

    float4 sum = gSrcTex.SampleLevel(gLinearSampler, uv, 0.0) * 4.0;
    sum += gSrcTex.SampleLevel(gLinearSampler, uv - halfPixel, 0.0);
    sum += gSrcTex.SampleLevel(gLinearSampler, uv + halfPixel, 0.0);
    sum += gSrcTex.SampleLevel(gLinearSampler, uv + float2(halfPixel.x, -halfPixel.y), 0.0);
    sum += gSrcTex.SampleLevel(gLinearSampler, uv - float2(halfPixel.x, -halfPixel.y), 0.0);
    gDstTex[tid.xy] = sum * (1.0 / 8.0);
}

// 8-tap Dual Kawase Upsample filter with optional saturation boost
[shader("compute")]
[numthreads(8, 8, 1)]
public void csKawaseUpsample(uint3 tid : SV_DispatchThreadID) {
    uint dstW, dstH;
    gDstTex.GetDimensions(dstW, dstH);
    if (tid.x >= dstW || tid.y >= dstH) {
        return;
    }

    float2 uv = (float2(tid.xy) + 0.5) * gKawase.invDstSize;
    float2 hp = gKawase.invDstSize * max(gKawase.offsetPx, 0.5);

    float4 sum = float4(0.0, 0.0, 0.0, 0.0);
    sum += gSrcTex.SampleLevel(gLinearSampler, uv + float2(-hp.x * 2.0, 0.0), 0.0);
    sum += gSrcTex.SampleLevel(gLinearSampler, uv + float2(-hp.x, hp.y), 0.0) * 2.0;
    sum += gSrcTex.SampleLevel(gLinearSampler, uv + float2(0.0, hp.y * 2.0), 0.0);
    sum += gSrcTex.SampleLevel(gLinearSampler, uv + float2(hp.x, hp.y), 0.0) * 2.0;
    sum += gSrcTex.SampleLevel(gLinearSampler, uv + float2(hp.x * 2.0, 0.0), 0.0);
    sum += gSrcTex.SampleLevel(gLinearSampler, uv + float2(hp.x, -hp.y), 0.0) * 2.0;
    sum += gSrcTex.SampleLevel(gLinearSampler, uv + float2(0.0, -hp.y * 2.0), 0.0);
    sum += gSrcTex.SampleLevel(gLinearSampler, uv + float2(-hp.x, -hp.y), 0.0) * 2.0;

    float4 col = sum * (1.0 / 12.0);
    float luma = dot(col.rgb, float3(0.2126, 0.7152, 0.0722));
    float sat = (gKawase.saturation > 0.01) ? gKawase.saturation : 1.0;
    col.rgb = max(lerp(float3(luma, luma, luma), col.rgb, sat), float3(0.0, 0.0, 0.0));
    gDstTex[tid.xy] = col;
}
