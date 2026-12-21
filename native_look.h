#pragma once
// Native post-process setting signatures/offsets referenced from Lyall's MIT
// FF7RemakeFix a60d6519cd532bdd77f7670e841445283e28a95d and
// FF7RebirthFix 21ec6de00230a4310a4c6cc51679117847025ddb (see NOTICE).
#include <windows.h>
#include <safetyhook.hpp>
#include <atomic>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <mutex>
namespace native_look {
struct Control {
    const char *enable_key, *value_key, *label;
    int initial, lo, hi;
    std::atomic<bool> enabled{false};
    std::atomic<int> value;
    std::atomic<float> seen{-1.f};
    Control(const char* e,const char* v,const char* l,int init,int a,int b)
      :enable_key(e),value_key(v),label(l),initial(init),lo(a),hi(b),value(init){}
};
inline constexpr const char* section="NativeLook";
inline Control bloom("BloomOverride","BloomIntensity","Bloom intensity",150,0,600);
inline Control highlight("HighlightOverride","HighlightGain","Highlight intensity",150,100,300);
inline Control vignette("VignetteOverride","VignetteIntensity","Vignette intensity",25,0,100);
inline SafetyHookMid hook;
inline std::mutex install_mutex;
inline std::atomic<int> state{0}; // 0 idle, 1 installed, -1 unavailable
inline std::atomic<unsigned> hits{0};
#ifdef FF7_NATIVE_REBIRTH
inline constexpr int pattern[]={0x80,-1,-1,0xFE,0xC5,-1,-1,0x48,0x8B,-1,-1,-1,0x48,0x8B,-1,-1,-1,0x48,0x8B,-1,-1,-1,0xC5,-1,-1,-1,-1,-1,0x48,0x83,-1,-1};
inline constexpr size_t hook_offset=0,bloom_offset=0x23C,highlight_offset=0x17C,vignette_offset=0x464;
#else
inline constexpr int pattern[]={0x89,-1,-1,-1,-1,-1,0x83,-1,-1,-1,-1,-1,0xFE,0x48,0x8B,-1,-1,-1,0x48,0x83,-1,-1,0x5F,0xC3};
inline constexpr size_t hook_offset=0xD,bloom_offset=0x230,highlight_offset=0x16C,vignette_offset=0x418;
#endif
inline bool active(){return bloom.enabled.load()||highlight.enabled.load()||vignette.enabled.load();}
inline uint8_t* find_site(){
    auto* base=reinterpret_cast<uint8_t*>(GetModuleHandleW(nullptr));
    if(!base)return nullptr;
    auto* dos=reinterpret_cast<IMAGE_DOS_HEADER*>(base);
    if(dos->e_magic!=IMAGE_DOS_SIGNATURE||dos->e_lfanew<=0)return nullptr;
    auto* nt=reinterpret_cast<IMAGE_NT_HEADERS64*>(base+dos->e_lfanew);
    if(nt->Signature!=IMAGE_NT_SIGNATURE||nt->OptionalHeader.Magic!=IMAGE_NT_OPTIONAL_HDR64_MAGIC)return nullptr;
    auto* sec=IMAGE_FIRST_SECTION(nt);
    uint8_t* found=nullptr;
    constexpr size_t count=sizeof(pattern)/sizeof(pattern[0]);
    for(unsigned j=0;j<nt->FileHeader.NumberOfSections;++j){
        if(!(sec[j].Characteristics&IMAGE_SCN_MEM_EXECUTE))continue;
        size_t start=sec[j].VirtualAddress;
        if(start>=nt->OptionalHeader.SizeOfImage)continue;
        size_t n=std::min<size_t>(sec[j].Misc.VirtualSize,nt->OptionalHeader.SizeOfImage-start);
        for(size_t i=0;i+count<=n;++i){
            auto* p=base+start+i;
            size_t k=0;
            for(;k<count;++k)if(pattern[k]>=0&&p[k]!=pattern[k])break;
            if(k==count){if(found)return nullptr;found=p+hook_offset;}
        }
    }
    return found;
}
inline bool writable(const void* p,size_t bytes){
    MEMORY_BASIC_INFORMATION m{};
    if(!p||!VirtualQuery(p,&m,sizeof(m))||m.State!=MEM_COMMIT||(m.Protect&(PAGE_GUARD|PAGE_NOACCESS)))return false;
    const DWORD prot=m.Protect&0xff;
    if(prot!=PAGE_READWRITE&&prot!=PAGE_WRITECOPY&&prot!=PAGE_EXECUTE_READWRITE&&prot!=PAGE_EXECUTE_WRITECOPY)return false;
    const auto addr=reinterpret_cast<uintptr_t>(p),begin=reinterpret_cast<uintptr_t>(m.BaseAddress);
    return addr>=begin&&addr-begin<=m.RegionSize&&bytes<=m.RegionSize-(addr-begin);
}
inline void apply(Control& c,uint8_t* p,size_t offset,float max_native){
    float old;std::memcpy(&old,p+offset,sizeof(old));
    if(!std::isfinite(old)||old<0.f||old>max_native)return;
    c.seen.store(old,std::memory_order_relaxed);
    if(c.enabled.load(std::memory_order_relaxed)){
        const float value=c.value.load(std::memory_order_relaxed)*.01f;
        // Absolute native values prevent compounding across repeated callbacks.
        std::memcpy(p+offset,&value,sizeof(value));
    }
}
inline void callback(SafetyHookContext& ctx){
    if(!active())return;
    auto* p=reinterpret_cast<uint8_t*>(ctx.rbx);
    if(!writable(p,vignette_offset+sizeof(float)))return;
    // Require plausible values for all three independently identified fields.
    float b,h,v;std::memcpy(&b,p+bloom_offset,4);std::memcpy(&h,p+highlight_offset,4);std::memcpy(&v,p+vignette_offset,4);
    if(!std::isfinite(b)||b<0||b>100||!std::isfinite(h)||h<0||h>32||!std::isfinite(v)||v<0||v>10)return;
    ++hits;
    apply(bloom,p,bloom_offset,100);
    apply(highlight,p,highlight_offset,32);
    apply(vignette,p,vignette_offset,10);
}
inline void ensure(){
    if(!active()||state.load()!=0)return;
    std::lock_guard<std::mutex> lock(install_mutex);
    if(state.load()!=0)return;
    auto* target=find_site();
    if(!target){state=-1;return;}
    hook=safetyhook::create_mid(target,callback);
    state=hook?1:-1;
}
inline void load(){
    for(auto* c:{&bloom,&highlight,&vignette}){
        int enabled=0,value=c->initial;
        reshade::get_config_value(nullptr,section,c->enable_key,enabled);
        reshade::get_config_value(nullptr,section,c->value_key,value);
        c->value=std::clamp(value,c->lo,c->hi);c->enabled=enabled!=0;
    }
}
inline void draw(){
    ImGui::Separator();ImGui::TextUnformatted("Native scene lighting & lens");
    for(auto* c:{&bloom,&highlight,&vignette}){
        ImGui::PushID(c->value_key);
        bool on=c->enabled.load();
        if(ImGui::Checkbox(c->label,&on)){
            c->enabled=on;reshade::set_config_value(nullptr,section,c->enable_key,on?1:0);
        }
        int value=c->value.load();
        if(ImGui::SliderInt("Intensity (native x100)",&value,c->lo,c->hi,"%d")){
            c->value=value;reshade::set_config_value(nullptr,section,c->value_key,value);
        }
        if(c->seen.load()>=0)ImGui::TextDisabled("Last observed setting: %.2f",c->seen.load());
        ImGui::PopID();
    }
    ImGui::TextWrapped("100 = native scalar 1.0, not a relative scene multiplier. Highlight gain adjusts the bright grading range, not individual lamps.");
    ensure();
    ImGui::TextDisabled("Native post-process hook: %s | callbacks %u",state.load()==1?"installed":state.load()==-1?"unavailable (pattern or hook failed)":"inactive",hits.load());
    ImGui::TextDisabled("If another mod hooks these settings, disable its vignette override and restart.");
}
inline void shutdown(){hook.reset();state=0;}
}
