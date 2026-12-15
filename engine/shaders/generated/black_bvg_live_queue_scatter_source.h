R"BH(#version 450
layout(local_size_x=64) in;
layout(std430,binding=0) readonly buffer Keys{uint keys[];};
layout(std430,binding=1) buffer Histogram{uint hist[];};
layout(std430,binding=2) buffer Queue{uint ids[];};
void main(){uint id=gl_GlobalInvocationID.x;if(id>=keys.length())return;uint k=keys[id];
 if(k>=hist.length()||ids[0]==0u)return;uint j=atomicAdd(hist[k],1u);if(j<ids[0]&&j+2u<ids.length())ids[j+2u]=id;}
)BH"
