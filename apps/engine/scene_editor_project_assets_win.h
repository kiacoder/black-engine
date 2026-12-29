#pragma once
#include "scene_editor_document_win.h"
#include "scene_editor_asset_browser.h"
#include "scene_editor_resource.h"
#include <functional>

namespace black::app::document {
// Synchronous bounded residency for a single immutable V4 project snapshot.
// The budget counts serialized mesh/material record bytes, not process RSS or
// temporary decoder storage. Borrowed shared owners pin records until released.
class ProjectAssetCache {
    template<class T> struct Entry {
        std::shared_ptr<const T> value;
        std::size_t charge=0;
        std::uint64_t used=0;
    };
    ProjectChunkDiskReader reader_;
    std::map<std::uint32_t,Entry<MeshData>> meshes_;
    std::map<std::uint32_t,Entry<horizon::MaterialAssetV1>> materials_;
    std::size_t budget_=0,resident_=0;
    std::uint64_t tick_=0,hits_=0,loads_=0,evictions_=0;
    bool MakeRoom(std::size_t charge){
        if(charge>budget_)return false;
        while(resident_>budget_-charge){
            auto mesh=meshes_.end();auto material=materials_.end();
            for(auto i=meshes_.begin();i!=meshes_.end();++i)
                if(i->second.value.use_count()==1&&(mesh==meshes_.end()||i->second.used<mesh->second.used))mesh=i;
            for(auto i=materials_.begin();i!=materials_.end();++i)
                if(i->second.value.use_count()==1&&(material==materials_.end()||i->second.used<material->second.used))material=i;
            if(mesh==meshes_.end()&&material==materials_.end())return false;
            if(mesh!=meshes_.end()&&(material==materials_.end()||mesh->second.used<=material->second.used)){
                resident_-=mesh->second.charge;meshes_.erase(mesh);
            }else{resident_-=material->second.charge;materials_.erase(material);}
            ++evictions_;
        }
        return true;
    }
public:
    static constexpr std::size_t DefaultBudget=64u*1024u*1024u;
    explicit ProjectAssetCache(const std::filesystem::path& path,std::size_t budget=DefaultBudget,std::uint32_t sceneId=0):
        reader_(path,sceneId),budget_((std::min)(budget,portable::kMaxProjectBytes)){}
    explicit ProjectAssetCache(std::shared_ptr<const std::string> bytes,std::wstring name,std::size_t budget=DefaultBudget,std::uint32_t sceneId=0):
        reader_(std::move(bytes),std::move(name),sceneId),budget_((std::min)(budget,portable::kMaxProjectBytes)){}
    const project::Directory* ProjectDirectory()const noexcept{return reader_.ProjectDirectory();}
    const portable::SemanticDirectory* Directory(){return reader_.SemanticDirectory();}
    std::wstring_view ArchiveName()const noexcept{return reader_.ArchiveName();}
    std::uint64_t BytesRead()const noexcept{return reader_.BytesRead();}
    std::uint64_t FileBytes()const noexcept{return reader_.FileBytes();}
    std::size_t ResidentBytes()const noexcept{return resident_;}
    std::size_t Budget()const noexcept{return budget_;}
    std::size_t MeshCount()const noexcept{return meshes_.size();}
    std::size_t MaterialCount()const noexcept{return materials_.size();}
    std::uint64_t Hits()const noexcept{return hits_;}
    std::uint64_t Loads()const noexcept{return loads_;}
    std::uint64_t Evictions()const noexcept{return evictions_;}
    std::shared_ptr<const horizon::MaterialAssetV1> AcquireMaterial(std::uint32_t id){
        try{
            const auto* directory=Directory();if(!directory||!id||id>directory->index.materials.size())return {};
            if(auto i=materials_.find(id);i!=materials_.end()){i->second.used=++tick_;++hits_;return i->second.value;}
            const auto charge=directory->index.materials[id-1].data.length;if(!MakeRoom(charge))return {};
            auto decoded=reader_.ReadMaterial(id);if(!decoded)return {};
            auto value=std::make_shared<const horizon::MaterialAssetV1>(std::move(*decoded));
            materials_.emplace(id,Entry<horizon::MaterialAssetV1>{value,charge,++tick_});
            resident_+=charge;++loads_;return value;
        }catch(const std::bad_alloc&){return {};}
    }
    std::shared_ptr<const MeshData> AcquireMesh(std::uint32_t id){
        try{
            const auto* directory=Directory();if(!directory||!id||id>directory->index.meshes.size())return {};
            if(auto i=meshes_.find(id);i!=meshes_.end()){i->second.used=++tick_;++hits_;return i->second.value;}
            const auto& record=directory->index.meshes[id-1];const auto charge=record.data.length;
            const auto materialCharge=record.materialId?directory->index.materials[record.materialId-1].data.length:0u;
            if(charge>budget_||materialCharge>budget_-charge)return {};
            std::shared_ptr<const horizon::MaterialAssetV1> material;
            if(record.materialId){material=AcquireMaterial(record.materialId);if(!material)return {};}
            // The local material owner pins the dependency during eviction.
            if(!MakeRoom(charge))return {};
            auto decoded=reader_.ReadMeshSource(id);if(!decoded)return {};
            decoded->material=std::move(material);
            if(!Scene::ValidateMeshData(*decoded))return {};
            auto value=std::make_shared<const MeshData>(std::move(*decoded));
            meshes_.emplace(id,Entry<MeshData>{value,charge,++tick_});
            resident_+=charge;++loads_;return value;
        }catch(const std::bad_alloc&){return {};}
    }
};
} // namespace black::app::document

