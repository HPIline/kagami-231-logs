struct MeshVertex
{
    float4 position : SV_Position;
    float3 color : COLOR0;
};

[outputtopology("triangle")]
[numthreads(3, 1, 1)]
[shader("mesh")]
void meshMain(
    uint tid : SV_GroupIndex,
    out vertices MeshVertex verts[3],
    out indices uint3 tris[1])
{
    SetMeshOutputCounts(3, 1);

    const float2 positions[3] = {
        float2(0.0, -0.5),
        float2(0.5, 0.5),
        float2(-0.5, 0.5),
    };
    const float3 colors[3] = {
        float3(1.0, 0.0, 0.0),
        float3(0.0, 1.0, 0.0),
        float3(0.0, 0.0, 1.0),
    };

    verts[tid].position = float4(positions[tid], 0.0, 1.0);
    verts[tid].color = colors[tid];

    if (tid == 0)
    {
        tris[0] = uint3(0, 1, 2);
    }
}

[shader("fragment")]
float4 fragmentMain(MeshVertex input) : SV_Target
{
    return float4(input.color, 1.0);
}
