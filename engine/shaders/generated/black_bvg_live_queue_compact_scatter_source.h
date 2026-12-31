R"BH(#version 450
layout(local_size_x=64) in;
layout(std430,binding=0) buffer Result{uint results[];};
layout(std430,binding=1) buffer Histogram{uint hist[];};
layout(std430,binding=2) buffer Queue{uint ids[];};
void main(){
 if(gl_GlobalInvocationID.y!=0u||gl_GlobalInvocationID.z!=0u)return;
 uint id=gl_GlobalInvocationID.x;
 uint resultWords=uint(results.length()),queueWords=uint(ids.length());
 // Keep the three-buffer ABI. Derive the exact pixel extent only after
 // proving the two-word header and eight-word-per-slot reserve fit.
 if(queueWords<2u)return;
 uint capacity=queueWords-2u;
 if(capacity>resultWords/8u)return;
 uint accepted=ids[0];
 if(accepted>capacity)return;
 uint pixels=resultWords-8u*capacity;
 if(id>=pixels)return;
 uint key=results[id];results[id]=0u;
 if(key==0u||key>uint(hist.length())||accepted==0u)return;
 uint j=atomicAdd(hist[key-1u],1u);
 // j+2 cannot wrap because the validated capacity is queueWords-2.
 if(j<accepted&&j<capacity)ids[j+2u]=id;
}
)BH"
