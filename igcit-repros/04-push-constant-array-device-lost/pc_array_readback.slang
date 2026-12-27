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
[[vk::binding(3, 0)]] RWStructuredBuffer<uint> gReadback;

uint readPyramid(uint level)
{
    return gParams.pyramid[level];
}

[shader("compute")]
[numthreads(8, 8, 1)]
void main(uint2 id : SV_DispatchThreadID)
{
    if (id.x != 0u || id.y != 0u)
    {
        return;
    }

    [unroll]
    for (int i = 0; i < 3; ++i)
    {
        gReadback[i] = readPyramid(uint(i));
    }
    gReadback[3] = gParams.pyramid[0];
    gReadback[4] = gParams.pyramid[1];
    gReadback[5] = gParams.pyramid[2];
}
