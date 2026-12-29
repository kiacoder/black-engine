#pragma once
#include "scene_editor_win.h"
#include "scene_editor_icons_win.h"
#include <unordered_map>

namespace black::app {
class SceneEditorDrawer {
public:
    enum class Page { Closed, Content, Output };
    enum class Action { None, Relayout, Focus };
    enum : int { ContentButton=40100, OutputButton=40101, Search=40102, RefreshButton=40103,
        PrimaryButton=40104, AssetList=40105, OutputText=40106 };
    ~SceneEditorDrawer(){if(IsWindow(tip_))DestroyWindow(tip_);if(monoFont_)DeleteObject(monoFont_);}
    bool Create(HWND parent){
        parent_=parent;tip_=editor_icons::CreateTip(parent);
        const auto font=static_cast<HFONT>(GetStockObject(DEFAULT_GUI_FONT));
        auto child=[&](const wchar_t* type,const wchar_t* caption,DWORD style,int id){
            HWND h=CreateWindowExW(0,type,caption,WS_CHILD|style,0,0,1,1,parent_,
                reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)),GetModuleHandleW(nullptr),nullptr);
            if(h)SendMessageW(h,WM_SETFONT,reinterpret_cast<WPARAM>(font),FALSE);
            return h;
        };
        contentButton_=child(L"BUTTON",L"Content Drawer",WS_VISIBLE|WS_TABSTOP|BS_OWNERDRAW,ContentButton);
        outputButton_=child(L"BUTTON",L"Output Log",WS_VISIBLE|WS_TABSTOP|BS_OWNERDRAW,OutputButton);
        label_=child(L"STATIC",L"Scene Assets",SS_LEFTNOWORDWRAP|SS_ENDELLIPSIS,0);
        search_=child(L"EDIT",L"",WS_TABSTOP|ES_AUTOHSCROLL,Search);
        refresh_=child(L"BUTTON",L"Refresh",WS_TABSTOP|BS_OWNERDRAW,RefreshButton);
        primary_=child(L"BUTTON",L"Focus instance",WS_TABSTOP|BS_OWNERDRAW,PrimaryButton);
        list_=child(L"LISTBOX",L"",WS_TABSTOP|WS_HSCROLL|LBS_NOTIFY|LBS_OWNERDRAWFIXED|LBS_HASSTRINGS|LBS_MULTICOLUMN|LBS_NOINTEGRALHEIGHT,AssetList);
        output_=child(L"EDIT",L"",WS_TABSTOP|WS_VSCROLL|WS_HSCROLL|ES_MULTILINE|ES_READONLY|ES_AUTOVSCROLL|ES_AUTOHSCROLL,OutputText);
        if(!contentButton_||!outputButton_||!label_||!search_||!refresh_||!primary_||!list_||!output_)return false;
        SendMessageW(search_,EM_SETLIMITTEXT,128,0);
        SendMessageW(output_,EM_SETLIMITTEXT,131072,0);
        SetDpiFont(font,GetDpiForWindow(parent_));
        editor_icons::AddTip(tip_,parent_,contentButton_,L"Content Drawer");
        editor_icons::AddTip(tip_,parent_,outputButton_,L"Output Log");
        AnnotateEditorAutomation(contentButton_,L"Content Drawer",ROLE_SYSTEM_PUSHBUTTON);
        AnnotateEditorAutomation(outputButton_,L"Output Log",ROLE_SYSTEM_PUSHBUTTON);
        AnnotateEditorAutomation(search_,L"Search drawer",ROLE_SYSTEM_TEXT);
        AnnotateEditorAutomation(list_,L"Scene asset geometry cards",ROLE_SYSTEM_LIST);
        AnnotateEditorAutomation(output_,L"Read-only engine and editor output log",ROLE_SYSTEM_TEXT);
        return true;
    }
    void SetDpiFont(HFONT font,UINT dpi){
        if(!parent_||!dpi)return;
        for(HWND h:{contentButton_,outputButton_,label_,search_,refresh_,primary_,list_})
            if(h)SendMessageW(h,WM_SETFONT,reinterpret_cast<WPARAM>(font),TRUE);
        const auto mono=CreateFontW(-MulDiv(12,dpi,96),0,0,0,FW_NORMAL,FALSE,FALSE,FALSE,DEFAULT_CHARSET,OUT_DEFAULT_PRECIS,
            CLIP_DEFAULT_PRECIS,CLEARTYPE_QUALITY,FIXED_PITCH|FF_MODERN,L"Consolas");
        if(mono){SendMessageW(output_,WM_SETFONT,reinterpret_cast<WPARAM>(mono),TRUE);if(monoFont_)DeleteObject(monoFont_);monoFont_=mono;}
        if(list_){SendMessageW(list_,LB_SETITEMHEIGHT,0,MulDiv(94,dpi,96));SendMessageW(list_,LB_SETCOLUMNWIDTH,MulDiv(144,dpi,96),0);}
    }
    int Px(int logical)const noexcept{
        const UINT dpi=parent_?GetDpiForWindow(parent_):96;
        return MulDiv(logical,dpi?dpi:96,96);
    }
    Page Current()const noexcept{return page_;}
    int Height(int panelHeight)const noexcept{return page_==Page::Closed?0:(std::min)(Px(232),(std::max)(0,panelHeight/2));}
    int StatusX()const noexcept{return Px(126);}
    HWND AssetControl()const noexcept{return list_;}
    HWND OutputControl()const noexcept{return output_;}
    HWND SearchControl()const noexcept{return search_;}
    std::size_t VisibleAssets()const noexcept{return visible_.size();}
    std::size_t TotalAssets()const noexcept{return inventory_.rows.size();}
    bool Active(int id)const noexcept{return (id==ContentButton&&page_==Page::Content)||(id==OutputButton&&page_==Page::Output);}
    void Layout(int left,int y,int width,int height,int frameHeight,int footerHeight,bool immersive){
        const int pad=Px(5);
        auto show=[&](HWND h,bool yes){ShowWindow(h,yes?SW_SHOWNA:SW_HIDE);};
        show(contentButton_,!immersive);show(outputButton_,!immersive);
        const bool open=page_!=Page::Closed&&!immersive;
        for(HWND h:{label_,search_,refresh_,primary_})show(h,open);
        show(list_,open&&page_==Page::Content);show(output_,open&&page_==Page::Output);
        if(immersive)return;
        MoveWindow(contentButton_,Px(2),frameHeight-footerHeight+Px(1),Px(69),footerHeight-Px(2),TRUE);
        MoveWindow(outputButton_,Px(73),frameHeight-footerHeight+Px(1),Px(48),footerHeight-Px(2),TRUE);
        if(!open)return;
        const bool wide=width>=Px(690);
        const int row=Px(26),second=wide?y:y+row;
        const int titleWidth=wide?Px(290):width-2*pad;
        MoveWindow(label_,left+pad,y+Px(6),titleWidth,Px(19),TRUE);
        const int searchLeft=wide?left+titleWidth+pad: left+pad;
        const int refreshWidth=Px(68),primaryWidth=Px(104);
        const int right=left+width-pad;
        MoveWindow(primary_,right-primaryWidth,second+Px(3),primaryWidth,row-Px(6),TRUE);
        MoveWindow(refresh_,right-primaryWidth-refreshWidth-pad,second+Px(3),refreshWidth,row-Px(6),TRUE);
        MoveWindow(search_,searchLeft,second+Px(3),(std::max)(1,right-primaryWidth-refreshWidth-2*pad-searchLeft),row-Px(6),TRUE);
        const int bodyY=y+row*(wide?1:2)+Px(2),bodyHeight=(std::max)(1,y+height-bodyY-pad);
        MoveWindow(list_,left+pad,bodyY,(std::max)(1,width-2*pad),bodyHeight,TRUE);
        MoveWindow(output_,left+pad,bodyY,(std::max)(1,width-2*pad),bodyHeight,TRUE);
        SendMessageW(list_,LB_SETITEMHEIGHT,0,Px(94));SendMessageW(list_,LB_SETCOLUMNWIDTH,Px(144),0);
    }
    Action Command(int id,int notification,SceneEditorWindow& editor,const Scene& scene,
                   const std::filesystem::path& log,std::wstring_view status){
        if(refreshing_)return Action::None;
        if(notification==BN_CLICKED&&(id==ContentButton||id==OutputButton)){
            const auto target=id==ContentButton?Page::Content:Page::Output;
            page_=page_==target?Page::Closed:target;
            if(page_==Page::Output)SetTimer(parent_,401,1000,nullptr);
            else KillTimer(parent_,401);
            refreshing_=true;SetWindowTextW(search_,L"");refreshing_=false;
            SendMessageW(search_,0x1501,TRUE,reinterpret_cast<LPARAM>(page_==Page::Output?L"Filter output...":L"Search assets..."));
            SetWindowTextW(primary_,page_==Page::Output?L"Copy log":L"Focus instance");
            InvalidateRect(contentButton_,nullptr,FALSE);InvalidateRect(outputButton_,nullptr,FALSE);
            Refresh(editor,scene,log,status,true);
            return Action::Relayout;
        }
        if(page_==Page::Closed)return Action::None;
        if(id==Search&&notification==EN_CHANGE){Refresh(editor,scene,log,status,true,false);return Action::None;}
        if(id==RefreshButton&&notification==BN_CLICKED){Refresh(editor,scene,log,status,true);return Action::None;}
        if(id==AssetList&&notification==LBN_SELCHANGE){UpdatePrimary();return Action::None;}
        if(page_==Page::Output&&id==PrimaryButton&&notification==BN_CLICKED){
            DWORD start=0,end=0;SendMessageW(output_,EM_GETSEL,reinterpret_cast<WPARAM>(&start),reinterpret_cast<LPARAM>(&end));
            if(start==end){SendMessageW(output_,EM_SETSEL,0,-1);SendMessageW(output_,WM_COPY,0,0);SendMessageW(output_,EM_SETSEL,start,end);}
            else SendMessageW(output_,WM_COPY,0,0);
            return Action::None;
        }
        if(page_==Page::Content&&((id==AssetList&&notification==LBN_DBLCLK)||(id==PrimaryButton&&notification==BN_CLICKED))){
            const auto index=SelectedIndex();
            if(index&&editor.SelectAssetEntity(inventory_.rows[*index].representative))return Action::Focus;
            Refresh(editor,scene,log,status,true);return Action::None;
        }
        return Action::None;
    }
    void Refresh(SceneEditorWindow& editor,const Scene& scene,const std::filesystem::path& log,
                 std::wstring_view status,bool force=false,bool rebuild=true){
        if(page_==Page::Closed)return;
        wchar_t query[129]{};GetWindowTextW(search_,query,129);
        try{
            if(page_==Page::Content){
                const bool changed=identity_!=scene.IdentityV1()||structureRevision_!=scene.StructureRevision()||meshRevision_!=scene.MeshRevision();
                if(!force&&!changed)return;
                std::optional<std::size_t> oldSource;
                if(auto i=SelectedIndex())oldSource=inventory_.rows[*i].source;
                if(changed||(force&&rebuild)){
                    auto next=editor.SceneAssets();
                    bool same=next.rows.size()==inventory_.rows.size();
                    if(same)for(std::size_t i=0;i<next.rows.size();++i)
                        same=same&&SameOwner(next.rows[i].mesh,inventory_.rows[i].mesh);
                    if(!same)thumbnails_.clear();
                    inventory_=std::move(next);identity_=scene.IdentityV1();structureRevision_=scene.StructureRevision();meshRevision_=scene.MeshRevision();
                }
                std::vector<std::size_t> visible;
                for(std::size_t i=0;i<inventory_.rows.size();++i)if(asset_browser::Matches(inventory_.rows[i],query))visible.push_back(i);
                // Install mapping before the native owner-draw notifications.
                visible_=std::move(visible);SendMessageW(list_,WM_SETREDRAW,FALSE,0);
                struct ResumeRedraw{HWND list;~ResumeRedraw(){SendMessageW(list,WM_SETREDRAW,TRUE,0);InvalidateRect(list,nullptr,TRUE);}} resume{list_};
                SendMessageW(list_,LB_RESETCONTENT,0,0);int select=-1;
                for(std::size_t i=0;i<visible_.size();++i){
                    const auto& row=inventory_.rows[visible_[i]];
                    const auto label=asset_browser::AccessibleLabel(row);
                    if(SendMessageW(list_,LB_ADDSTRING,0,reinterpret_cast<LPARAM>(label.c_str()))<0){visible_.resize(i);break;}
                    if(oldSource&&*oldSource==row.source)select=int(i);
                }
                SendMessageW(list_,LB_SETCURSEL,select,0);
                const auto title=L"SCENE ASSETS  "+std::to_wstring(visible_.size())+L"/"+std::to_wstring(inventory_.rows.size())+
                    L" sources  |  geometry previews";
                SetWindowTextW(label_,title.c_str());UpdatePrimary();
            }else{
                std::error_code ec;
                const auto bytes=std::filesystem::file_size(log,ec);
                if(!force&&eventSerial_==editor.SessionEventSerial()&&logBytes_==bytes)return;
                DWORD selStart=0,selEnd=0;SendMessageW(output_,EM_GETSEL,reinterpret_cast<WPARAM>(&selStart),reinterpret_cast<LPARAM>(&selEnd));
                if(!force&&GetFocus()==output_&&selStart!=selEnd)return;
                std::wstring joined;
                auto add=[&](std::wstring_view line){if(asset_browser::ContainsFolded(line,query)){if(joined.size()+line.size()<120000){joined+=line;joined+=L"\r\n";}}};
                add(status);
                for(const auto& line:asset_browser::TailLines(log))add(Wide(line));
                add(L"--- Editor session ---");
                for(const auto& line:editor.SessionEvents())add(line);
                SetWindowTextW(output_,joined.c_str());SendMessageW(output_,EM_SETSEL,-1,-1);SendMessageW(output_,EM_SCROLLCARET,0,0);
                eventSerial_=editor.SessionEventSerial();logBytes_=bytes;
                SetWindowTextW(label_,L"OUTPUT LOG  |  Engine diagnostics and editor events");
                EnableWindow(primary_,!joined.empty());
            }
        }catch(const std::bad_alloc&){SetWindowTextW(label_,L"Drawer memory budget unavailable");}
    }
    bool Draw(const DRAWITEMSTRUCT& item,SceneEditorWindow* editor){
        if(item.CtlID==ContentButton)return editor_icons::DrawButton(item,editor_icons::Icon::Folder,Active(ContentButton),L"Content",false,12);
        if(item.CtlID==OutputButton)return editor_icons::DrawButton(item,editor_icons::Icon::Terminal,Active(OutputButton),L"Log",false,12);
        if(item.CtlID==RefreshButton||item.CtlID==PrimaryButton)return editor_theme::Draw(item,Active(int(item.CtlID)));
        if(item.CtlID!=AssetList)return false;
        const bool dark=editor_theme::Dark(),selected=(item.itemState&ODS_SELECTED)!=0;
        auto rect=item.rcItem;InflateRect(&rect,-Px(3),-Px(3));
        const COLORREF background=dark?(selected?RGB(41,67,103):RGB(41,44,49)):GetSysColor(selected?COLOR_HIGHLIGHT:COLOR_WINDOW);
        HBRUSH card=CreateSolidBrush(background);FillRect(item.hDC,&item.rcItem,editor_theme::Background());FillRect(item.hDC,&rect,card);DeleteObject(card);
        FrameRect(item.hDC,&rect,dark?editor_theme::Resources().lineBrush:GetSysColorBrush(COLOR_BTNSHADOW));
        if(item.itemID>=visible_.size()||!editor)return true;
        const auto& row=inventory_.rows[visible_[item.itemID]];
        try{
            const auto& mask=GetThumbnail(row,*editor);
            if(mask.width&&mask.height&&mask.kind!=black::editor::viewport::selection_outline::Kind::None){
                auto bgr=[](COLORREF c){return (std::uint32_t(GetRValue(c))<<16)|(std::uint32_t(GetGValue(c))<<8)|GetBValue(c);};
                std::vector<std::uint32_t> pixels(std::size_t(mask.width)*mask.height,bgr(background));
                const auto kind=mask.kind;
                for(std::size_t i=0;i<pixels.size();++i){
                    if(i<mask.coverage.size()&&mask.coverage[i])pixels[i]=bgr(dark?RGB(120,137,156):GetSysColor(COLOR_GRAYTEXT));
                    if(mask.edge[i])pixels[i]=bgr(dark?(kind==black::editor::viewport::selection_outline::Kind::Bounds?RGB(210,172,99):RGB(174,209,246)):GetSysColor(COLOR_WINDOWTEXT));
                }
                BITMAPINFO dib{};dib.bmiHeader.biSize=sizeof(BITMAPINFOHEADER);dib.bmiHeader.biWidth=static_cast<LONG>(mask.width);
                dib.bmiHeader.biHeight=-static_cast<LONG>(mask.height);dib.bmiHeader.biPlanes=1;dib.bmiHeader.biBitCount=32;dib.bmiHeader.biCompression=BI_RGB;
                const int size=Px(55);
                StretchDIBits(item.hDC,(rect.left+rect.right-size)/2,rect.top+Px(2),size,size,
                    0,0,mask.width,mask.height,pixels.data(),&dib,DIB_RGB_COLORS,SRCCOPY);
            }
            SetBkMode(item.hDC,TRANSPARENT);
            SetTextColor(item.hDC,dark?editor_theme::text:GetSysColor(selected?COLOR_HIGHLIGHTTEXT:COLOR_WINDOWTEXT));
            RECT name{rect.left+Px(5),rect.top+Px(55),rect.right-Px(5),rect.top+Px(72)};
            DrawTextW(item.hDC,row.name.c_str(),-1,&name,DT_CENTER|DT_SINGLELINE|DT_END_ELLIPSIS|DT_NOPREFIX);
            const auto detail=std::to_wstring(row.instances)+L" inst. / "+std::to_wstring(row.mesh?row.mesh->indices.size()/3:0)+L" tris";
            SetTextColor(item.hDC,dark?editor_theme::muted:GetSysColor(selected?COLOR_HIGHLIGHTTEXT:COLOR_GRAYTEXT));
            RECT stats{rect.left+Px(4),rect.top+Px(71),rect.right-Px(4),rect.bottom};
            DrawTextW(item.hDC,detail.c_str(),-1,&stats,DT_CENTER|DT_SINGLELINE|DT_END_ELLIPSIS|DT_NOPREFIX);
        }catch(const std::bad_alloc&){}
        if(item.itemState&ODS_FOCUS){InflateRect(&rect,-2,-2);DrawFocusRect(item.hDC,&rect);}
        return true;
    }
