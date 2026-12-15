R"BH(#version 450
layout(local_size_x=64) in;
layout(std430,binding=0) buffer Result{uint results[];};
layout(std430,binding=1) buffer Histogram{uint hist[];};
layout(std430,binding=2) buffer Queue{uint ids[];};
void main(){
 uint id=gl_GlobalInvocationID.x;
 uint pixels=results.length()-8u*(ids.length()-2u);if(id>=pixels)return;
 uint key=results[id];results[id]=0u;
 if(key==0u||key>hist.length()||ids[0]==0u)return;
 uint j=atomicAdd(hist[key-1u],1u);if(j<ids[0]&&j+2u<ids.length())ids[j+2u]=id;
}
)BH"
