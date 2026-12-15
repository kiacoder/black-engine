#include "black_bvg_frustum.h"
#include <random>
#include <iostream>
using namespace black::math;
int main(){
    const auto p=PerspectiveFovRH(1.0f,1.77f,.1f,100.f);
    float lo[3]={-1,-1,-5},hi[3]={1,1,-3};
    if(BvgBoxOutsideFrustum(lo,hi,p))return 1;
    lo[0]=100;hi[0]=101;if(!BvgBoxOutsideFrustum(lo,hi,p))return 2;
    lo[0]=-1;hi[0]=1;lo[2]=1;hi[2]=2;if(!BvgBoxOutsideFrustum(lo,hi,p))return 3;
    lo[2]=-.2f;hi[2]=.2f;if(BvgBoxOutsideFrustum(lo,hi,p))return 4;
    std::mt19937 rng(120);std::uniform_real_distribution<float>d(-100,100),size(.001f,15.f);
    unsigned culled=0;
    for(unsigned i=0;i<100000;++i){
        for(int j=0;j<3;++j){lo[j]=d(rng);hi[j]=lo[j]+size(rng);}
        if(!BvgBoxOutsideFrustum(lo,hi,p))continue;
        ++culled;unsigned common=63;
        for(unsigned k=0;k<8;++k){
            double v[4]={k&1?hi[0]:lo[0],k&2?hi[1]:lo[1],k&4?hi[2]:lo[2],1},c[4]{};
            for(int j=0;j<4;++j)for(int a=0;a<4;++a)c[j]+=v[a]*p.at(a,j);
            unsigned mask=0;for(int a=0;a<3;++a){if(c[a]<(a==2?0:-c[3]))mask|=1u<<(2*a);if(c[a]>c[3])mask|=1u<<(2*a+1);}
            common&=mask;
        }
        if(!common)return 5;
    }
    lo[0]=std::numeric_limits<float>::quiet_NaN();if(BvgBoxOutsideFrustum(lo,hi,p))return 6;
    std::cout<<"100000 boxes, "<<culled<<" conservative rejects, zero disagreement\n";
    return 0;
}
