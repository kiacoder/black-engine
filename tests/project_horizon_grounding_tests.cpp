#include "../apps/engine/project_horizon_game.h"
#include <iostream>
#include <cstdlib>
#include "rhi_test_common.h"

namespace black {
struct ProjectHorizonGroundingTest {
    static MeshData Surface(float x0,float x1,float slope,float base) {
        MeshData m;
        for(float z:{-5.f,5.f})for(float x:{x0,x1})
            m.vertices.push_back({{x,base+slope*(x-x0),z},{1,1,1}});
        m.indices={0,2,1,1,2,3};
        return m;
    }
    static bool CheckPose(ProjectHorizonGame& game,Scene& scene,const char* name) {
        game.UpdateParts(scene);
        float minClearance=1e30f;
        for(const auto& part:game.parts_)if(part.animation==13||part.animation==14) {
            math::Mat4 world;
            if(!scene.GetTransform(part.handle,world))return false;
            const auto mesh=scene.GetMesh(part.handle);
            if(!mesh)return false;
            for(const auto& v:mesh->vertices) {
                const auto& p=v.position;
                const float x=p[0]*world.at(0,0)+p[1]*world.at(1,0)+p[2]*world.at(2,0)+world.at(3,0);
                const float y=p[0]*world.at(0,1)+p[1]*world.at(1,1)+p[2]*world.at(2,1)+world.at(3,1);
                const float z=p[0]*world.at(0,2)+p[1]*world.at(1,2)+p[2]*world.at(2,2)+world.at(3,2);
                minClearance=(std::min)(minClearance,y-game.GroundAt(x,z));
            }
        }
        std::cout<<name<<" clearance="<<minClearance<<"\n";
        return std::abs(minClearance)<.025f;
    }
    // Optional real-scene hidden-window capture, not part of the CPU CTest.
    static int Capture() {
        ProjectHorizonGame game;Scene scene;std::string error;
        if(!game.Load(scene,fs::current_path(),error)){std::cerr<<error;return 20;}
        auto hwnd=rhi_test::CreateHiddenWindow(L"Project Horizon contact qualification");
        if(!hwnd)return 21;
        struct Guard{HWND h;~Guard(){DestroyWindow(h);}} guard{hwnd};
        Renderer r;r.SetGpuHint("nvidia");r.SetVsync(false);r.SetVerificationReadbackEnabled(true);
        auto options=game.RendererOptions();options.verifyLinearHdr=true;options.verifyWeatherHdr=true;
        const char* bias=std::getenv("BLACK_HORIZON_CONTACT_BIAS");
        if(bias)options.nativeShadowReceiverBiasV1=std::stof(bias);
        const bool cold=std::getenv("BLACK_HORIZON_CONTACT_COLD")!=nullptr;
        const std::string suffix=(bias?std::string("_bias")+bias:"")+(cold?std::string("_cold"):"");
        std::cout<<"receiver bias="<<options.nativeShadowReceiverBiasV1<<"\n";
        if(!r.Initialize(hwnd,960,540,rhi::Api::Vulkan,options)){std::cerr<<r.LastError();return 22;}
        if(game.HasLights()&&!r.SetLocalLightPolicyV1(LocalLightPolicyV1::Clustered))return 23;
        const auto p=game.position_;
        r.SetProjection(math::PerspectiveFovRH(55.f*.01745329252f,960.f/540.f,.12f,100000.f));
        r.SetView(math::LookAtRH({p.x-3.8f,p.y+2.1f,p.z+3.1f},{p.x,p.y+.85f,p.z},{0,1,0}));
        auto capture=[&](const char* name){
            std::vector<std::uint8_t> rgba;
            if(!r.Render(scene)||!r.LastVerificationFramePixels(rgba)||rgba.size()!=960*540*4){std::cerr<<r.LastError();return false;}
            const auto diag=r.Diagnostics();
            std::cout<<name<<" pages="<<diag.sunClipmapPagesDrawn<<" triangles="<<diag.sunShadowSubmittedTriangles<<"\n";
            auto path=fs::path("artifacts/project-horizon/captures")/(std::string(name)+suffix);
            std::ofstream out(path,std::ios::binary);
            out.write(reinterpret_cast<const char*>(rgba.data()),static_cast<std::streamsize>(rgba.size()));
            return bool(out);
        };
        if(!cold&&!capture("dec08_batch3_contact_empty"))return 24;
        if(!game.CreatePlayer(scene)||!CheckPose(game,scene,"real terrain spawn"))return 25;
        if(!capture("dec08_batch3_contact_player"))return 26;
        return 0;
    }
    static int Run() {
        ProjectHorizonGame game;Scene scene;
        ProjectHorizonGame::Item item{};
        if(!game.terrain_.Build(Surface(10,30,0,10),item)||
           !game.cliffTerrain_.Build(Surface(30,60,.2f,10),item))return 1;
        if(std::abs(game.GroundAt(20,0)-10)>.001f||
           std::abs(game.GroundAt(40,0)-12)>.001f)return 2;
        game.position_={20,10,0};game.grounded_=true;
        if(!game.CreatePlayer(scene))return 3;
        for(float yaw:{0.f,1.f,3.14159265f}) {
            game.playerYaw_=yaw;
            if(!CheckPose(game,scene,"flat idle"))return 4;
        }
        game.position_={40,12,0};
        for(float yaw:{0.f,1.f,3.14159265f}) {
            game.playerYaw_=yaw;
            if(!CheckPose(game,scene,"cliff slope idle"))return 5;
            game.moveBlend_=1;game.sprintBlend_=.5f;
            for(float phase:{0.f,.7f,1.57f,3.14f,4.71f})
                {game.walkPhase_=phase;if(!CheckPose(game,scene,"cliff locomotion"))return 6;}
            game.moveBlend_=game.sprintBlend_=0;
        }
        const float initial=game.position_.y;
        game.Update(scene,.016f,false,false,false,false,false,true,0);
        if(game.grounded_||game.position_.y<=initial)return 7;
        for(int i=0;i<120&&!game.grounded_;++i)
            game.Update(scene,.016f,false,false,false,false,false,false,0);
        if(!game.grounded_||std::abs(game.position_.y-initial)>.001f||
           !CheckPose(game,scene,"landing"))return 8;
        const math::Vec3 target{20,11.36f,0}, direction{1,0,0};
        if(std::abs(game.CameraDistance(target,direction)-4.35f)>.001f)return 9;
        game.obstacles_.push_back({22,23,-1,1,10,14,0,0,0,false});
        const float box=game.CameraDistance(target,direction);
        if(box<1.70f||box>1.79f)return 10;
        if(std::abs(game.CameraDistance(target,{-1,0,0})-4.35f)>.001f)return 11;
        game.obstacles_.clear();
        game.obstacles_.push_back({0,0,0,0,10,14,22,0,.4f,true});
        const float tree=game.CameraDistance(target,direction);
        if(tree<1.30f||tree>1.39f)return 12;
        game.obstacles_.clear();
        const float ground=game.CameraDistance(target,{0,-1,0});
        if(ground<1.13f||ground>1.15f)return 13;
        const auto limb=game.LimbMesh(game.Material({1,1,1,1},0,.5f),.4f,.12f,.08f,.01f);
        if(!limb||!ValidateMeshAttributeStreams(*limb))return 14;
        if(limb->normals[4*17][1]>=0||limb->normals[155][1]!=1.f||limb->normals[172][1]!=-1.f)return 15;
        std::cout<<"Camera collision and limb normal checks passed\n";
        std::cout<<"Grounding checks passed\n";return 0;
    }
};
}
int main(int argc,char** argv){
    if(argc==3&&std::string(argv[1])=="--validate-assets") {
        std::size_t count=0,failed=0;
        for(const auto& entry:std::filesystem::directory_iterator(argv[2])) {
            if(!entry.is_regular_file()||entry.path().extension()!=".glb")continue;
            ++count;
            black::MeshData mesh;std::string error;
            if(!black::ImportGlbMeshV1(entry.path().wstring(),mesh,error)||!mesh.material||
               mesh.normals.size()!=mesh.vertices.size()||mesh.texcoords0.size()!=mesh.vertices.size()||
               !black::ValidateMeshAttributeStreams(mesh)){
                ++failed;std::cerr<<"FAIL "<<entry.path().filename().string()<<" "<<error<<"\n";
            } else std::cout<<"PASS "<<entry.path().filename().string()<<" "<<mesh.indices.size()/3<<" triangles\n";
        }
        std::cout<<"Asset import: "<<(count-failed)<<"/"<<count<<" passed\n";
        return count&&failed==0?0:30;
    }
    return argc==2&&std::string(argv[1])=="--capture"?black::ProjectHorizonGroundingTest::Capture():black::ProjectHorizonGroundingTest::Run();
}
