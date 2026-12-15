R"BH(#version 450
layout(local_size_x=1) in;
layout(std430,binding=0) buffer Histogram{uint hist[];};
layout(std430,binding=1) buffer Queue{uint ids[];};
layout(std430,binding=2) buffer Args{uint args[];};
void main(){uint total=0u;for(uint i=0u;i<hist.length();++i){uint n=hist[i];hist[i]=total;total+=n;}
 ids[1]=total;ids[0]=total<=ids.length()-2u?total:0u;args[0]=(ids[0]+31u)/32u;args[1]=1u;args[2]=1u;}
)BH"
