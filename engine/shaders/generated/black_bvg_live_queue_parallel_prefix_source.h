R"BH(#version 450
layout(local_size_x=256) in;
layout(std430,binding=0) buffer Histogram{uint hist[];};
layout(std430,binding=1) buffer Queue{uint ids[];};
layout(std430,binding=2) buffer Args{uint args[];};
shared uint sums[256];
void main(){
 uint lane=gl_LocalInvocationID.x,base=lane*9u;
 uint localPrefix[9];uint total=0u;
 for(uint j=0u;j<9u;++j){localPrefix[j]=total;total+=hist[base+j];}
 sums[lane]=total;barrier();
 for(uint stride=1u;stride<256u;stride*=2u){
  uint add=lane>=stride?sums[lane-stride]:0u;
  barrier();sums[lane]+=add;barrier();
 }
 uint offset=lane==0u?0u:sums[lane-1u];
 for(uint j=0u;j<9u;++j)hist[base+j]=offset+localPrefix[j];
 if(lane==255u){
  uint n=sums[lane];ids[1]=n;ids[0]=n<=ids.length()-2u?n:0u;
  args[0]=(ids[0]+31u)/32u;args[1]=1u;args[2]=1u;
 }
}
)BH"
