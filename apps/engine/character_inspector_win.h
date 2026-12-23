#pragma once
#include "character_editor_session.h"
#include <windows.h>
#include <bcrypt.h>
#include <algorithm>
#include <array>
#include <climits>
#include <cmath>
#include <cwchar>
#include <fstream>
#include <iomanip>
#include <sstream>
#include <stdexcept>

namespace black::app {
inline std::wstring Wide(std::string_view text) {
    if(text.empty())return {};
    if(text.size()>static_cast<std::size_t>(INT_MAX))return L"<name too long>";
    const auto n=MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,text.data(),static_cast<int>(text.size()),nullptr,0);
    if(n<=0)return L"<invalid UTF-8>";
    std::wstring result(static_cast<std::size_t>(n),L'\0');
    if(!MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,text.data(),static_cast<int>(text.size()),result.data(),n))return L"<invalid UTF-8>";
    return result;
}

inline bool FileSha256(const std::filesystem::path& path,std::string& output,std::string& error) {
    struct Crypto {
        BCRYPT_ALG_HANDLE alg=nullptr;
        BCRYPT_HASH_HANDLE hash=nullptr;
        std::vector<unsigned char> obj;
        ~Crypto(){if(hash)BCryptDestroyHash(hash);if(alg)BCryptCloseAlgorithmProvider(alg,0);}
    } c;
    std::ifstream in(path,std::ios::binary);
    if(!in){error="Cannot open cooked asset for fingerprint";return false;}
    if(BCryptOpenAlgorithmProvider(&c.alg,BCRYPT_SHA256_ALGORITHM,nullptr,0)<0){error="Cannot initialize SHA-256";return false;}
    ULONG size=0,returned=0;
    if(BCryptGetProperty(c.alg,BCRYPT_OBJECT_LENGTH,reinterpret_cast<PUCHAR>(&size),sizeof(size),&returned,0)<0||size==0||size>1u<<20u){
        error="Invalid SHA-256 object size";return false;
    }
    c.obj.resize(size);
    if(BCryptCreateHash(c.alg,&c.hash,c.obj.data(),size,nullptr,0,0)<0){error="Cannot create SHA-256";return false;}
    std::array<unsigned char,65536> buffer{};
    while(in){
        in.read(reinterpret_cast<char*>(buffer.data()),static_cast<std::streamsize>(buffer.size()));
        auto count=in.gcount();
        if(count>0&&BCryptHashData(c.hash,buffer.data(),static_cast<ULONG>(count),0)<0){error="SHA-256 update failed";return false;}
    }
    if(!in.eof()){error="Cannot read cooked asset fingerprint";return false;}
    std::array<unsigned char,32> digest{};
    if(BCryptFinishHash(c.hash,digest.data(),static_cast<ULONG>(digest.size()),0)<0){error="SHA-256 finish failed";return false;}
    static constexpr char hex[]="0123456789abcdef";
    std::string result;result.reserve(64);
    for(auto byte:digest){result.push_back(hex[byte>>4]);result.push_back(hex[byte&15u]);}
    output=std::move(result);error.clear();return true;
}

