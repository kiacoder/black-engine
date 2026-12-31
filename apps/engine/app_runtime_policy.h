#pragma once
#include "rhi/rhi_types.h"
#include <algorithm>
#include <chrono>
#include <cstdint>
#include <filesystem>
#include <limits>
#include <string>
#include <string_view>

namespace black::app {
// Runtime discovery is anchored to the running executable, never the build
// machine path or arbitrary working directory. Limit upward traversal.
template<class Match>
inline std::filesystem::path FindRuntimeAncestor(std::filesystem::path directory,Match&& match) {
    if(directory.empty()||!directory.is_absolute())return {};
    for(unsigned depth=0;depth<8;++depth){
        if(match(directory))return directory;
        const auto parent=directory.parent_path();
        if(parent.empty()||parent==directory)break;
        directory=parent;
    }
    return {};
}
inline bool RuntimeRegularFile(const std::filesystem::path& path) {
    std::error_code ec;
    return std::filesystem::is_regular_file(path,ec)&&!ec;
}
inline std::filesystem::path FindRuntimeCheckout(const std::filesystem::path& executableDirectory){
    return FindRuntimeAncestor(executableDirectory,[](const auto& candidate){
        return RuntimeRegularFile(candidate/"CMakeLists.txt")&&RuntimeRegularFile(candidate/"apps/engine/main.cpp");
    });
}
struct RuntimeHorizonRoot {
    std::filesystem::path root;
    bool packaged=false;
};
inline RuntimeHorizonRoot ResolveRuntimeHorizonRoot(const std::filesystem::path& executableDirectory,
                                                    std::wstring_view overrideRoot){
    if(executableDirectory.is_absolute()&&RuntimeRegularFile(executableDirectory/"HORIZON-PACKAGE.json"))
        return {executableDirectory,true};
    if(!overrideRoot.empty()){
        const std::filesystem::path chosen(overrideRoot);
        return {chosen.is_absolute()?chosen:std::filesystem::path{},false};
    }
    return {FindRuntimeCheckout(executableDirectory),false};
}
inline std::filesystem::path ResolveRuntimeSkinAsset(const std::filesystem::path& executableDirectory){
    if(!executableDirectory.is_absolute())return {};
    const auto packaged=executableDirectory/"assets/locomotion.bchar";
    if(RuntimeRegularFile(packaged))return packaged;
    const auto checkout=FindRuntimeCheckout(executableDirectory);
    if(checkout.empty())return {};
    const auto skin=checkout/"tests/assets/interchange_skin/blender_walker.glb";
    return RuntimeRegularFile(skin)?skin:std::filesystem::path{};
}
// Clip a valid UTF-8 diagnostic at the preceding complete codepoint.
inline std::size_t Utf8PrefixLength(std::string_view text,std::size_t limit) noexcept {
    auto length=(std::min)(text.size(),limit);
    if(length==text.size())return length;
    while(length>0&&(static_cast<unsigned char>(text[length])&0xc0)==0x80)--length;
    return length;
}
// Strict bounded decimal parsing; output changes only on success.
inline bool ParseBoundedUnsigned(std::wstring_view raw,std::uint64_t maximum,std::uint64_t& value) noexcept {
    if(raw.empty())return false;
    std::uint64_t parsed=0;
    for(wchar_t c:raw) {
        if(c<L'0'||c>L'9')return false;
        const auto digit=static_cast<std::uint64_t>(c-L'0');
        if(digit>maximum||parsed>(maximum-digit)/10)return false;
        parsed=parsed*10+digit;
    }
    value=parsed;return true;
}
class PreviewTitleCadence {
public:
    using Clock=std::chrono::steady_clock;
    bool Due(Clock::time_point now) noexcept {
        if(started_&&now<next_)return false;
        started_=true;next_=now+std::chrono::milliseconds(250);return true;
    }
private:
    bool started_=false;
    Clock::time_point next_{};
};
// Only fast nonblocking presentation needs additional pacing.
inline unsigned PreviewFrameWaitMs(PreviewTitleCadence::Clock::time_point start,
                                   PreviewTitleCadence::Clock::time_point end) noexcept {
    const auto remaining=std::chrono::milliseconds(8)-(end-start);
    if(remaining<=decltype(remaining)::zero())return 0;
    return static_cast<unsigned>((std::min)(std::chrono::milliseconds(8),
        std::chrono::ceil<std::chrono::milliseconds>(remaining)).count());
}
struct Arguments {
    bool noDialogs=false;
    bool verifyHorizon=false;
    bool verifyRenderRetry=false;
    bool verifyInput=false;
    bool editor=false;
    bool verifyEditor=false;
    bool intelligenceStdio=false;
    bool editorAudit=false;
    bool verifyEditorRender=false;
    bool valid=true;
};
inline Arguments ParseArguments(std::wstring_view raw) {
    Arguments result;
    while(!raw.empty()){
        const auto first=raw.find_first_not_of(L" \t\r\n");
        if(first==std::wstring_view::npos)break;
        raw.remove_prefix(first);
        const auto end=raw.find_first_of(L" \t\r\n");
        const auto token=raw.substr(0,end);
        if(token==L"--no-dialog")result.noDialogs=true;
        else if(token==L"--verify-horizon-assets")result.verifyHorizon=true;
        else if(token==L"--verify-render-retry")result.verifyRenderRetry=true;
        else if(token==L"--verify-input")result.verifyInput=true;
        else if(token==L"--editor")result.editor=true;
        else if(token==L"--verify-editor")result.verifyEditor=true;
        else if(token==L"--intelligence-stdio")result.intelligenceStdio=true;
        else if(token==L"--editor-audit")result.editorAudit=true;
        else if(token==L"--verify-editor-render")result.verifyEditorRender=true;
        else result.valid=false;
        if(end==std::wstring_view::npos)break;
        raw.remove_prefix(end);
    }
    return result;
}
inline int MouseY(int delta,bool invert) noexcept {
    if(!invert)return delta;
    return delta==(std::numeric_limits<int>::min)()?(std::numeric_limits<int>::max)():-delta;
}
struct BackendSelection {
    rhi::Api api=rhi::Api::Direct3D;
    rhi::ApiVersion generation{12,0};
    bool valid=true;
};
inline BackendSelection SelectBackend(std::wstring_view raw,bool packaged) {
    std::wstring name(raw);
    for(auto& c:name)if(c>=L'A'&&c<=L'Z')c+=L'a'-L'A';
    if(name.empty())return {packaged?rhi::Api::Vulkan:rhi::Api::Direct3D,{12,0},true};
    if(name==L"vulkan")return {rhi::Api::Vulkan,{12,0},true};
    if(name==L"opengl")return {rhi::Api::OpenGL,{12,0},true};
    if(name==L"d3d12"||name==L"direct3d")return {rhi::Api::Direct3D,{12,0},true};
    if(name==L"d3d11")return {rhi::Api::Direct3D,{11,0},true};
    if(name==L"d3d9")return {rhi::Api::Direct3D,{9,0},true};
    return {rhi::Api::Direct3D,{12,0},false};
}
inline constexpr wchar_t kBackendHelp[]=L"Invalid BLACK_ENGINE_BACKEND. Accepted values: d3d12, d3d11, d3d9, direct3d, vulkan, opengl.";

class RenderRetry {
public:
    using Clock=std::chrono::steady_clock;
    static constexpr unsigned maxAttempts=3;
    void Failure(Clock::time_point now) {
        if (awaitingLostDevice_) { awaitingLostDevice_=false; failures_=0; }
        if(failures_<maxAttempts)++failures_;
        next_=now+std::chrono::milliseconds(250*failures_);
    }
    // A cooperative-level DEVICELOST is not a generic failed render; screen
    // lock can last arbitrarily long. Poll at a bounded interval without using
    // up the three ordinary failure attempts. Return true on first entry.
    bool AwaitD3D9Recovery(Clock::time_point now) {
        const bool first = !awaitingLostDevice_;
        awaitingLostDevice_=true;
        failures_=1;
        next_=now+std::chrono::milliseconds(250);
        return first;
    }
    void Reset() { failures_=0;next_={};awaitingLostDevice_=false; }
    unsigned Failures() const { return failures_; }
    bool Exhausted() const { return failures_>=maxAttempts; }
    bool Ready(Clock::time_point now) const { return !Exhausted()&&(!failures_||now>=next_); }
    // Return a bounded wait even when the ordinary on-demand idle interval
    // is longer; failed frames must not busy-spin.
    unsigned WaitMs(Clock::time_point now,unsigned ordinary) const {
        if(!failures_||Exhausted())return ordinary;
        if(now>=next_)return 1;
        const auto ms=std::chrono::duration_cast<std::chrono::milliseconds>(next_-now).count();
        const auto bounded=static_cast<unsigned>(ms>0?ms:1);
        return bounded<ordinary?bounded:ordinary;
    }
private:
    unsigned failures_=0;
    bool awaitingLostDevice_=false;
    Clock::time_point next_{};
};

inline std::filesystem::path BootLogPath(const std::filesystem::path& localAppData,
                                         unsigned long pid) {
    if(!localAppData.is_absolute())return {};
    return localAppData/L"Black Engine"/L"Logs"/(L"project_horizon_boot-"+std::to_wstring(pid)+L".log");
}
} // namespace black::app
