#pragma once
#include "skin_deform.h"
#include <cmath>
#include <cstdint>

namespace black::test::skin_scale {
struct Scenario {
    const char* name;
    std::uint32_t width, height, joints, characters, frames;
};

inline MeshData makeMesh(const Scenario& s) {
    MeshData mesh;
    const auto count=s.width*s.height;
    mesh.vertices.reserve(count);
    mesh.normals.reserve(count);
    mesh.tangents.reserve(count);
    mesh.jointIndices.reserve(count);
    mesh.jointWeights.reserve(count);
    for(std::uint32_t y=0;y<s.height;++y) {
        for(std::uint32_t x=0;x<s.width;++x) {
            const float px=2.f*static_cast<float>(x)/static_cast<float>(s.width-1)-1.f;
            const float py=2.f*static_cast<float>(y)/static_cast<float>(s.height-1);
            const auto j=(y*s.joints/s.height+x/16u)%s.joints;
            mesh.vertices.push_back({{px,py,0.f},{.3f,.6f,.9f}});
            mesh.normals.push_back({0.f,0.f,1.f});
            mesh.tangents.push_back({1.f,0.f,0.f,1.f});
            mesh.jointIndices.push_back({static_cast<std::uint16_t>(j),
                static_cast<std::uint16_t>((j+1u)%s.joints),static_cast<std::uint16_t>((j+2u)%s.joints),
                static_cast<std::uint16_t>((j+3u)%s.joints)});
            mesh.jointWeights.push_back({.4f,.3f,.2f,.1f});
            if(y+1u<s.height && x+1u<s.width) {
                const auto a=y*s.width+x, b=a+1u, c=a+s.width, d=c+1u;
                mesh.indices.insert(mesh.indices.end(),{a,b,c,b,d,c});
            }
        }
    }
    return mesh;
}

inline void fillPalette(std::vector<math::Mat4>& palette, std::uint32_t character, std::uint32_t frame) {
    for(std::size_t j=0;j<palette.size();++j) {
        const double phase=static_cast<double>(j)*.059+static_cast<double>(frame)*.12+
            static_cast<double>(character)*.37;
        const float angle=.24f*static_cast<float>(std::sin(phase));
        const float sine=std::sin(angle), cosine=std::cos(angle);
        math::Mat4 a{};
        a.at(0,0)=cosine; a.at(0,1)=sine;
        a.at(1,0)=-sine; a.at(1,1)=cosine;
        a.at(2,2)=1.f; a.at(3,3)=1.f;
        a.at(3,0)=static_cast<float>(character%8u)*3.f+.15f*static_cast<float>(std::sin(phase));
        a.at(3,1)=static_cast<float>(character/8u)*3.f+.12f*static_cast<float>(std::cos(phase));
        a.at(3,2)=.08f*static_cast<float>(std::sin(phase*.5));
        palette[j]=a;
    }
}

inline std::vector<Scenario> Cases(bool full){
    return {{"single-medium-rig",64,64,128,1,full?120u:4u},
        {"single-large-rig",256,256,256,1,full?60u:3u},
        {"crowd-16",64,64,128,16,full?60u:3u},
        {"crowd-32",64,64,128,32,full?60u:3u}};
}
}
