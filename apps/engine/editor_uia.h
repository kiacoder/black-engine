#pragma once
// Explicit server-side UI Automation metadata for standard editor HWNDs.
// The controls still own keyboard and mouse behavior, and retain MSAA.
#include <windows.h>
#include <commctrl.h>
#include <UIAutomation.h>
#include <oleauto.h>
#include <oleacc.h>
#include <new>
#include <cwchar>
#include <atomic>
#include <memory>
#include <string>

namespace black::app {
struct EditorAutomationContext {
    HWND hwnd{};
    std::wstring name;
    int type=0;
    std::atomic<bool> alive{true};
};

class EditorAutomationProvider final : public IRawElementProviderSimple,
                                      public IValueProvider, public IInvokeProvider,
                                      public IToggleProvider {
public:
    explicit EditorAutomationProvider(std::shared_ptr<EditorAutomationContext> context)
        :context_(std::move(context)){}
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID iid,void** out) override {
        if(!out)return E_POINTER;
        *out=nullptr;
        if(iid==__uuidof(IUnknown)||iid==__uuidof(IRawElementProviderSimple))
            *out=static_cast<IRawElementProviderSimple*>(this);
        else if(iid==__uuidof(IValueProvider)&&IsValue())*out=static_cast<IValueProvider*>(this);
        else if(iid==__uuidof(IInvokeProvider)&&IsButton())*out=static_cast<IInvokeProvider*>(this);
        else if(iid==__uuidof(IToggleProvider)&&IsToggle())*out=static_cast<IToggleProvider*>(this);
        else return E_NOINTERFACE;
        AddRef();return S_OK;
    }
    ULONG STDMETHODCALLTYPE AddRef() override {return ++refs_;}
    ULONG STDMETHODCALLTYPE Release() override {const auto left=--refs_;if(!left)delete this;return left;}
    HRESULT STDMETHODCALLTYPE get_ProviderOptions(ProviderOptions* out) override {
        if(!out)return E_POINTER;*out=ProviderOptions_ServerSideProvider;return S_OK;
    }
    HRESULT STDMETHODCALLTYPE GetPatternProvider(PATTERNID id,IUnknown** out) override {
        if(!out)return E_POINTER;*out=nullptr;if(!Alive())return UIA_E_ELEMENTNOTAVAILABLE;
        if(id==UIA_ValuePatternId&&IsValue())return QueryInterface(__uuidof(IValueProvider),reinterpret_cast<void**>(out));
        if(id==UIA_InvokePatternId&&IsButton())return QueryInterface(__uuidof(IInvokeProvider),reinterpret_cast<void**>(out));
        if(id==UIA_TogglePatternId&&IsToggle())return QueryInterface(__uuidof(IToggleProvider),reinterpret_cast<void**>(out));
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE GetPropertyValue(PROPERTYID id,VARIANT* out) override {
        if(!out)return E_POINTER;VariantInit(out);if(!Alive())return UIA_E_ELEMENTNOTAVAILABLE;
        const HWND hwnd=context_->hwnd;
        auto boolean=[&](bool v){out->vt=VT_BOOL;out->boolVal=v?VARIANT_TRUE:VARIANT_FALSE;};
        auto string=[&](const std::wstring& v)->HRESULT{out->vt=VT_BSTR;out->bstrVal=SysAllocString(v.c_str());return out->bstrVal?S_OK:E_OUTOFMEMORY;};
        if(id==UIA_NamePropertyId){
            if(IsStatus()){
                wchar_t buffer[256]{};
                DWORD_PTR ignored=0;
                if(!SendMessageTimeoutW(hwnd,WM_GETTEXT,256,reinterpret_cast<LPARAM>(buffer),
                                        SMTO_ABORTIFHUNG,1000,&ignored))return E_FAIL;
                return string(buffer);
            }
            return string(context_->name);
        }
        if(id==UIA_LiveSettingPropertyId&&IsStatus()){out->vt=VT_I4;out->lVal=Polite;return S_OK;}
        if(id==UIA_AutomationIdPropertyId)return string(std::to_wstring(GetDlgCtrlID(hwnd)));
        if(id==UIA_ControlTypePropertyId){out->vt=VT_I4;out->lVal=context_->type;}
        else if(id==UIA_IsControlElementPropertyId||id==UIA_IsContentElementPropertyId)boolean(true);
        else if(id==UIA_IsKeyboardFocusablePropertyId)boolean(IsWindowEnabled(hwnd)&&(GetWindowLongPtrW(hwnd,GWL_STYLE)&WS_TABSTOP)!=0);
        else if(id==UIA_IsEnabledPropertyId)boolean(IsWindowEnabled(hwnd)!=FALSE);
        else if(id==UIA_IsOffscreenPropertyId)boolean(!IsWindowVisible(hwnd));
        else if(id==UIA_HasKeyboardFocusPropertyId){GUITHREADINFO info{sizeof(info)};boolean(GetGUIThreadInfo(GetWindowThreadProcessId(hwnd,nullptr),&info)&&info.hwndFocus==hwnd);}
        else if(id==UIA_HelpTextPropertyId&&IsList())return string(L"Use Up and Down to select a scene entity.");
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE get_HostRawElementProvider(IRawElementProviderSimple** out) override {
        if(!out)return E_POINTER;*out=nullptr;if(!Alive())return UIA_E_ELEMENTNOTAVAILABLE;
        return UiaHostProviderFromHwnd(context_->hwnd,out);
    }
    HRESULT STDMETHODCALLTYPE SetValue(LPCWSTR value) override {
        if(!Alive())return UIA_E_ELEMENTNOTAVAILABLE;
        if(IsList()||!IsWindowEnabled(context_->hwnd)||!value)return UIA_E_INVALIDOPERATION;
        if(wcsnlen_s(value,49)>=48)return E_INVALIDARG;
        DWORD_PTR result=0;
        return SendMessageTimeoutW(context_->hwnd,WM_SETTEXT,0,reinterpret_cast<LPARAM>(value),
            SMTO_ABORTIFHUNG,1000,&result)&&result?S_OK:E_FAIL;
    }
    HRESULT STDMETHODCALLTYPE get_Value(BSTR* out) override {
        if(!out)return E_POINTER;*out=nullptr;if(!Alive())return UIA_E_ELEMENTNOTAVAILABLE;
        wchar_t buffer[256]{};
        if(IsList()){
            DWORD_PTR index=0,len=0;
            if(!SendMessageTimeoutW(context_->hwnd,LB_GETCURSEL,0,0,SMTO_ABORTIFHUNG,1000,&index))return E_FAIL;
            if(static_cast<LRESULT>(index)!=LB_ERR){
                if(!SendMessageTimeoutW(context_->hwnd,LB_GETTEXTLEN,index,0,SMTO_ABORTIFHUNG,1000,&len)||
                   static_cast<LRESULT>(len)<0||len>=255)return E_FAIL;
                DWORD_PTR ignored=0;
                if(!SendMessageTimeoutW(context_->hwnd,LB_GETTEXT,index,reinterpret_cast<LPARAM>(buffer),
                                        SMTO_ABORTIFHUNG,1000,&ignored))return E_FAIL;
            }
        } else {
            DWORD_PTR length=0;
            if(!SendMessageTimeoutW(context_->hwnd,WM_GETTEXT,256,reinterpret_cast<LPARAM>(buffer),
                                    SMTO_ABORTIFHUNG,1000,&length))return E_FAIL;
        }
        *out=SysAllocString(buffer);return *out?S_OK:E_OUTOFMEMORY;
    }
    HRESULT STDMETHODCALLTYPE get_IsReadOnly(BOOL* out) override {
        if(!out)return E_POINTER;if(!Alive())return UIA_E_ELEMENTNOTAVAILABLE;
        *out=IsList()||(GetWindowLongPtrW(context_->hwnd,GWL_STYLE)&ES_READONLY)!=0||!IsWindowEnabled(context_->hwnd);return S_OK;
    }
    HRESULT STDMETHODCALLTYPE Invoke() override {return Click();}
    HRESULT STDMETHODCALLTYPE Toggle() override {return Click();}
    HRESULT STDMETHODCALLTYPE get_ToggleState(ToggleState* out) override {
        if(!out)return E_POINTER;if(!Alive())return UIA_E_ELEMENTNOTAVAILABLE;DWORD_PTR state=0;
        if(!SendMessageTimeoutW(context_->hwnd,BM_GETCHECK,0,0,SMTO_ABORTIFHUNG,1000,&state))return E_FAIL;
        *out=state==BST_CHECKED?ToggleState_On:state==BST_INDETERMINATE?ToggleState_Indeterminate:ToggleState_Off;return S_OK;
    }
private:
    std::atomic<ULONG> refs_{1};
    std::shared_ptr<EditorAutomationContext> context_;
    bool Alive()const{return context_->alive.load()&&IsWindow(context_->hwnd);}
    bool IsStatus()const{return context_->type==UIA_TextControlTypeId;}
    bool IsList()const{return context_->type==UIA_ListControlTypeId;}
    bool IsValue()const{return IsList()||context_->type==UIA_EditControlTypeId;}
    bool IsButton()const{return context_->type==UIA_ButtonControlTypeId;}
    bool IsToggle()const{return context_->type==UIA_CheckBoxControlTypeId;}
    HRESULT Click(){
        if(!Alive())return UIA_E_ELEMENTNOTAVAILABLE;
        if(!IsWindowEnabled(context_->hwnd))return UIA_E_ELEMENTNOTENABLED;
        return PostMessageW(context_->hwnd,BM_CLICK,0,0)?S_OK:E_FAIL;
    }
};
inline constexpr UINT_PTR kEditorAutomationSubclass=0x4245;
inline LRESULT CALLBACK EditorAutomationSubclass(HWND hwnd,UINT msg,WPARAM wp,LPARAM lp,UINT_PTR id,DWORD_PTR data){
    auto* context=reinterpret_cast<std::shared_ptr<EditorAutomationContext>*>(data);
    if(msg==WM_GETOBJECT&&static_cast<LONG>(lp)==UiaRootObjectId){
        auto* provider=new(std::nothrow) EditorAutomationProvider(*context);
        if(!provider)return 0;
        const auto result=UiaReturnRawElementProvider(hwnd,wp,lp,provider);
        provider->Release();return result;
    }
    if(msg==WM_SETFOCUS&&UiaClientsAreListening()){
        // Send the focus event using the same HWND provider exposed to clients.
        auto* provider=new(std::nothrow) EditorAutomationProvider(*context);
        if(provider){UiaRaiseAutomationEvent(provider,UIA_AutomationFocusChangedEventId);provider->Release();}
    }
    if(msg==WM_NCDESTROY){
        (*context)->alive.store(false);
        RemoveWindowSubclass(hwnd,EditorAutomationSubclass,id);
        delete context;
    }
    return DefSubclassProc(hwnd,msg,wp,lp);
}
inline bool AnnotateEditorAutomation(HWND hwnd,const wchar_t* name,long msaaRole){
    int type=0;
    switch(msaaRole){
    case ROLE_SYSTEM_STATICTEXT:type=UIA_TextControlTypeId;break;
    case ROLE_SYSTEM_LIST:type=UIA_ListControlTypeId;break;
    case ROLE_SYSTEM_TEXT:type=UIA_EditControlTypeId;break;
    case ROLE_SYSTEM_PUSHBUTTON:type=UIA_ButtonControlTypeId;break;
    case ROLE_SYSTEM_CHECKBUTTON:type=UIA_CheckBoxControlTypeId;break;
    default:return false;
    }
    try{
        auto context=std::make_shared<EditorAutomationContext>();
        context->hwnd=hwnd;context->name=name;context->type=type;
        auto* owned=new std::shared_ptr<EditorAutomationContext>(std::move(context));
        if(!SetWindowSubclass(hwnd,EditorAutomationSubclass,kEditorAutomationSubclass,
                             reinterpret_cast<DWORD_PTR>(owned))){delete owned;return false;}
        return true;
    }catch(const std::bad_alloc&){return false;}
}
inline void NotifyEditorStatusAutomation(HWND hwnd){
    DWORD_PTR data=0;
    if(!UiaClientsAreListening()||!GetWindowSubclass(hwnd,EditorAutomationSubclass,kEditorAutomationSubclass,&data))return;
    auto* context=reinterpret_cast<std::shared_ptr<EditorAutomationContext>*>(data);
    auto* provider=new(std::nothrow) EditorAutomationProvider(*context);
    if(provider){UiaRaiseAutomationEvent(provider,UIA_LiveRegionChangedEventId);provider->Release();}
}
} // namespace black::app
