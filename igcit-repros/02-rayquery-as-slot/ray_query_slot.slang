// Minimal shader comparing RayQuery hits against:
//   gTlas[0] (descriptor array element 0)
//   gTlas[1] (descriptor array element 1)
//   RaytracingAccelerationStructure(gParams.tlasAddr) (device address)
//
// All elements of gTlas[0..15] are bound to the same TLAS on the host.

struct PushConstants
{
    uint64_t tlasAddr;
};

[[vk::push_constant]] PushConstants gParams;
[[vk::binding(0, 0)]] RaytracingAccelerationStructure gTlas[16];
[[vk::binding(1, 0)]] RWStructuredBuffer<uint> gOut;

uint traceOnce(RaytracingAccelerationStructure as)
{
    RayDesc ray;
    ray.Origin = float3(0.0, 0.0, -1.0);
    ray.Direction = float3(0.0, 0.0, 1.0);
    ray.TMin = 0.0;
    ray.TMax = 10.0;

    RayQuery<RAY_FLAG_FORCE_OPAQUE> q;
    q.TraceRayInline(as, RAY_FLAG_NONE, 0xFF, ray);
    q.Proceed();
    return q.CommittedStatus() == COMMITTED_TRIANGLE_HIT ? 1u : 0u;
}

[shader("compute")]
[numthreads(1, 1, 1)]
void main()
{
    gOut[0] = traceOnce(gTlas[0]);
    gOut[1] = traceOnce(gTlas[1]);
    gOut[2] = traceOnce(gTlas[2]);
    gOut[3] = traceOnce(RaytracingAccelerationStructure(gParams.tlasAddr));
}
