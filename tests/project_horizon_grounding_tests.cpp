#include "../apps/engine/project_horizon_game.h"
#include "../apps/engine/app_runtime_policy.h"
#include "../apps/engine/app_input_policy.h"
#include "../apps/engine/scene_editor_model.h"
#include "env.h"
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
        if(black::ParseEnvFlag("1")!=true||black::ParseEnvFlag("0")!=false||
           black::ParseEnvFlag("yes")||black::ParseEnvFloat("nan",0,10)||
           black::ParseEnvFloat("3junk",0,10)||black::ParseEnvFloat("11",0,10)||
           black::ParseEnvFloat("4.25",0,10)!=4.25f)return 52;
        app::InputState input;
        using app::Action;
        if(input.Handle('W',true)||input.Down(Action::Forward))return 41;
        input.Focus(true);
        if(!input.Handle('W',true)||!input.Down(Action::Forward))return 42;
        input.Focus(false);
        if(input.Down(Action::Forward)||input.Handle('W',true))return 43;
        input.Focus(true);
        if(input.Down(Action::Forward))return 44;
        input.Handle('W',true);input.Compose(true);
        if(input.Down(Action::Forward)||input.Handle('W',true))return 45;
        input.Compose(false);
        if(input.Down(Action::Forward))return 46;
        if(!input.Configure("forward=UP;look_up=W")||input.Configure("forward=R")||
           input.Configure("forward=LEFT"))return 47;
        if(!input.Handle(0x26,true)||!input.Down(Action::Forward)||input.Down(Action::LookUp))return 48;
        input.Handle(0x26,false);
        if(input.Any())return 49;
        input.Pad({true,9000,10000,-10000,10000,true,false,true});
        if(!input.Down(Action::Forward)||!input.Down(Action::Right)||!input.Down(Action::LookUp)||
           !input.Down(Action::LookLeft)||!input.Down(Action::Rise)||!input.Down(Action::Sprint))return 50;
        input.Pad({});
        if(input.Any())return 51;
        std::cout<<"Message-owned remapped input, focus/IME release and gamepad mapping checks passed\n";
        const auto args=app::ParseArguments(L"  --verify-horizon-assets --no-dialog  \t");
        if(!args.valid||!args.verifyHorizon||!args.noDialogs||app::ParseArguments(L"--typo").valid||
           !app::ParseArguments(L"--verify-render-retry ").verifyRenderRetry)return 39;
        if(app::MouseY((std::numeric_limits<int>::min)(),true)!=(std::numeric_limits<int>::max)()||
           app::MouseY(25,true)!=-25||app::MouseY(-25,false)!=-25)return 40;
        using app::SelectBackend;
        if(!SelectBackend(L"",true).valid||SelectBackend(L"",true).api!=rhi::Api::Vulkan||
           SelectBackend(L"",false).api!=rhi::Api::Direct3D||
           SelectBackend(L"D3D11",true).generation.major!=11||
           SelectBackend(L"d3d9",false).generation.major!=9||
           SelectBackend(L"opengl",true).api!=rhi::Api::OpenGL||
           !SelectBackend(L"direct3d",false).valid||
           SelectBackend(L"vuklan",false).valid)return 32;
        app::RenderRetry retry;
        const auto now=app::RenderRetry::Clock::now();
        if(!retry.Ready(now))return 33;
        retry.Failure(now);
        if(retry.Ready(now)||retry.WaitMs(now,1000)!=250||
           !retry.Ready(now+std::chrono::milliseconds(250)))return 34;
        retry.Failure(now+std::chrono::milliseconds(250));
        if(retry.Ready(now+std::chrono::milliseconds(749))||
           !retry.Ready(now+std::chrono::milliseconds(750)))return 35;
        retry.Failure(now+std::chrono::milliseconds(750));
        if(!retry.Exhausted()||retry.Ready(now+std::chrono::seconds(2)))return 36;
        retry.Reset();
        if(retry.Failures()||!retry.Ready(now))return 37;
        // A simulated screen lock lasting 20 seconds must not exhaust the
        // ordinary three-frame retry budget, nor poll faster than 250 ms.
        for(unsigned i=0;i<80;++i) {
            const auto tick=now+std::chrono::milliseconds(i*250);
            if(retry.AwaitD3D9Recovery(tick)!=(i==0)||retry.Exhausted()||
               retry.Ready(tick)||retry.WaitMs(tick,1000)!=250||
               !retry.Ready(tick+std::chrono::milliseconds(250)))return 90;
        }
        retry.Failure(now+std::chrono::seconds(20));
        if(retry.Failures()!=1||retry.Exhausted())return 91;
        retry.Reset();
        if(!retry.Ready(now))return 92;
        std::cout<<"D3D9 extended transient retry clock oracle passed\n";
        const auto path=app::BootLogPath(fs::path(L"C:/Users/Test/AppData/Local"),123);
        if(path.filename()!=L"project_horizon_boot-123.log"||
           path.parent_path().filename()!=L"Logs"||!app::BootLogPath(fs::path("relative"),123).empty())return 38;
        std::cout<<"Backend selection, bounded render retry and private boot log policy passed\n";
        // The editor model manipulates the same validated Scene as the
        // renderer, preserving shared immutable meshes and generation checks.
        Scene editable;
        auto editMesh=std::make_shared<MeshData>();
        editMesh->vertices={{{0,0,0},{1,0,0}},{{1,0,0},{1,0,0}},{{0,1,0},{1,0,0}}};
        editMesh->indices={0,1,2};
        editMesh->material=std::make_shared<horizon::MaterialAssetV1>();
        const auto ea=editable.Add({editMesh}),eb=editable.Add({editMesh});
        auto snapshot=app::ReadEntity(editable,ea);
        if(!ea||!eb||!snapshot)return 53;
        auto values=app::ReadEdit(*snapshot);values.translation[0]=1;
        if(app::ApplyEntityEdit(editable,*snapshot,values)!=app::EditorResult::Applied||
           editable.GetMesh(ea)!=editable.GetMesh(eb))return 54;
        if(app::ApplyEntityEdit(editable,*snapshot,values)!=app::EditorResult::Stale)return 55;
        snapshot=app::ReadEntity(editable,ea);values=app::ReadEdit(*snapshot);
        values.material.roughness=2;
        const auto revBefore=editable.Revision();
        if(app::ApplyEntityEdit(editable,*snapshot,values)!=app::EditorResult::Invalid||editable.Revision()!=revBefore)return 56;
        values.material.roughness=.7f;values.material.color[0]=.2f;
        if(app::ApplyEntityEdit(editable,*snapshot,values)!=app::EditorResult::Applied||
           editable.GetMesh(ea)==editable.GetMesh(eb)||editable.GetMesh(eb)->material->baseColorFactor[0]!=1.f)return 57;
        snapshot=app::ReadEntity(editable,ea);
        if(!editable.Remove(ea)||!editable.Add({editMesh})||
           app::ApplyEntityEdit(editable,*snapshot,app::ReadEdit(*snapshot))!=app::EditorResult::Stale)return 58;
        const auto priorSky=app::ReadSky(editable);
        auto skyEdit=priorSky;skyEdit.miePhase=2;
        if(app::ApplySkyEdit(editable,priorSky,skyEdit)!=app::EditorResult::Invalid||
           app::ReadSky(editable)!=priorSky)return 59;
        skyEdit.miePhase=.5f;skyEdit.groundY=3;skyEdit.atmosphereEnabled=true;
        if(app::ApplySkyEdit(editable,priorSky,skyEdit)!=app::EditorResult::Applied||
           app::ReadSky(editable)!=skyEdit||app::ApplySkyEdit(editable,priorSky,skyEdit)!=app::EditorResult::Stale)return 60;
        std::cout<<"Editor scene transform/material/sky validation, owner isolation and stale handles passed\n";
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
        ProjectHorizonGame cliff;Scene cliffScene;
        if(!cliff.terrain_.Build(Surface(10,30,0,10),item)||
           !cliff.cliffTerrain_.Build(Surface(30,60,0,20),item))return 16;
        cliff.position_={29.9f,10.15f,0};cliff.grounded_=false;cliff.verticalVelocity_=3.f;
        if(!cliff.CreatePlayer(cliffScene))return 17;
        cliff.Update(cliffScene,.05f,false,false,false,true,false,false,0);
        if(cliff.position_.x>=30||cliff.position_.y>=20||cliff.grounded_)return 18;
        // A genuine jump from above the ledge still crosses and lands on it.
        cliff.position_={29.9f,20.2f,0};cliff.verticalVelocity_=-1.f;cliff.grounded_=false;
        cliff.Update(cliffScene,.05f,false,false,false,true,false,false,0);
        if(cliff.position_.x<=30||cliff.position_.y<20)return 19;
        for(int i=0;i<120&&!cliff.grounded_;++i)
            cliff.Update(cliffScene,.016f,false,false,false,false,false,false,0);
        if(!cliff.grounded_||std::abs(cliff.position_.y-20)>.001f)return 31;
        std::cout<<"Airborne cliff blocked; cleared ledge crossed and landed\n";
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