private:
    HWND tip_=nullptr;
    HWND parent_=nullptr,contentButton_=nullptr,outputButton_=nullptr,label_=nullptr,search_=nullptr,refresh_=nullptr,primary_=nullptr,list_=nullptr,output_=nullptr;
    HFONT monoFont_=nullptr;
    Page page_=Page::Closed;bool refreshing_=false;
    std::uint64_t identity_=0,eventSerial_=0;
    std::uint64_t structureRevision_=0,meshRevision_=0;std::uintmax_t logBytes_=0;
    asset_browser::Inventory inventory_;
    std::vector<std::size_t> visible_;
    std::unordered_map<std::size_t,editor::viewport::selection_outline::Mask> thumbnails_;
    static std::wstring Wide(std::string_view text){
        if(text.empty())return {};
        const auto bytes=int((std::min)(text.size(),std::size_t(2048)));
        int n=MultiByteToWideChar(CP_UTF8,0,text.data(),bytes,nullptr,0);
        if(n<=0)return L"(log encoding unavailable)";
        std::wstring out(std::size_t(n),L'\0');MultiByteToWideChar(CP_UTF8,0,text.data(),bytes,out.data(),n);return out;
    }
    std::optional<std::size_t> SelectedIndex()const{
        const auto index=SendMessageW(list_,LB_GETCURSEL,0,0);
        if(index<0||std::size_t(index)>=visible_.size())return {};
        return visible_[index];
    }
    void UpdatePrimary(){
        const auto index=SelectedIndex();
        EnableWindow(primary_,index&&bool(inventory_.rows[*index].representative));
    }
    const editor::viewport::selection_outline::Mask& GetThumbnail(const asset_browser::Row& row,SceneEditorWindow& editor){
        if(auto it=thumbnails_.find(row.source);it!=thumbnails_.end())return it->second;
        if(thumbnails_.size()>=160)thumbnails_.clear();
        return thumbnails_.emplace(row.source,editor.AssetThumbnail(row)).first->second;
    }
};
}
