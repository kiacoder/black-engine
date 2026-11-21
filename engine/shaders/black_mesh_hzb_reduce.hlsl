StructuredBuffer<float> depthInput : register(t0);
StructuredBuffer<uint> params : register(t1);
RWStructuredBuffer<float> pyramid : register(u0);

[numthreads(8, 8, 1)]
void main(uint3 dispatchId : SV_DispatchThreadID) {
    uint x = dispatchId.x;
    uint y = dispatchId.y;
    uint sourceKind = params[0];
    uint sourceOffset = params[1];
    uint sourceWidth = params[2];
    uint sourceHeight = params[3];
    uint sourceStride = params[4];
    uint destinationOffset = params[5];
    uint destinationWidth = params[6];
    uint destinationHeight = params[7];
    if (x >= destinationWidth || y >= destinationHeight) return;

    float value;
    if (sourceKind == 0u) {
        value = depthInput[y * sourceStride + x];
    } else {
        uint x0 = x * 2u;
        uint y0 = y * 2u;
        uint x1 = min(x0 + 1u, sourceWidth - 1u);
        uint y1 = min(y0 + 1u, sourceHeight - 1u);
        float a = pyramid[sourceOffset + y0 * sourceWidth + x0];
        float b = pyramid[sourceOffset + y0 * sourceWidth + x1];
        float c = pyramid[sourceOffset + y1 * sourceWidth + x0];
        float d = pyramid[sourceOffset + y1 * sourceWidth + x1];
        value = max(max(a, b), max(c, d));
    }
    pyramid[destinationOffset + y * destinationWidth + x] = value;
}
