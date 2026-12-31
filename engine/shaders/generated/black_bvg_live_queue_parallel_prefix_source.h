R"BH(#version 450
layout(local_size_x=256) in;
layout(std430,binding=0) buffer Histogram{uint hist[];};
layout(std430,binding=1) buffer Queue{uint ids[];};
layout(std430,binding=2) buffer Args{uint args[];};
shared uint sums[256];
// Saturation is associative for nonnegative uint values and prevents a
// wrapped total from admitting an invalid queue after overflows.
uint saturatingAdd(uint a,uint b){return b>0xffffffffu-a?0xffffffffu:a+b;}
void main(){
 if(any(notEqual(gl_WorkGroupID,uvec3(0u))))return;
 uint lane=gl_LocalInvocationID.x,base=lane*9u;
 uint queueWords=uint(ids.length()),argWords=uint(args.length());
 // The compact classifier ABI is exactly 2304 bins. A mismatched range
 // cannot safely be scanned or traced; clear any available dispatch header.
 // This branch is uniform across the workgroup before the first barrier.
 if(uint(hist.length())!=2304u||queueWords<2u||argWords<3u){
  if(lane==0u){
   if(queueWords>0u)ids[0]=0u;
   if(queueWords>1u)ids[1]=0u;
   if(argWords>0u)args[0]=0u;
   if(argWords>1u)args[1]=1u;
   if(argWords>2u)args[2]=1u;
  }
  return;
 }
 uint localPrefix[9];uint total=0u;
 for(uint j=0u;j<9u;++j){localPrefix[j]=total;total=saturatingAdd(total,hist[base+j]);}
 sums[lane]=total;barrier();
 for(uint stride=1u;stride<256u;stride*=2u){
  uint add=lane>=stride?sums[lane-stride]:0u;
  barrier();sums[lane]=saturatingAdd(sums[lane],add);barrier();
 }
 uint offset=lane==0u?0u:sums[lane-1u];
 for(uint j=0u;j<9u;++j)hist[base+j]=saturatingAdd(offset,localPrefix[j]);
 if(lane==255u){
  uint n=sums[lane],capacity=queueWords-2u;
  // Preserve the existing all-or-nothing queue contract: a truncated
  // prefix would otherwise invalidate scatter bucket offsets/trace slots.
  ids[1]=n;ids[0]=n<=capacity?n:0u;
  args[0]=ids[0]/32u+(ids[0]%32u!=0u?1u:0u);args[1]=1u;args[2]=1u;
 }
}
)BH"
