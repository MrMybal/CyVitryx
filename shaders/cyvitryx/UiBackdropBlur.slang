// UiBackdropBlur.slang — Dual-Filter Kawase Blur compute passes for real-time Frosted Glass UI panels.
// Runs on a pyramid of linear RGBA16F levels: N downsample passes followed by N upsample passes, each
// restricted to the destination texels covering the backdrop region (GpuUiKawasePush::region).
// Copyright (c) 2026 MrMybal CyberAlien — MIT License
module UiBackdropBlur;

import CyVitryxShared;

[[vk::push_constant]] ConstantBuffer<GpuUiKawasePush> gKawase;
[[vk::binding(0, 0)]] Texture2D<float4> gSrcTex; // linear (sRGB view of the scene or RGBA16F level)
[[vk::binding(1, 0)]] SamplerState gLinearSampler;
[[vk::binding(2, 0)]] [format("rgba16f")] RWTexture2D<float4> gDstTex;

// Returns false when the invocation is outside the destination region.
bool kawaseDstTexel(uint3 tid, out uint2 texel) {
    texel = tid.xy + gKawase.region.xy;
    return texel.x < gKawase.region.z && texel.y < gKawase.region.w;
}

// 5-tap Dual Kawase Downsample filter
[shader("compute")]
[numthreads(8, 8, 1)]
public void csKawaseDownsample(uint3 tid : SV_DispatchThreadID) {
    uint2 texel;
    if (!kawaseDstTexel(tid, texel)) {
        return;
    }
    float2 invDst = gKawase.params.xy;
    float2 uv = (float2(texel) + 0.5) * invDst;
    float2 halfPixel = invDst * (0.5 + gKawase.params.z);

    float4 sum = gSrcTex.SampleLevel(gLinearSampler, uv, 0.0) * 4.0;
    sum += gSrcTex.SampleLevel(gLinearSampler, uv - halfPixel, 0.0);
    sum += gSrcTex.SampleLevel(gLinearSampler, uv + halfPixel, 0.0);
    sum += gSrcTex.SampleLevel(gLinearSampler, uv + float2(halfPixel.x, -halfPixel.y), 0.0);
    sum += gSrcTex.SampleLevel(gLinearSampler, uv - float2(halfPixel.x, -halfPixel.y), 0.0);
    gDstTex[texel] = sum * (1.0 / 8.0);
}

// 8-tap Dual Kawase Upsample filter with optional saturation boost
[shader("compute")]
[numthreads(8, 8, 1)]
public void csKawaseUpsample(uint3 tid : SV_DispatchThreadID) {
    uint2 texel;
    if (!kawaseDstTexel(tid, texel)) {
        return;
    }
    float2 invDst = gKawase.params.xy;
    float2 uv = (float2(texel) + 0.5) * invDst;
    float2 hp = invDst * max(gKawase.params.z, 0.5);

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
    float sat = (gKawase.params.w > 0.01) ? gKawase.params.w : 1.0;
    col.rgb = max(lerp(float3(luma, luma, luma), col.rgb, sat), float3(0.0, 0.0, 0.0));
    gDstTex[texel] = col;
}
