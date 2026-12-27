struct Sample
{
    float3 energy;
    uint tag;
};

struct InputItem
{
    float3 value;
    uint flags;
};

struct Params
{
    Sample* samples;
    InputItem* inputs;
    uint count;
    uint seed;
};

[[vk::push_constant]] ConstantBuffer<Params> gParams;

static const uint kBaseOffset = 512u;
static const uint kStride = 8u;

[shader("compute")]
[numthreads(64, 1, 1)]
void main(uint thread : SV_DispatchThreadID)
{
    uint sampleBase = kBaseOffset + thread * kStride;
    float3 acc = float3(1.0);
    bool ended = gParams.seed == 0u;
    for (uint i = 0u; i < kStride; ++i)
    {
        Sample result;
        result.energy = float3(0.0);
        result.tag = 0u;
        if (ended)
        {
            acc = float3(float(i), float(thread), 1.0);
            result.tag = 1u;
        }
        InputItem item = gParams.inputs[(thread + i + gParams.seed) % max(gParams.count, 1u)];
        ended = item.flags == 0u;
        if (ended)
        {
            gParams.samples[sampleBase + i] = result;
            continue;
        }
        if ((item.flags & 2u) != 0u)
        {
            acc *= item.value;
            gParams.samples[sampleBase + i] = result;
            continue;
        }
        result.energy = acc * item.value;
        result.tag |= (i << 8);
        gParams.samples[sampleBase + i] = result;
        acc = normalize(acc + item.value);
    }
}
