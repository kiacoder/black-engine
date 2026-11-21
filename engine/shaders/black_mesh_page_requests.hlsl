StructuredBuffer<uint> selectedClusters : register(t0);
StructuredBuffer<uint> pageTable : register(t1);
RWStructuredBuffer<uint> pageFlags : register(u0);
RWStructuredBuffer<uint> pageRequests : register(u1);

static const uint kOverflowBit = 0x80000000u;

void PoisonRequests() {
    uint ignored;
    InterlockedOr(pageRequests[0], kOverflowBit, ignored);
}

bool TryReserveRequest(uint capacity, out uint slot) {
    slot = 0u;
    uint observed = pageRequests[0];
    [loop] for (;;) {
        if ((observed & kOverflowBit) != 0u) return false;
        if (observed >= capacity) {
            PoisonRequests();
            return false;
        }
        uint original;
        InterlockedCompareExchange(
            pageRequests[0], observed, observed + 1u, original);
        if (original == observed) {
            slot = observed;
            return true;
        }
        observed = original;
    }
}

[numthreads(64, 1, 1)]
void main(uint3 dispatchId : SV_DispatchThreadID) {
    uint encodedSelected = selectedClusters[0];
    if ((encodedSelected & kOverflowBit) != 0u) {
        PoisonRequests();
        return;
    }

    uint id = dispatchId.x;
    if (id >= encodedSelected) return;

    uint clusterCount = pageTable[0];
    uint pageCount = pageTable[1];
    uint clusterId = selectedClusters[id + 1u];
    if (clusterId >= clusterCount || pageCount == 0u) {
        PoisonRequests();
        return;
    }

    uint pageId = pageTable[clusterId + 2u];
    if (pageId >= pageCount) {
        PoisonRequests();
        return;
    }
    uint residencyOffset = clusterCount + 2u;
    if (pageTable[residencyOffset + pageId] != 0u) return;

    uint originalFlag;
    InterlockedCompareExchange(pageFlags[pageId], 0u, 1u, originalFlag);
    if (originalFlag != 0u) return;

    uint slot;
    if (!TryReserveRequest(pageCount, slot)) return;
    pageRequests[slot + 1u] = pageId;
}
