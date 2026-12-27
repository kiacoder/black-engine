// CPU-only regression of the exact WebGL1 logical index patch planner.
#include "rhi/rhi_webgl_buffer_contract.h"
#include <cassert>
#include <iostream>
#include <limits>
#include <vector>

using namespace black::rhi::detail;
int main(){
    std::vector<std::uint8_t> shadow={1,0,0,0,2,0,0,0,3,0,0,0};
    std::size_t first=99;
    std::vector<std::uint16_t> converted={999};
    const std::uint8_t cross[]={0,7,0};
    assert(PrepareWebGL1IndexPatch(shadow,3,cross,first,converted));
    assert(first==0&&converted==std::vector<std::uint16_t>({1,7}));
    assert(shadow==std::vector<std::uint8_t>({1,0,0,0,2,0,0,0,3,0,0,0}));
    // Valid first word but invalid later word must not publish either.
    const std::uint8_t invalid[]={9,0,0,0,5,0,1,0};
    assert(!PrepareWebGL1IndexPatch(shadow,0,invalid,first,converted));
    assert(first==0&&converted==std::vector<std::uint16_t>({1,7}));
    const std::uint8_t maxIndex[]={255,255};
    assert(PrepareWebGL1IndexPatch(shadow,8,maxIndex,first,converted));
    assert(first==2&&converted==std::vector<std::uint16_t>({65535}));
    const std::uint8_t high=1;
    assert(!PrepareWebGL1IndexPatch(shadow,10,{&high,1},first,converted));
    assert(first==2&&converted==std::vector<std::uint16_t>({65535}));
    assert(!PrepareWebGL1IndexPatch(shadow,12,{&high,1},first,converted));
    assert(!PrepareWebGL1IndexPatch({shadow.data(),11},0,{&high,1},first,converted));
    assert(!PrepareWebGL1IndexPatch(shadow,0,{},first,converted));
    assert(WebGLBufferSizeValid(2147483647ull)&&!WebGLBufferSizeValid(2147483648ull));
    assert(!WebGLBufferSizeValid(0)&&!WebGLBufferSizeValid(std::numeric_limits<std::uint64_t>::max()));
    assert(WebGLByteRangeValid(12,11,1,&high)&&!WebGLByteRangeValid(12,12,1,&high));
    assert(!WebGLByteRangeValid(12,0,0,&high)&&!WebGLByteRangeValid(12,0,1,nullptr));
    assert(!WebGLByteRangeValid(12,std::numeric_limits<std::uint64_t>::max(),1,&high));
    std::uint32_t offset=999;
    assert(WebGL2InstanceOffset(256,64,1,2,offset)&&offset==64);
    assert(WebGL2InstanceOffset(256,64,3,1,offset)&&offset==192);
    assert(!WebGL2InstanceOffset(256,64,3,2,offset)&&offset==192);
    assert(!WebGL2InstanceOffset(256,64,4,1,offset));
    assert(!WebGL2InstanceOffset(256,32,1,1,offset));
    assert(!WebGL2InstanceOffset(256,64,0,0,offset));
    assert(!WebGL2InstanceOffset(256,64,std::numeric_limits<std::uint32_t>::max(),1,offset));
    assert(!WebGL2InstanceOffset(256,64,1,std::numeric_limits<std::uint32_t>::max(),offset));
    assert(!WebGL2InstanceOffset(63,64,0,1,offset));
    assert(WebGL2InstanceOffset(65,64,0,1,offset)&&offset==0);
    assert(!WebGL2InstanceOffset(2147483648ull,64,0,1,offset));
    std::cout<<"PASS: signed wasm32 size and byte bounds, cross-index conversion, 65535 acceptance, transactional rejection and unchanged shadow; WebGL2 firstInstance offset and range validation\n";
}
