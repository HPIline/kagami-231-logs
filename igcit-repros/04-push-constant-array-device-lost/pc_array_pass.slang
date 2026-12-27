struct Params
{
    uint head[17];        // offsets 0..64 (68 bytes)
    uint pyramid[3];      // offsets 68..76 (12 bytes)
    uint outputSlot;      // offset 80
    uint samplerSlot;     // offset 84
    uint width;           // offset 88
    uint height;          // offset 92
    uint tail[10];        // offsets 96..132 (total 136 bytes)
};

[[vk::push_constant]] ConstantBuffer<Params> gParams;
[[vk::binding(0, 0)]] Texture2D<float4> gSampledTextures[];
[[vk::binding(1, 0)]] SamplerState gSamplers[];
[[vk::binding(2, 0)]] RWTexture2D<float4> gStorageTextures[];
[[vk::binding(3, 0)]] RWStructuredBuffer<uint> gReadback;

struct ShadingInfo
{
    float fSamples[3];
};

float4 sampleClamped(uint slot, float2 uv)
{
    uint2 size;
    gSampledTextures[slot].GetDimensions(size.x, size.y);
    float2 border = 0.5 / float2(size);
    return gSampledTextures[slot].SampleLevel(
        gSamplers[gParams.samplerSlot], clamp(uv, border, 1.0 - border), 0.0);
}

float2 samplePyramid(float2 uv, uint level)
{
    uint slot = (level == 0u) ? gParams.pyramid[0]
                              : ((level == 1u) ? gParams.pyramid[1] : gParams.pyramid[2]);
    return sampleClamped(slot, uv).xy;
}

[shader("compute")]
[numthreads(8, 8, 1)]
void main(uint2 id : SV_DispatchThreadID)
{
    if (id.x >= gParams.width || id.y >= gParams.height)
    {
        return;
    }
    float2 uv = (float2(id) + 0.5) / float2(gParams.width, gParams.height);

    ShadingInfo info;
    [unroll]
    for (int i = 0; i < 3; ++i)
    {
        float2 s = samplePyramid(uv, uint(i));
        info.fSamples[i] = abs(s.x * s.y);
    }

    float val = 0.0;
    [unroll]
    for (int i = 0; i < 3; ++i)
    {
        if (info.fSamples[i] > 0.0)
        {
            val = max(val, info.fSamples[i]);
        }
    }
    gStorageTextures[gParams.outputSlot][int2(id)] = float4(saturate(val), 0.0, 0.0, 1.0);
    if (id.x == 0u && id.y == 0u)
    {
        gReadback[0] = asuint(info.fSamples[0]);
        gReadback[1] = asuint(info.fSamples[1]);
        gReadback[2] = asuint(info.fSamples[2]);
        gReadback[3] = gParams.pyramid[0];
        gReadback[4] = gParams.pyramid[1];
        gReadback[5] = gParams.pyramid[2];
    }
}