// Small modeless native inspector for the cooked character project state.
// Only explicit authored edits enter undo history; playback doesn't.
class CharacterInspectorWindowV1 {
public:
    CharacterInspectorWindowV1(CharacterEditorSessionV1& session,std::filesystem::path project)
        :session_(session),project_(std::move(project)){}
    ~CharacterInspectorWindowV1(){if(hwnd_)DestroyWindow(hwnd_);}
    CharacterInspectorWindowV1(const CharacterInspectorWindowV1&)=delete;
    CharacterInspectorWindowV1& operator=(const CharacterInspectorWindowV1&)=delete;
    bool Open(HWND owner,bool visible=true){
        WNDCLASSW cls{};cls.hInstance=GetModuleHandleW(nullptr);cls.lpfnWndProc=Proc;
        cls.hCursor=LoadCursorW(nullptr,IDC_ARROW);cls.lpszClassName=L"BlackCharacterInspectorV1";
        cls.hbrBackground=reinterpret_cast<HBRUSH>(COLOR_WINDOW+1);
        if(!RegisterClassW(&cls)&&GetLastError()!=ERROR_CLASS_ALREADY_EXISTS)return false;
        RECT rect{0,0,840,540};AdjustWindowRect(&rect,WS_OVERLAPPED|WS_CAPTION|WS_SYSMENU,FALSE);
        RECT host{};GetWindowRect(owner,&host);const int requestedX=host.right+8;
        const int rightEdge=GetSystemMetrics(SM_CXSCREEN)-rect.right+rect.left-12;
        hwnd_=CreateWindowExW(WS_EX_TOOLWINDOW,L"BlackCharacterInspectorV1",L"Black Engine | Character inspector",
            WS_OVERLAPPED|WS_CAPTION|WS_SYSMENU,(std::max)(16,(std::min)(requestedX,rightEdge)),
            (std::max)(16,static_cast<int>(host.top)),rect.right-rect.left,rect.bottom-rect.top,owner,nullptr,cls.hInstance,this);
        if(!hwnd_)return false;
        if(!Build()){DestroyWindow(hwnd_);hwnd_=nullptr;return false;}
        if(visible)ShowWindow(hwnd_,SW_SHOW);Refresh();return true;
    }
    // Exercise actual Win32 control and button handlers against a new verified
    // project. The viewport and inspector remain hidden during automation.
    bool VerifyControls(std::string& error,std::uint32_t proofVertex=0,std::uint32_t proofPart=UINT32_MAX){
        if(!hwnd_||
           SendMessageW(clip_,CB_GETCOUNT,0,0)!=static_cast<LRESULT>(session_.Clips().size()+1u)||
           SendMessageW(part_,CB_GETCOUNT,0,0)!=static_cast<LRESULT>(session_.Parts().size()+1u)||
           SendMessageW(morph_,CB_GETCOUNT,0,0)!=static_cast<LRESULT>(session_.Morphs().size()+1u)){
            error="Native inspector control metadata mismatch";return false;
        }
        const auto before=session_.State();
        if(!session_.Morphs().empty()){
            const auto& morphs=session_.Morphs();
            const auto preferred=std::find_if(morphs.begin(),morphs.end(),[](const auto& m){return m.usdTargets.size()>1;});
            const auto index=preferred==morphs.end()?std::size_t(0):static_cast<std::size_t>(preferred-morphs.begin());
            Select(morph_,index+1);Number(value_,.5);
            SendMessageW(hwnd_,WM_COMMAND,MAKEWPARAM(Override,BN_CLICKED),0);
            const auto key=morphs[index].key;
            if(std::none_of(session_.State().overrides.begin(),session_.State().overrides.end(),[&](const auto& v){return v.key==key&&v.weight==.5f;})){
                error="Native morph Set Weight control failed";return false;
            }
        }
        const auto bone=std::find_if(session_.Nodes().begin(),session_.Nodes().end(),[](const auto& n){return n.bone;});
        if(bone!=session_.Nodes().end()){
            Select(node_,static_cast<std::size_t>(bone-session_.Nodes().begin())+1u);
            Number(translation_[0],.125);Number(translation_[1],0);Number(translation_[2],0);
            for(auto field:rotation_)Number(field,0);
            for(auto field:scale_)Number(field,1);
            SendMessageW(hwnd_,WM_COMMAND,MAKEWPARAM(SetKey,BN_CLICKED),0);
            if(std::none_of(session_.State().boneKeys.begin(),session_.State().boneKeys.end(),[&](const auto& k){return k.nodeSourceId==bone->sourceId&&k.translation[0]==.125f;})){
                error="Native bone key control failed";return false;
            }
        }
        auto part=std::find_if(session_.Parts().begin(),session_.Parts().end(),[](const auto& p){return p.vertexCount&&!p.jointSourceIds.empty();});
        if(proofPart!=UINT32_MAX){
            if(proofPart>=session_.Parts().size()||!session_.Parts()[proofPart].vertexCount||session_.Parts()[proofPart].jointSourceIds.empty()){
                error="Native weight proof part outside skinned meshes";return false;
            }
            part=session_.Parts().begin()+proofPart;
        }
        if(part!=session_.Parts().end()){
            if(proofVertex>=part->vertexCount){error="Native weight proof vertex outside mesh";return false;}
            Select(part_,static_cast<std::size_t>(part-session_.Parts().begin())+1u);Number(vertex_,proofVertex);
            std::wstring values=std::to_wstring(part->jointSourceIds.front())+L":3";
            if(part->jointSourceIds.size()>1)values+=L", "+std::to_wstring(part->jointSourceIds[1])+L":1";
            SetWindowTextW(influences_,values.c_str());
            SendMessageW(hwnd_,WM_COMMAND,MAKEWPARAM(SetWeights,BN_CLICKED),0);
            const auto& edits=session_.State().vertexWeights;
            if(std::none_of(edits.begin(),edits.end(),[&](const auto& w){return w.partKey==part->key&&w.vertexIndex==proofVertex&&!w.influences.empty();})){
                error="Native vertex weight control failed";return false;
            }
        }
        const auto after=session_.State();
        if(after==before){error="Native inspector had no authorable controls";return false;}
        SendMessageW(hwnd_,WM_COMMAND,MAKEWPARAM(Undo,BN_CLICKED),0);
        if(session_.State()==after){error="Native Undo button failed";return false;}
        SendMessageW(hwnd_,WM_COMMAND,MAKEWPARAM(Redo,BN_CLICKED),0);
        if(session_.State()!=after){error="Native Redo button failed";return false;}
        SendMessageW(hwnd_,WM_COMMAND,MAKEWPARAM(Save,BN_CLICKED),0);
        SendMessageW(hwnd_,WM_COMMAND,MAKEWPARAM(Undo,BN_CLICKED),0);
        SendMessageW(hwnd_,WM_COMMAND,MAKEWPARAM(OpenProject,BN_CLICKED),0);
        if(session_.State()!=after){error="Native Save/Open buttons failed";return false;}
        changed_=false;error.clear();return true;
    }
    bool Changed() noexcept {bool changed=changed_;changed_=false;return changed;}
    bool TogglePlay() noexcept {bool toggle=togglePlay_;togglePlay_=false;return toggle;}
    void Show() noexcept {if(hwnd_)ShowWindow(hwnd_,SW_SHOW);}
private:
    enum Id: int { Clip=101,Time=102,Rate=103,Fade=104,Loop=105,Node=106,Part=107,Morph=108,Value=109,
        Root=110,AxisX=111,AxisY=112,AxisZ=113,Apply=120,Override=121,ResetMorph=122,Undo=123,Redo=124,
        Save=125,OpenProject=126,Play=127,SetKey=128,RemoveKey=129,LoadKey=130,
        SetWeights=131,ClearWeights=132,LoadWeights=133,TranslateX=140,TranslateY=141,TranslateZ=142,
        RotateX=143,RotateY=144,RotateZ=145,ScaleX=146,ScaleY=147,ScaleZ=148,Vertex=149,Influences=150 };
    CharacterEditorSessionV1& session_;
    std::filesystem::path project_;
    HWND hwnd_=nullptr,status_=nullptr,clip_=nullptr,time_=nullptr,rate_=nullptr,fade_=nullptr,loop_=nullptr,
        node_=nullptr,part_=nullptr,morph_=nullptr,value_=nullptr,root_=nullptr,x_=nullptr,y_=nullptr,z_=nullptr;
    std::array<HWND,3> translation_{},rotation_{},scale_{};
    HWND vertex_=nullptr,influences_=nullptr,palette_=nullptr;
    bool changed_=false,togglePlay_=false;
    static LRESULT CALLBACK Proc(HWND hwnd,UINT message,WPARAM wp,LPARAM lp) {
        auto* self=reinterpret_cast<CharacterInspectorWindowV1*>(GetWindowLongPtrW(hwnd,GWLP_USERDATA));
        if(message==WM_NCCREATE){self=static_cast<CharacterInspectorWindowV1*>(reinterpret_cast<CREATESTRUCTW*>(lp)->lpCreateParams);
            SetWindowLongPtrW(hwnd,GWLP_USERDATA,reinterpret_cast<LONG_PTR>(self));}
        if(self&&message==WM_COMMAND&&HIWORD(wp)==BN_CLICKED){
            switch(LOWORD(wp)){
                case Apply:case Override:case ResetMorph:case Undo:case Redo:case Save:case OpenProject:case Play:case SetKey:case RemoveKey:case LoadKey:case SetWeights:case ClearWeights:case LoadWeights:
                    self->Command(LOWORD(wp));return 0;
            }
        }
        if(message==WM_CLOSE){ShowWindow(hwnd,SW_HIDE);return 0;}
        return DefWindowProcW(hwnd,message,wp,lp);
    }
    HWND Control(const wchar_t* klass,const wchar_t* text,DWORD style,int x,int y,int w,int h,int id=0,DWORD ex=0) {
        auto hnd=CreateWindowExW(ex,klass,text,WS_CHILD|WS_VISIBLE|style,x,y,w,h,hwnd_,
            reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)),GetModuleHandleW(nullptr),nullptr);
        if(hnd)SendMessageW(hnd,WM_SETFONT,reinterpret_cast<WPARAM>(GetStockObject(DEFAULT_GUI_FONT)),TRUE);
        return hnd;
    }
    bool Label(const wchar_t* text,int x,int y,int w){return Control(L"STATIC",text,SS_LEFT,x,y,w,20)!=nullptr;}
    HWND Combo(int x,int y,int w,int id){return Control(L"COMBOBOX",L"",CBS_DROPDOWNLIST|WS_VSCROLL,x,y,w,180,id);}
    HWND EditBox(int x,int y,int w,int id){return Control(L"EDIT",L"",ES_AUTOHSCROLL|WS_TABSTOP,x,y,w,24,id,WS_EX_CLIENTEDGE);}
    HWND Check(const wchar_t* label,int x,int y,int w,int id){return Control(L"BUTTON",label,BS_AUTOCHECKBOX|WS_TABSTOP,x,y,w,24,id);}
    bool Button(const wchar_t* label,int x,int y,int w,int id){return Control(L"BUTTON",label,BS_PUSHBUTTON|WS_TABSTOP,x,y,w,30,id)!=nullptr;}
    static void Add(HWND box,const std::wstring& label){SendMessageW(box,CB_ADDSTRING,0,reinterpret_cast<LPARAM>(label.c_str()));}
    static void Select(HWND box,std::size_t n){SendMessageW(box,CB_SETCURSEL,static_cast<WPARAM>(n),0);}
    static std::size_t Selected(HWND box){const auto n=SendMessageW(box,CB_GETCURSEL,0,0);return n<0?0u:static_cast<std::size_t>(n);}
    static void SetChecked(HWND box,bool on){SendMessageW(box,BM_SETCHECK,on?BST_CHECKED:BST_UNCHECKED,0);}
    static bool Checked(HWND box){return SendMessageW(box,BM_GETCHECK,0,0)==BST_CHECKED;}
    static void Number(HWND field,double value,int precision=8){std::wostringstream s;s.precision(precision);s<<value;SetWindowTextW(field,s.str().c_str());}
    static bool ReadNumber(HWND field,double& value){
        wchar_t text[96]{};if(GetWindowTextLengthW(field)>=96||GetWindowTextW(field,text,96)<=0)return false;
        wchar_t* end=nullptr;value=std::wcstod(text,&end);
        return end&&end!=text&&*end==L'\0'&&std::isfinite(value);
    }
    static bool ReadVertex(HWND field,std::uint32_t& vertex){
        double n=0;if(!ReadNumber(field,n)||n<0||n>double(UINT32_MAX)||std::floor(n)!=n)return false;
        vertex=static_cast<std::uint32_t>(n);return true;
    }
    static bool ReadInfluences(HWND field,std::vector<CharacterEditorInfluenceV1>& result){
        wchar_t text[1024]{};if(GetWindowTextLengthW(field)>=1024||GetWindowTextW(field,text,1024)<=0)return false;
        std::wistringstream input(text);
        while(true){
            std::uint64_t id=0;double weight=0;wchar_t colon=0,comma=0;
            if(!(input>>id>>colon>>weight)||id>=UINT32_MAX||colon!=L':'||!std::isfinite(weight)||weight<=0||weight>1e8||result.size()>=8)return false;
            result.push_back({static_cast<std::uint32_t>(id),static_cast<float>(weight)});
            input>>std::ws;if(input.eof())return true;
            if(!(input>>comma)||comma!=L',')return false;
        }
    }
    void Status(const std::string& text){SetWindowTextW(status_,Wide(text).c_str());}
    bool Build(){
        if(!Label(L"COOKED CHARACTER  |  ASSET INSPECTOR",12,12,390))return false;
        Label(L"Clip",12,44,74);clip_=Combo(92,40,306,Clip);
        Label(L"Time (s)",12,80,74);time_=EditBox(92,77,82,Time);
        Label(L"Rate",182,80,40);rate_=EditBox(224,77,63,Rate);loop_=Check(L"Loop",300,77,92,Loop);
        Label(L"Crossfade (s)",12,110,84);fade_=EditBox(102,107,82,Fade);
        Label(L"Node",12,150,74);node_=Combo(92,146,306,Node);
        Label(L"Part",12,180,74);part_=Combo(92,176,306,Part);
        Label(L"Morph",12,218,74);morph_=Combo(92,214,306,Morph);
        Label(L"Weight",12,250,74);value_=EditBox(92,246,86,Value);
        Button(L"Set weight",186,240,100,Override);Button(L"Use clip",293,240,105,ResetMorph);
        Label(L"Root node",12,292,74);root_=Combo(92,288,306,Root);
        Label(L"Extract",12,323,74);x_=Check(L"X",92,319,54,AxisX);y_=Check(L"Y",154,319,54,AxisY);z_=Check(L"Z",216,319,54,AxisZ);
        if(!Button(L"Apply / scrub",12,358,125,Apply)||!Button(L"Play / pause",145,358,120,Play)||
           !Button(L"Undo",273,358,58,Undo)||!Button(L"Redo",338,358,60,Redo))return false;
        if(!Button(L"Save project",12,402,182,Save)||!Button(L"Open project",202,402,196,OpenProject))return false;
        Label(L"Non-destructive overlays; source rig topology unchanged.",12,449,390);
        status_=Control(L"STATIC",L"",SS_LEFT,12,475,390,48);
        Label(L"BONE KEY AUTHORING  |  Selected node + clip time",430,12,395);
        Label(L"X",520,44,82);Label(L"Y",620,44,82);Label(L"Z",720,44,82);
        Label(L"Translate m",430,75,85);Label(L"Rotate deg",430,109,85);Label(L"Scale",430,143,85);
        for(int i=0;i<3;++i){
            translation_[i]=EditBox(520+i*100,72,86,TranslateX+i);
            rotation_[i]=EditBox(520+i*100,106,86,RotateX+i);
            scale_[i]=EditBox(520+i*100,140,86,ScaleX+i);
            if(!translation_[i]||!rotation_[i]||!scale_[i])return false;
        }
        if(!Button(L"Set key",430,178,116,SetKey)||!Button(L"Load key",554,178,116,LoadKey)||
           !Button(L"Remove key",678,178,128,RemoveKey))return false;
        Label(L"VERTEX WEIGHT AUTHORING  |  Selected part",430,230,395);
        Label(L"Vertex index",430,263,100);vertex_=EditBox(544,260,120,Vertex);
        Label(L"Joint ID:weight, comma-separated (1 to 8)",430,293,390);
        influences_=EditBox(430,318,376,Influences);
        if(!Button(L"Set weights",430,356,116,SetWeights)||!Button(L"Load weights",554,356,116,LoadWeights)||
           !Button(L"Clear weights",678,356,128,ClearWeights))return false;
        palette_=Control(L"STATIC",L"",SS_LEFT,430,400,390,60);
        Label(L"Weights normalize automatically. Use stable IDs.",430,474,390);
        if(!vertex_||!influences_||!palette_)return false;
        if(!clip_||!time_||!rate_||!fade_||!loop_||!node_||!part_||!morph_||!value_||!root_||!x_||!y_||!z_||!status_)return false;
        Add(clip_,L"Rest pose");for(const auto& clip:session_.Clips())Add(clip_,Wide(clip.name));
        Add(node_,L"(none)");Add(root_,L"(none)");
        for(const auto& n:session_.Nodes()){auto label=Wide(n.name)+(n.bone?L" [bone ID ":L" [ID ")+std::to_wstring(n.sourceId)+L"]";Add(node_,label);Add(root_,label);}
        Add(part_,L"(none)");for(const auto& p:session_.Parts())Add(part_,Wide(p.name)+L" [node "+std::to_wstring(p.key.nodeSourceId)+L" / mesh "+std::to_wstring(p.key.meshIndex)+L" / part "+std::to_wstring(p.key.primitiveIndex)+L"]");
        Add(morph_,L"(none)");for(const auto& m:session_.Morphs()){
            auto label=Wide(m.name)+L" [node "+std::to_wstring(m.key.nodeSourceId);
            if(m.usdTargets.empty())label+=L" / target "+std::to_wstring(m.key.targetIndex);
            else {
                label+=L" / USD driver / "+std::to_wstring(m.usdTargets.size())+L" shapes";
                const auto partitions=std::count_if(session_.Parts().begin(),session_.Parts().end(),
                    [&](const auto& p){return p.key.nodeSourceId==m.key.nodeSourceId;});
                if(partitions>1)label+=L" / "+std::to_wstring(partitions)+L" linked parts";
            }
            Add(morph_,label+L"]");
        }
        return true;
    }
    void Refresh(){
        const auto& s=session_.State();
        Select(clip_,s.clipIndex==UINT32_MAX?0u:std::size_t(s.clipIndex)+1u);
        Number(time_,s.seconds,17);Number(rate_,s.rate);Number(fade_,s.crossfadeSeconds);SetChecked(loop_,s.loop);
        std::size_t node=0,root=0,part=0,morph=0;
        for(std::size_t i=0;i<session_.Nodes().size();++i){
            if(session_.Nodes()[i].sourceId==s.selectedNodeId)node=i+1;
            if(session_.Nodes()[i].sourceId==s.rootMotionNodeId)root=i+1;
        }
        for(std::size_t i=0;i<session_.Parts().size();++i)if(session_.Parts()[i].key==s.selectedPart)part=i+1;
        for(std::size_t i=0;i<session_.Morphs().size();++i)if(session_.Morphs()[i].key==s.selectedMorph)morph=i+1;
        Select(node_,node);Select(part_,part);Select(root_,root);Select(morph_,morph);
        SetChecked(x_,(s.rootMotionAxes&1u)!=0);SetChecked(y_,(s.rootMotionAxes&2u)!=0);SetChecked(z_,(s.rootMotionAxes&4u)!=0);
        double value=morph?session_.Morphs()[morph-1].defaultWeight:0;
        if(morph)for(const auto& v:s.overrides)if(v.key==session_.Morphs()[morph-1].key)value=v.weight;
        Number(value_,value);std::uint32_t vertex=0;
        if(!ReadVertex(vertex_,vertex)||!part||vertex>=session_.Parts()[part-1].vertexCount)vertex=0;
        Number(vertex_,vertex);RefreshKeyFields();RefreshWeightFields();
    }

    void RefreshKeyFields(){
        CharacterEditorBoneKeyV1 key;const auto node=Selected(node_),clip=Selected(clip_);
        double seconds=0;
        if(node&&node<=session_.Nodes().size()&&ReadNumber(time_,seconds)){
            const auto sourceId=session_.Nodes()[node-1].sourceId;const auto c=clip?static_cast<std::uint32_t>(clip-1):UINT32_MAX;
            const auto it=std::find_if(session_.State().boneKeys.begin(),session_.State().boneKeys.end(),[&](const auto& k){return k.nodeSourceId==sourceId&&k.clipIndex==c&&k.seconds==seconds;});
            if(it!=session_.State().boneKeys.end())key=*it;
        }
        for(std::size_t i=0;i<3;++i){Number(translation_[i],key.translation[i]);Number(rotation_[i],key.rotationDegrees[i]);Number(scale_[i],key.scale[i]);}
    }
    void RefreshWeightFields(){
        SetWindowTextW(influences_,L"");const auto p=Selected(part_);std::uint32_t vertex=0;
        if(!p||p>session_.Parts().size()){SetWindowTextW(palette_,L"Select a skinned part.");return;}
        const auto& part=session_.Parts()[p-1];
        std::wstring info=L"Palette IDs:";
        for(std::size_t i=0;i<(std::min)(part.jointSourceIds.size(),std::size_t(12));++i)info+=L" "+std::to_wstring(part.jointSourceIds[i]);
        if(part.jointSourceIds.size()>12)info+=L" ...";
        info+=L" | vertices "+std::to_wstring(part.vertexCount);
        SetWindowTextW(palette_,info.c_str());
        if(!ReadVertex(vertex_,vertex))return;
        const auto it=std::find_if(session_.State().vertexWeights.begin(),session_.State().vertexWeights.end(),[&](const auto& w){return w.partKey==part.key&&w.vertexIndex==vertex;});
        if(it==session_.State().vertexWeights.end())return;
        std::wostringstream s;s.precision(8);
        for(std::size_t i=0;i<it->influences.size();++i){if(i)s<<L", ";s<<it->influences[i].jointSourceId<<L":"<<it->influences[i].weight;}
        SetWindowTextW(influences_,s.str().c_str());
    }
    void Command(int id){
        std::string error;bool success=false;
        if(id==Play){togglePlay_=true;return;}
        if(id==LoadKey){RefreshKeyFields();Status("Bone key loaded (identity if absent)");return;}
        if(id==LoadWeights){RefreshWeightFields();Status("Weight override loaded (empty if absent)");return;}
        if(id==Undo){success=session_.Undo(error);}
        else if(id==Redo){success=session_.Redo(error);}
        else if(id==OpenProject){success=session_.Open(project_,error);}
        else if(id==Save){success=session_.Save(project_,error);if(success){Status("Project saved");return;}}
        else {
            auto next=session_.State();
            const auto clip=Selected(clip_),node=Selected(node_),part=Selected(part_),morph=Selected(morph_),root=Selected(root_);
            next.clipIndex=clip?static_cast<std::uint32_t>(clip-1):UINT32_MAX;
            if(!ReadNumber(time_,next.seconds)||!ReadNumber(rate_,next.rate)||!ReadNumber(fade_,next.crossfadeSeconds)){Status("Enter finite numeric settings");return;}
            if(next.clipIndex!=session_.State().clipIndex&&id!=SetKey&&id!=RemoveKey)next.seconds=0;
            next.loop=Checked(loop_);next.selectedNodeId=node?session_.Nodes().at(node-1).sourceId:UINT32_MAX;
            next.selectedPart=part?session_.Parts().at(part-1).key:CharacterEditorPartKeyV1{};
            next.selectedMorph=morph?session_.Morphs().at(morph-1).key:CharacterEditorMorphKeyV1{};
            next.rootMotionNodeId=root?session_.Nodes().at(root-1).sourceId:UINT32_MAX;
            next.rootMotionAxes=root?std::uint32_t((Checked(x_)?1u:0u)|(Checked(y_)?2u:0u)|(Checked(z_)?4u:0u)):0u;
            if(id==Override||id==ResetMorph){
                if(!morph){Status("Choose a morph target");return;}
                auto& overrides=next.overrides;
                const auto hit=std::find_if(overrides.begin(),overrides.end(),[&](const auto& v){return v.key==next.selectedMorph;});
                if(id==ResetMorph){if(hit!=overrides.end())overrides.erase(hit);}
                else{
                    double weight=0;if(!ReadNumber(value_,weight)||std::abs(weight)>1e8){Status("Invalid morph weight");return;}
                    if(hit==overrides.end())overrides.push_back({next.selectedMorph,static_cast<float>(weight)});
                    else hit->weight=static_cast<float>(weight);
                }
            }

            if(id==SetKey||id==RemoveKey){
                if(!node||!session_.Nodes().at(node-1).bone){Status("Select a bone node");return;}
                auto& keys=next.boneKeys;
                const auto hit=std::find_if(keys.begin(),keys.end(),[&](const auto& k){return k.nodeSourceId==next.selectedNodeId&&k.clipIndex==next.clipIndex&&k.seconds==next.seconds;});
                if(id==RemoveKey){if(hit==keys.end()){Status("No key at selected time");return;}keys.erase(hit);}
                else{
                    CharacterEditorBoneKeyV1 key;key.nodeSourceId=next.selectedNodeId;key.clipIndex=next.clipIndex;key.seconds=next.seconds;
                    for(std::size_t i=0;i<3;++i){
                        double t=0,r=0,s=0;
                        if(!ReadNumber(translation_[i],t)||!ReadNumber(rotation_[i],r)||!ReadNumber(scale_[i],s)||
                           std::abs(t)>1e4||std::abs(r)>360000||s<.01||s>100){Status("Invalid bone transform");return;}
                        key.translation[i]=static_cast<float>(t);key.rotationDegrees[i]=static_cast<float>(r);key.scale[i]=static_cast<float>(s);
                    }
                    if(hit==keys.end())keys.push_back(key);else *hit=key;
                }
            }
            if(id==SetWeights||id==ClearWeights){
                if(!part||session_.Parts().at(part-1).jointSourceIds.empty()){Status("Select a skinned part");return;}
                std::uint32_t vertex=0;if(!ReadVertex(vertex_,vertex)){Status("Enter a vertex index");return;}
                auto& weights=next.vertexWeights;
                const auto hit=std::find_if(weights.begin(),weights.end(),[&](const auto& w){return w.partKey==next.selectedPart&&w.vertexIndex==vertex;});
                if(id==ClearWeights){if(hit==weights.end()){Status("No authored weight at selected vertex");return;}weights.erase(hit);}
                else{
                    CharacterEditorVertexWeightsV1 w;w.partKey=next.selectedPart;w.vertexIndex=vertex;
                    if(!ReadInfluences(influences_,w.influences)){Status("Enter jointID:weight pairs");return;}
                    if(hit==weights.end())weights.push_back(std::move(w));else *hit=std::move(w);
                }
            }
            success=session_.Edit(std::move(next),error);
        }
        if(!success){Status(error.empty()?"No edit made":error);return;}
        changed_=true;Refresh();Status(id==OpenProject?"Matching project reopened":"Edit applied");
    }
};
}
