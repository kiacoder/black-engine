#include "black_intelligence.h"
#include <iostream>
#include <locale>
#include <memory>
using namespace black;
using namespace black::intelligence;
int main(){
    // Disposable built-in asset only, no input path or provider connection.
    Scene scene;
    auto mesh=std::make_shared<MeshData>();
    mesh->vertices={{{0,0,0},{1,1,1}},{{1,0,0},{1,1,1}},{{0,1,0},{1,1,1}}};
    mesh->indices={0,1,2};
    if(!scene.Add(MeshInstance{mesh}))return 1;
    MeshInstance second{mesh};second.world.at(3,0)=2.f;
    if(!scene.Add(second))return 1;
    SessionV1 s;std::uint64_t session=0;
    if(s.Open(scene,{true,false},session)!=ErrorV1::ok)return 1;
    ScenePageV1 page;SceneDiagnosticsV1 d;
    if(s.ReadScene({kProtocolV1,session,1},scene,{},64,page)!=ErrorV1::ok||
       s.ReadDiagnostics({kProtocolV1,session,2},scene,d)!=ErrorV1::ok||page.more)return 1;
    std::cout.imbue(std::locale::classic());
    std::cout<<"{\"fixture\":\"disposable\",\"diagnostics\":{\"sceneIdentity\":\""<<d.identity
             <<"\",\"revision\":\""<<d.revision<<"\",\"entities\":"<<d.entities
             <<",\"localLights\":"<<d.localLights<<",\"sunEnabled\":"<<(d.sunEnabled?"true":"false")
             <<"},\"scene\":{\"records\":[";
    for(std::uint32_t i=0;i<page.count;++i){
        const auto& e=page.records[i];if(i)std::cout<<',';
        std::cout<<"{\"index\":"<<e.entity.index<<",\"generation\":"<<e.entity.generation
                 <<",\"triangles\":"<<e.triangles<<",\"world\":[";
        for(unsigned j=0;j<16;++j){if(j)std::cout<<',';std::cout<<e.world.values[j];}
        std::cout<<"],\"material\":"<<(e.material?"true":"false")<<",\"blackMeshLod\":"<<(e.blackMeshLod?"true":"false")<<'}';
    }
    std::cout<<"]}}\n";
    return s.Revoke()==ErrorV1::ok?0:1;
}