namespace black::app {
// Read-only inspector: no scene mutation, no dependency path resolution, no
// full project load. The list is directory metadata; explicit Load reads one
// source and its material. Closing releases the archive handle and cache.
class ProjectAssetBrowser {
public:
    using ImportAction=std::function<bool(const document::MeshOwner&,std::wstring_view)>;
private:
    ImportAction import_;
    std::uint32_t loadedId_=0;
    std::filesystem::path sourcePath_;
    std::optional<document::project::Manifest> snapshot_;
    std::unique_ptr<document::ProjectAssetCache> cache_;
    std::uint32_t sceneId_=0;
    std::shared_ptr<const MeshData> selected_;
    editor::viewport::PickBoundsCache bounds_;
    editor::viewport::selection_outline::Mask preview_;
    bool modal_=true;
    std::wstring name_;
    std::vector<std::uint32_t> visible_;
    void Load(HWND dialog){
        try{
            const auto selection=SendDlgItemMessageW(dialog,IDC_PROJECT_ASSET_LIST,LB_GETCURSEL,0,0);
            if(selection==LB_ERR||static_cast<std::size_t>(selection)>=visible_.size())return;
            selected_.reset();preview_={};loadedId_=0;EnableWindow(GetDlgItem(dialog,IDC_PROJECT_ASSET_IMPORT),FALSE);
            const auto id=visible_[static_cast<std::size_t>(selection)];
            const auto before=cache_->BytesRead();
            selected_=cache_->AcquireMesh(id);
            if(!selected_){SetDlgItemTextW(dialog,IDC_PROJECT_ASSET_DETAILS,L"Asset unavailable, damaged or exceeds the cache budget.");}
            else{
                auto row=asset_browser::Row{};row.mesh=selected_;
                preview_=asset_browser::Thumbnail(row,bounds_);
                const auto* dir=cache_->Directory();const auto material=dir->index.meshes[id-1].materialId;
                auto info=(dir->index.labels.empty()||dir->index.labels[id-1].empty()?std::wstring{}:dir->index.labels[id-1]+L"\r\n")+L"Mesh source #"+std::to_wstring(id)+L"\r\nVertices: "+std::to_wstring(selected_->vertices.size())+
                    L"\r\nTriangles: "+std::to_wstring(selected_->indices.size()/3)+L"\r\nMaterial ID: "+std::to_wstring(material);
                if(selected_->material){
                    const auto& m=*selected_->material;
                    auto image=[&](const wchar_t* label,const horizon::MaterialImageRgba8V1& img){
                        info+=L"\r\n";info+=label;info+=L": ";info+=std::to_wstring(img.width)+L" x "+std::to_wstring(img.height);
                    };
                    image(L"Base color",m.baseColor);image(L"Metallic/roughness",m.metallicRoughness);image(L"Normal",m.normalMap);image(L"Emissive",m.emissive);
                }
                SetDlgItemTextW(dialog,IDC_PROJECT_ASSET_DETAILS,info.c_str());
                loadedId_=id;EnableWindow(GetDlgItem(dialog,IDC_PROJECT_ASSET_IMPORT),bool(import_));
            }
            const auto status=(snapshot_?L"Memory archive read ":L"File read ")+std::to_wstring(cache_->BytesRead()-before)+L" bytes for selection | Resident record bytes "+
                std::to_wstring(cache_->ResidentBytes())+L" / "+std::to_wstring(cache_->Budget())+
                L" | Cache hits "+std::to_wstring(cache_->Hits());
            SetDlgItemTextW(dialog,IDC_PROJECT_ASSET_STATUS,status.c_str());
            InvalidateRect(GetDlgItem(dialog,IDC_PROJECT_ASSET_PREVIEW),nullptr,TRUE);
        }catch(const std::bad_alloc&){SetDlgItemTextW(dialog,IDC_PROJECT_ASSET_DETAILS,L"Memory budget unavailable.");}
    }
    void Filter(HWND dialog){
        const auto* dir=cache_->Directory();
        if(!dir)return;
        wchar_t query[257]{};GetDlgItemTextW(dialog,IDC_PROJECT_ASSET_SEARCH,query,257);
        selected_.reset();preview_={};visible_.clear();loadedId_=0;EnableWindow(GetDlgItem(dialog,IDC_PROJECT_ASSET_IMPORT),FALSE);
        SendDlgItemMessageW(dialog,IDC_PROJECT_ASSET_LIST,LB_RESETCONTENT,0,0);
        SetDlgItemTextW(dialog,IDC_PROJECT_ASSET_DETAILS,L"Select a source to inspect it.");
        InvalidateRect(GetDlgItem(dialog,IDC_PROJECT_ASSET_PREVIEW),nullptr,TRUE);
        for(std::size_t i=0;i<dir->index.meshes.size();++i){
            const auto& asset=dir->index.meshes[i];
            const auto label=(dir->index.labels.empty()||dir->index.labels[i].empty()?std::wstring{}:dir->index.labels[i]+L"  |  ")+
                L"Mesh #"+std::to_wstring(i+1)+L"  |  material "+std::to_wstring(asset.materialId)+L"  |  "+std::to_wstring(asset.data.length)+L" bytes";
            if(!asset_browser::ContainsFolded(label,query))continue;
            if(SendDlgItemMessageW(dialog,IDC_PROJECT_ASSET_LIST,LB_ADDSTRING,0,reinterpret_cast<LPARAM>(label.c_str()))<0){
                EnableWindow(GetDlgItem(dialog,IDC_PROJECT_ASSET_LOAD),FALSE);return;
            }
            visible_.push_back(static_cast<std::uint32_t>(i+1));
        }
        EnableWindow(GetDlgItem(dialog,IDC_PROJECT_ASSET_LOAD),!visible_.empty());
        const auto status=std::to_wstring(visible_.size())+L" / "+std::to_wstring(dir->index.meshes.size())+
            L" meshes | "+std::to_wstring(dir->index.materials.size())+L" materials | Resident meshes: "+std::to_wstring(cache_->MeshCount());
        SetDlgItemTextW(dialog,IDC_PROJECT_ASSET_STATUS,status.c_str());
    }
    void Import(HWND dialog){
        const auto row=SendDlgItemMessageW(dialog,IDC_PROJECT_ASSET_LIST,LB_GETCURSEL,0,0);
        if(!import_||!selected_||row==LB_ERR||static_cast<std::size_t>(row)>=visible_.size()||visible_[row]!=loadedId_)return;
        const auto* dir=cache_->Directory();if(!dir)return;
        const auto name=dir->index.labels.empty()||dir->index.labels[loadedId_-1].empty()?L"Mesh "+std::to_wstring(loadedId_):dir->index.labels[loadedId_-1];
        const bool ok=import_(selected_,name);
        SetDlgItemTextW(dialog,IDC_PROJECT_ASSET_STATUS,ok?L"Imported into scene. Ctrl+Z undoes placement; save as .beproject.":L"Import refused: invalid geometry, transform, or project size limit.");
    }
    std::unique_ptr<document::ProjectAssetCache> SnapshotCache(std::uint32_t id){
        if(!snapshot_)return {};
        const auto* record=snapshot_->Find(id);if(!record)return {};
        if(record->bytes)return std::make_unique<document::ProjectAssetCache>(record->bytes,record->name);
        if(snapshot_->backing)return std::make_unique<document::ProjectAssetCache>(snapshot_->backing->bytes,record->name,document::ProjectAssetCache::DefaultBudget,id);
        return {};
    }
    void SwitchArchive(HWND dialog){
        const auto row=SendDlgItemMessageW(dialog,IDC_PROJECT_ASSET_SCENE,CB_GETCURSEL,0,0);
        if(row==CB_ERR)return;
        const auto id=static_cast<std::uint32_t>(row+1);if(id==sceneId_)return;
        std::unique_ptr<document::ProjectAssetCache> next;
        if(snapshot_)next=SnapshotCache(id);
        else next=std::make_unique<document::ProjectAssetCache>(sourcePath_,document::ProjectAssetCache::DefaultBudget,id);
        if(!next||!next->Directory()){
            if(sceneId_)SendDlgItemMessageW(dialog,IDC_PROJECT_ASSET_SCENE,CB_SETCURSEL,sceneId_-1,0);
            SetDlgItemTextW(dialog,IDC_PROJECT_ASSET_STATUS,L"Scene directory unavailable; prior scene retained.");return;
        }
        selected_.reset();bounds_.Clear();cache_.swap(next);sceneId_=id;Filter(dialog);
    }
    bool Init(HWND dialog){
        EnableWindow(GetDlgItem(dialog,IDC_PROJECT_ASSET_IMPORT),FALSE);
        if(!cache_||!cache_->Directory()){SetDlgItemTextW(dialog,IDC_PROJECT_ASSET_STATUS,L"V4/V5/V6/V7/V8 directory unavailable. Open and Save an older project to upgrade.");
            EnableWindow(GetDlgItem(dialog,IDC_PROJECT_ASSET_LOAD),FALSE);EnableWindow(GetDlgItem(dialog,IDC_PROJECT_ASSET_SEARCH),FALSE);return true;}
        const auto title=name_;
        const auto combo=GetDlgItem(dialog,IDC_PROJECT_ASSET_SCENE);
        if(snapshot_){
            for(const auto& record:snapshot_->scenes)SendMessageW(combo,CB_ADDSTRING,0,reinterpret_cast<LPARAM>(record.name.c_str()));
            SendMessageW(combo,CB_SETCURSEL,sceneId_-1,0);
        }else if(const auto* d=cache_->ProjectDirectory()){
            sceneId_=d->startup;
            for(const auto& record:d->scenes)SendMessageW(combo,CB_ADDSTRING,0,reinterpret_cast<LPARAM>(record.name.c_str()));
            SendMessageW(combo,CB_SETCURSEL,sceneId_-1,0);
        }else{SendMessageW(combo,CB_ADDSTRING,0,reinterpret_cast<LPARAM>(L"Single scene"));SendMessageW(combo,CB_SETCURSEL,0,0);EnableWindow(combo,FALSE);}
        SetDlgItemTextW(dialog,IDC_PROJECT_ASSET_TITLE,title.c_str());
        SendDlgItemMessageW(dialog,IDC_PROJECT_ASSET_SEARCH,EM_LIMITTEXT,256,0);
        Filter(dialog);return true;
    }
    void Draw(const DRAWITEMSTRUCT& item){
        FillRect(item.hDC,&item.rcItem,GetSysColorBrush(COLOR_3DFACE));
        if(!preview_.width||!preview_.height||preview_.coverage.size()!=std::size_t(preview_.width)*preview_.height||
            preview_.edge.size()!=preview_.coverage.size())return;
        try{
            std::vector<std::uint32_t> pixels(preview_.coverage.size(),0x00262930u);
            for(std::size_t i=0;i<pixels.size();++i){
                if(preview_.coverage[i])pixels[i]=0x006e8297u;
                if(preview_.edge[i])pixels[i]=0x00d6e5f5u;
            }
            BITMAPINFO bmp{};bmp.bmiHeader.biSize=sizeof(BITMAPINFOHEADER);bmp.bmiHeader.biWidth=static_cast<LONG>(preview_.width);
            bmp.bmiHeader.biHeight=-static_cast<LONG>(preview_.height);bmp.bmiHeader.biPlanes=1;bmp.bmiHeader.biBitCount=32;
            bmp.bmiHeader.biCompression=BI_RGB;
            StretchDIBits(item.hDC,item.rcItem.left,item.rcItem.top,item.rcItem.right-item.rcItem.left,item.rcItem.bottom-item.rcItem.top,
                0,0,preview_.width,preview_.height,pixels.data(),&bmp,DIB_RGB_COLORS,SRCCOPY);
        }catch(const std::bad_alloc&){}
    }
public:
    explicit ProjectAssetBrowser(const std::filesystem::path& path,bool modal=true,ImportAction action={}):
        import_(std::move(action)),sourcePath_(path),cache_(std::make_unique<document::ProjectAssetCache>(path)),modal_(modal),name_(path.filename().wstring()){}
    explicit ProjectAssetBrowser(document::project::Manifest snapshot,std::uint32_t sceneId,bool modal=true,ImportAction action={}):
        import_(std::move(action)),snapshot_(std::move(snapshot)),sceneId_(sceneId&&snapshot_->Find(sceneId)?sceneId:snapshot_->startup),modal_(modal),name_(snapshot_->name){
        cache_=SnapshotCache(sceneId_);
    }
    const auto& Cache()const noexcept{return *cache_;}
    const auto& Selected()const noexcept{return selected_;}
    static INT_PTR CALLBACK Proc(HWND hwnd,UINT msg,WPARAM wp,LPARAM lp){
        auto* self=reinterpret_cast<ProjectAssetBrowser*>(GetWindowLongPtrW(hwnd,DWLP_USER));
        if(msg==WM_INITDIALOG){
            self=reinterpret_cast<ProjectAssetBrowser*>(lp);SetWindowLongPtrW(hwnd,DWLP_USER,reinterpret_cast<LONG_PTR>(self));
            if(!self)return FALSE;
            try{return self->Init(hwnd)?TRUE:FALSE;}catch(const std::bad_alloc&){return FALSE;}
        }
        if(!self)return FALSE;
        if(msg==WM_DRAWITEM&&wp==IDC_PROJECT_ASSET_PREVIEW&&lp){self->Draw(*reinterpret_cast<DRAWITEMSTRUCT*>(lp));return TRUE;}
        if(msg==WM_COMMAND){
            if(LOWORD(wp)==IDC_PROJECT_ASSET_SCENE&&HIWORD(wp)==CBN_SELCHANGE){try{self->SwitchArchive(hwnd);}catch(const std::bad_alloc&){SetDlgItemTextW(hwnd,IDC_PROJECT_ASSET_STATUS,L"Scene browser memory budget unavailable.");}return TRUE;}
            if(LOWORD(wp)==IDC_PROJECT_ASSET_IMPORT){try{self->Import(hwnd);}catch(const std::bad_alloc&){SetDlgItemTextW(hwnd,IDC_PROJECT_ASSET_STATUS,L"Import memory budget unavailable.");}return TRUE;}
            if(LOWORD(wp)==IDC_PROJECT_ASSET_LIST&&HIWORD(wp)==LBN_SELCHANGE){EnableWindow(GetDlgItem(hwnd,IDC_PROJECT_ASSET_IMPORT),FALSE);return TRUE;}
            if(LOWORD(wp)==IDC_PROJECT_ASSET_SEARCH&&HIWORD(wp)==EN_CHANGE){try{self->Filter(hwnd);}catch(const std::bad_alloc&){EnableWindow(GetDlgItem(hwnd,IDC_PROJECT_ASSET_LOAD),FALSE);}return TRUE;}
            if(LOWORD(wp)==IDC_PROJECT_ASSET_LOAD||(LOWORD(wp)==IDC_PROJECT_ASSET_LIST&&HIWORD(wp)==LBN_DBLCLK)){self->Load(hwnd);return TRUE;}
            if(LOWORD(wp)==IDCANCEL||LOWORD(wp)==IDOK){if(self->modal_)EndDialog(hwnd,0);else DestroyWindow(hwnd);return TRUE;}
        }
        if(msg==WM_CLOSE){if(self->modal_)EndDialog(hwnd,0);else DestroyWindow(hwnd);return TRUE;}
        return FALSE;
    }
};
inline void OpenProjectAssetBrowser(HWND owner,ProjectAssetBrowser::ImportAction action={}){
    const auto path=document::ChooseFile(owner,false,true);if(!path)return;
    try{
        ProjectAssetBrowser browser(*path,true,std::move(action));
        DialogBoxParamW(GetModuleHandleW(nullptr),MAKEINTRESOURCEW(IDD_PROJECT_ASSET_BROWSER),owner,&ProjectAssetBrowser::Proc,reinterpret_cast<LPARAM>(&browser));
    }catch(const std::bad_alloc&){MessageBoxW(owner,L"Project asset browser could not allocate memory.",L"Black Engine",MB_OK|MB_ICONWARNING);}
}
inline void OpenCurrentProjectAssetBrowser(HWND owner,document::project::Manifest snapshot,std::uint32_t active,ProjectAssetBrowser::ImportAction action={}){
    try{
        ProjectAssetBrowser browser(std::move(snapshot),active,true,std::move(action));
        DialogBoxParamW(GetModuleHandleW(nullptr),MAKEINTRESOURCEW(IDD_PROJECT_ASSET_BROWSER),owner,&ProjectAssetBrowser::Proc,reinterpret_cast<LPARAM>(&browser));
    }catch(const std::bad_alloc&){MessageBoxW(owner,L"Project asset browser could not allocate memory.",L"Black Engine",MB_OK|MB_ICONWARNING);}
}
} // namespace black::app
