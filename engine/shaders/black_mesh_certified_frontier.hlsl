// Exact integer-key certified frontier selection from CPU-projected errors.
StructuredBuffer<uint4> nodes : register(t0);
StructuredBuffer<uint2> clusters : register(t1);
StructuredBuffer<uint> params : register(t2);
RWStructuredBuffer<uint> output : register(u0);
bool Less(uint2 a,uint2 b){return a.y<b.y||(a.y==b.y&&a.x<b.x);}
bool Coarse(uint4 n){
    uint2 e=n.zw;
    uint2 limit=(n.y&2u)!=0u?uint2(params[2],params[3]):uint2(params[4],params[5]);
    return (n.y&1u)!=0u&&(Less(e,limit)||((n.y&2u)!=0u&&all(e==limit)));
}
[numthreads(64,1,1)]
void main(uint3 tid:SV_DispatchThreadID){
    uint id=tid.x;
    if(id>=params[1])return;
    uint2 record=clusters[id];
    uint n=record.x;
    if(record.y>1u||n>=params[0]){output[id]=2u;return;}
    bool selected=false;
    [loop] for(uint depth=0u;depth<64u;++depth){
        if(n>=params[0]){output[id]=2u;return;}
        uint4 node=nodes[n];
        if(node.y>3u||node.w>0x7fefffffu){output[id]=2u;return;}
        bool choose=Coarse(node);
        selected=depth==0u?(choose==(record.y!=0u)):selected&&!choose;
        n=node.x;
        if(n==0xffffffffu){output[id]=selected?1u:0u;return;}
    }
    output[id]=2u;
}
