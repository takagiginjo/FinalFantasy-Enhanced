#pragma once
// Native post-process setting signatures/offsets referenced from Lyall's MIT
// FF7RemakeFix a60d6519cd532bdd77f7670e841445283e28a95d and
// FF7RebirthFix 21ec6de00230a4310a4c6cc51679117847025ddb (see NOTICE).
//
// What changed since the first version, for Rebirth:
//  - Each setting is checked and applied on its own. Before, one field with an implausible
//    value at its offset (a wrong offset after a game update, say) stopped all three.
//  - The signature scan takes the first match in the image, as FF7RebirthFix does, instead of
//    giving up when the pattern occurs twice. The matches are logged.
//  - A failed scan or hook is tried again every few seconds instead of staying failed.
//  - The vignette drives both of Rebirth's vignette fields (VignetteIntensity, which is what
//    the Remake setting drives, and LensVignetteIntensity, which FF7RebirthFix drives).
//  - The bloom field is checked against Unreal's default bloom sizes that sit right behind it,
//    and moved if the game's layout has shifted.
//  - The offsets can be set in ReShade.ini, and the overlay shows what the hook sees.
#include <windows.h>
#include <safetyhook.hpp>
#include <atomic>
#include <algorithm>
#include <cmath>
#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <mutex>
namespace native_look {
struct Control {
    const char *enable_key, *value_key, *label;
    int initial, lo, hi;
    std::atomic<bool> enabled{false};
    std::atomic<int> value;
    std::atomic<float> seen{-1.f};
    std::atomic<unsigned> applied{0}, implausible{0};
    Control(const char* e,const char* v,const char* l,int init,int a,int b)
      :enable_key(e),value_key(v),label(l),initial(init),lo(a),hi(b),value(init){}
};
inline constexpr const char* section="NativeLook";
inline Control bloom("BloomOverride","BloomIntensity","Bloom intensity",150,0,600);
inline Control highlight("HighlightOverride","HighlightGain","Highlight intensity",150,100,300);
inline Control vignette("VignetteOverride","VignetteIntensity","Vignette intensity",25,0,100);
inline SafetyHookMid hook;
inline std::mutex install_mutex;
inline std::atomic<int> state{0}; // 0 idle, 1 installed, -1 unavailable (retried)
inline std::atomic<unsigned> hits{0}, rejected{0}, attempts{0}, site_matches{0};
inline std::atomic<uint64_t> last_try{0}, site_rva{0};
inline void (*log_line)(const char*)=nullptr;
inline void say(const char* fmt,...){
    if(!log_line)return;
    char buf[320];va_list args;va_start(args,fmt);vsnprintf(buf,sizeof(buf),fmt,args);va_end(args);
    log_line(buf);
}
#ifdef FF7_NATIVE_REBIRTH
inline constexpr bool rebirth=true;
inline constexpr int pattern[]={0x80,-1,-1,0xFE,0xC5,-1,-1,0x48,0x8B,-1,-1,-1,0x48,0x8B,-1,-1,-1,0x48,0x8B,-1,-1,-1,0xC5,-1,-1,-1,-1,-1,0x48,0x83,-1,-1};
inline constexpr size_t hook_offset=0;
// FPostProcessSettings of Rebirth: BloomIntensity 0x23C, ColorGainHighlights.W 0x17C,
// LensVignetteIntensity 0x464, VignetteIntensity 0x460.
inline std::atomic<size_t> bloom_offset{0x23C},highlight_offset{0x17C},vignette_offset{0x464},vignette_std_offset{0x460};
#else
inline constexpr bool rebirth=false;
inline constexpr int pattern[]={0x89,-1,-1,-1,-1,-1,0x83,-1,-1,-1,-1,-1,0xFE,0x48,0x8B,-1,-1,-1,0x48,0x83,-1,-1,0x5F,0xC3};
inline constexpr size_t hook_offset=0xD;
inline std::atomic<size_t> bloom_offset{0x230},highlight_offset{0x16C},vignette_offset{0x418},vignette_std_offset{0};
#endif
// Rebirth only: which vignette field the slider drives. 0 lens, 1 standard, 2 both.
inline std::atomic<int> vignette_target{2};
inline std::atomic<float> vignette_std_seen{-1.f};
inline std::atomic<bool> dump_request{false};
inline std::atomic<int> calibration{0}; // 0 looking, 1 matched at the SDK offset, 2 moved, -1 not found
inline bool active(){return bloom.enabled.load()||highlight.enabled.load()||vignette.enabled.load();}
inline uint8_t* find_site(){
    auto* base=reinterpret_cast<uint8_t*>(GetModuleHandleW(nullptr));
    if(!base)return nullptr;
    auto* dos=reinterpret_cast<IMAGE_DOS_HEADER*>(base);
    if(dos->e_magic!=IMAGE_DOS_SIGNATURE||dos->e_lfanew<=0)return nullptr;
    auto* nt=reinterpret_cast<IMAGE_NT_HEADERS64*>(base+dos->e_lfanew);
    if(nt->Signature!=IMAGE_NT_SIGNATURE||nt->OptionalHeader.Magic!=IMAGE_NT_OPTIONAL_HDR64_MAGIC)return nullptr;
    auto* sec=IMAGE_FIRST_SECTION(nt);
    uint8_t* first=nullptr;
    unsigned matches=0;
    constexpr size_t count=sizeof(pattern)/sizeof(pattern[0]);
    for(unsigned j=0;j<nt->FileHeader.NumberOfSections&&matches<8;++j){
        if(!(sec[j].Characteristics&IMAGE_SCN_MEM_EXECUTE))continue;
        size_t start=sec[j].VirtualAddress;
        if(start>=nt->OptionalHeader.SizeOfImage)continue;
        size_t n=std::min<size_t>(sec[j].Misc.VirtualSize,nt->OptionalHeader.SizeOfImage-start);
        for(size_t i=0;i+count<=n&&matches<8;++i){
            auto* p=base+start+i;
            size_t k=0;
            for(;k<count;++k)if(pattern[k]>=0&&p[k]!=pattern[k])break;
            if(k==count){++matches;if(!first)first=p+hook_offset;}
        }
    }
    site_matches=matches;
    if(first)site_rva=static_cast<uint64_t>(first-base);
    return first; // the first match, as FF7RebirthFix does
}
inline bool writable(const void* p,size_t bytes){
    MEMORY_BASIC_INFORMATION m{};
    if(!p||!VirtualQuery(p,&m,sizeof(m))||m.State!=MEM_COMMIT||(m.Protect&(PAGE_GUARD|PAGE_NOACCESS)))return false;
    const DWORD prot=m.Protect&0xff;
    if(prot!=PAGE_READWRITE&&prot!=PAGE_WRITECOPY&&prot!=PAGE_EXECUTE_READWRITE&&prot!=PAGE_EXECUTE_WRITECOPY)return false;
    const auto addr=reinterpret_cast<uintptr_t>(p),begin=reinterpret_cast<uintptr_t>(m.BaseAddress);
    return addr>=begin&&addr-begin<=m.RegionSize&&bytes<=m.RegionSize-(addr-begin);
}
inline float read_float(const uint8_t* p,size_t offset){float v;std::memcpy(&v,p+offset,sizeof(v));return v;}
inline bool plausible(float v,float max_native){return std::isfinite(v)&&v>=0.f&&v<=max_native;}
// One field: note what is there, and write the slider's value when it is switched on.
// Absolute native values prevent compounding across repeated callbacks.
inline void apply(Control& c,uint8_t* p,size_t offset,float max_native,std::atomic<float>& seen){
    if(!offset)return;
    const float old=read_float(p,offset);
    if(!plausible(old,max_native)){++c.implausible;return;}
    seen.store(old,std::memory_order_relaxed);
    if(c.enabled.load(std::memory_order_relaxed)){
        const float value=c.value.load(std::memory_order_relaxed)*.01f;
        std::memcpy(p+offset,&value,sizeof(value));
        ++c.applied;
    }
}
// Unreal's default bloom sizes sit right behind BloomIntensity: BloomThreshold -1, BloomSizeScale 4,
// Bloom1Size..Bloom6Size 0.3 1 2 10 30 64. If they are found elsewhere than expected, the layout
// has moved and BloomIntensity moves with it. Nothing changes when the game tunes these values.
inline void calibrate(const uint8_t* p){
    static constexpr float sig[8]={-1.f,4.f,.3f,1.f,2.f,10.f,30.f,64.f};
    const size_t expected=bloom_offset.load()+4;
    auto matches_at=[&](size_t o){
        for(int i=0;i<8;++i)if(!(std::fabs(read_float(p,o+i*4)-sig[i])<=.01f+.002f*std::fabs(sig[i])))return false;
        return true;
    };
    if(matches_at(expected)){calibration=1;say("native look: bloom sizes found where expected, BloomIntensity at 0x%zX",expected-4);return;}
    for(size_t o=0x100;o+32<=0x5C0;o+=4)if(matches_at(o)){
        bloom_offset=o-4;calibration=2;
        say("native look: bloom sizes found at 0x%zX, not 0x%zX: BloomIntensity moved to 0x%zX",o,expected,o-4);
        return;
    }
    static std::atomic<int> tries{0};
    if(++tries>=300){calibration=-1;say("native look: the default bloom sizes were not found, BloomIntensity stays at 0x%zX",bloom_offset.load());}
}
inline void dump_around(const uint8_t* p,size_t center,const char* what){
    const size_t first=(center&~size_t(31))-32;
    for(size_t o=first;o<first+128;o+=32)
        say("post-process %s 0x%03zX: %g %g %g %g %g %g %g %g",what,o,read_float(p,o),read_float(p,o+4),read_float(p,o+8),
            read_float(p,o+12),read_float(p,o+16),read_float(p,o+20),read_float(p,o+24),read_float(p,o+28));
}
inline void dump(const uint8_t* p){
    say("post-process dump, settings at %p, offsets bloom 0x%zX highlight 0x%zX vignette 0x%zX standard vignette 0x%zX",
        static_cast<const void*>(p),bloom_offset.load(),highlight_offset.load(),vignette_offset.load(),vignette_std_offset.load());
    dump_around(p,bloom_offset.load(),"bloom");
    dump_around(p,highlight_offset.load(),"highlight");
    dump_around(p,vignette_offset.load(),"vignette");
}
inline void callback(SafetyHookContext& ctx){
    const bool want_dump=dump_request.load(std::memory_order_relaxed);
    if(!active()&&!want_dump)return;
    auto* p=reinterpret_cast<uint8_t*>(ctx.rbx);
    const size_t need=std::max({bloom_offset.load(),highlight_offset.load(),vignette_offset.load(),vignette_std_offset.load()})+sizeof(float);
    if(!writable(p,std::max<size_t>(need,0x140))){++rejected;return;}
    ++hits;
    if(want_dump&&dump_request.exchange(false)&&writable(p,0x5C0))dump(p);
    if(calibration.load()==0&&writable(p,0x5C0))calibrate(p);
    // Each field on its own: a wrong offset for one must not stop the others.
    apply(bloom,p,bloom_offset.load(),100,bloom.seen);
    apply(highlight,p,highlight_offset.load(),32,highlight.seen);
    if(rebirth){
        const int target=vignette_target.load();
        if(target!=1)apply(vignette,p,vignette_offset.load(),10,vignette.seen);
        if(target!=0)apply(vignette,p,vignette_std_offset.load(),10,vignette_std_seen);
    }else apply(vignette,p,vignette_offset.load(),10,vignette.seen);
}
inline void ensure(){
    if(!active()||state.load()==1)return;
    if(state.load()==-1){
        // Failed before: try again every 5 s, up to 12 times, in case the game's code was not ready.
        if(attempts.load()>=12)return;
        if(GetTickCount64()-last_try.load()<5000)return;
    }
    std::lock_guard<std::mutex> lock(install_mutex);
    if(state.load()==1)return;
    last_try=GetTickCount64();++attempts;
    auto* target=find_site();
    if(!target){state=-1;say("native look: no match for the post-process signature (attempt %u)",attempts.load());return;}
    say("native look: signature matched %u time(s), hooking the first at exe+0x%llX",site_matches.load(),
        static_cast<unsigned long long>(site_rva.load()));
    hook=safetyhook::create_mid(target,callback);
    state=hook?1:-1;
    if(state.load()!=1)say("native look: the hook could not be installed (attempt %u)",attempts.load());
}
inline void load(){
    for(auto* c:{&bloom,&highlight,&vignette}){
        int enabled=0,value=c->initial;
        reshade::get_config_value(nullptr,section,c->enable_key,enabled);
        reshade::get_config_value(nullptr,section,c->value_key,value);
        c->value=std::clamp(value,c->lo,c->hi);c->enabled=enabled!=0;
    }
    // Offsets into FPostProcessSettings, decimal, for a game version whose layout moved.
    auto offset=[](const char* key,std::atomic<size_t>& dst){
        int v=0;
        if(reshade::get_config_value(nullptr,section,key,v)&&v>0&&v<0x5C0&&(v&3)==0)dst=static_cast<size_t>(v);
    };
    offset("BloomOffset",bloom_offset);offset("HighlightOffset",highlight_offset);
    offset("VignetteOffset",vignette_offset);
    if(rebirth)offset("VignetteStdOffset",vignette_std_offset);
    int target=2;reshade::get_config_value(nullptr,section,"VignetteTarget",target);
    vignette_target=std::clamp(target,0,2);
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
        if(c==&vignette&&rebirth){
            int target=vignette_target.load();
            if(ImGui::Combo("Vignette field",&target,"Lens (FF7RebirthFix)\0Standard (as Remake)\0Both\0")){
                vignette_target=target;reshade::set_config_value(nullptr,section,"VignetteTarget",target);
            }
            if(ImGui::IsItemHovered())ImGui::SetTooltip("Rebirth has two vignette fields. Remake's slider drives the standard one, "
                "FF7RebirthFix the lens one. Both covers whichever the game draws.");
            if(vignette_std_seen.load()>=0)ImGui::TextDisabled("Last observed standard vignette: %.2f",vignette_std_seen.load());
        }
        if(c->seen.load()>=0)ImGui::TextDisabled("Last observed setting: %.2f | written %u times%s",c->seen.load(),c->applied.load(),
            c->implausible.load()?" | a value looked wrong at an offset":"");
        ImGui::PopID();
    }
    ImGui::TextWrapped("100 = native scalar 1.0, not a relative scene multiplier. Highlight gain adjusts the bright grading range, not individual lamps.");
    ensure();
    ImGui::TextDisabled("Native post-process hook: %s | callbacks %u | skipped %u",state.load()==1?"installed":state.load()==-1?"unavailable (retrying)":"inactive",hits.load(),rejected.load());
    if(site_matches.load())ImGui::TextDisabled("Signature matches: %u%s | hooked at exe+0x%llX",site_matches.load(),site_matches.load()>1?" (several: the first is hooked)":"",
        static_cast<unsigned long long>(site_rva.load()));
    ImGui::TextDisabled("Offsets: bloom 0x%zX%s | highlight 0x%zX | vignette 0x%zX",bloom_offset.load(),
        calibration.load()==2?" (moved by the bloom-size check)":calibration.load()==1?" (checked)":"",highlight_offset.load(),vignette_offset.load());
    if(rebirth)ImGui::TextDisabled("Standard vignette offset: 0x%zX",vignette_std_offset.load());
    if(state.load()==1&&hits.load()==0)ImGui::TextWrapped("The hook is installed but has not been called yet. Load into the game world, or check that no other mod hooks the same place.");
    if(ImGui::Button("Write post-process values to the log"))dump_request=true;
    if(ImGui::IsItemHovered())ImGui::SetTooltip("Writes the floats around each offset to the add-on's log on the next callback, for finding the right offsets.");
    ImGui::TextDisabled("If another mod hooks these settings, disable its vignette override and restart.");
}
inline void shutdown(){hook.reset();state=0;}
}
