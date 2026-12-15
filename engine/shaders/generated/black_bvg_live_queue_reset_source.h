R"BH(#version 450
layout(local_size_x=64) in;
layout(std430,binding=0) buffer Histogram{uint hist[];};
void main(){uint i=gl_GlobalInvocationID.x;if(i<hist.length())hist[i]=0u;}
)BH"
