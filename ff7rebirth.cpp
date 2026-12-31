// Camera motion blur for Final Fantasy VII Rebirth (Unreal Engine 4, Direct3D 12),
// as a ReShade add-on, with the settings of the FF7 Remake add-on.
//
// The game has Unreal's motion blur and it blurs objects only: its first pass,
// the velocity flatten compute shader (VelocityFlattenMain), mixes the camera's
// own motion away for everything that has no velocity of its own.
//
// v1.3 retains the successful v1.2 interception and pipeline cache.
// Native CB0 is copied on the GPU, and settings are copied from an immutable
// upload table. The original b0 binding is restored after the custom dispatch.
// The game's own Motion Blur option has to stay on.

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#define ImTextureID ImU64
#include <imgui.h>
#include <reshade.hpp>

#include <quality_blur.h>
#include <quality_high.h>
#include <ca_lens_0_0.h>
#include <ca_lens_0_0_high.h>
#include <ca_lens_0_1.h>
#include <ca_lens_0_1_high.h>
#include <ca_lens_0_2.h>
#include <ca_lens_0_2_high.h>
#include <ca_lens_0_3.h>
#include <ca_lens_0_3_high.h>
#include <ca_lens_0_4.h>
#include <ca_lens_0_4_high.h>
#include <ca_lens_1_0.h>
#include <ca_lens_1_0_high.h>
#include <ca_lens_1_1.h>
#include <ca_lens_1_1_high.h>
#include <ca_lens_1_2.h>
#include <ca_lens_1_2_high.h>
#include <ca_lens_1_3.h>
#include <ca_lens_1_3_high.h>
#include <ca_lens_1_4.h>
#include <ca_lens_1_4_high.h>
#include <ca_lens_2_0.h>
#include <ca_lens_2_0_high.h>
#include <ca_lens_2_1.h>
#include <ca_lens_2_1_high.h>
#include <ca_lens_2_2.h>
#include <ca_lens_2_2_high.h>
#include <ca_lens_2_3.h>
#include <ca_lens_2_3_high.h>
#include <ca_lens_2_4.h>
#include <ca_lens_2_4_high.h>
#include <ca_lens_3_0.h>
#include <ca_lens_3_0_high.h>
#include <ca_lens_3_1.h>
#include <ca_lens_3_1_high.h>
#include <ca_lens_3_2.h>
#include <ca_lens_3_2_high.h>
#include <ca_lens_3_3.h>
#include <ca_lens_3_3_high.h>
#include <ca_lens_3_4.h>
#include <ca_lens_3_4_high.h>
#include <ca_lens_4_0.h>
#include <ca_lens_4_0_high.h>
#include <ca_lens_4_1.h>
#include <ca_lens_4_1_high.h>
#include <ca_lens_4_2.h>
#include <ca_lens_4_2_high.h>
#include <ca_lens_4_3.h>
#include <ca_lens_4_3_high.h>
#include <ca_lens_4_4.h>
#include <ca_lens_4_4_high.h>
#include <quality_forced.h>
#include <flatten.h> // generated from shaders/flatten.hlsl by dxc: flatten_cs (DXIL)

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <mutex>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

using namespace reshade::api;

extern "C" __declspec(dllexport) const char *NAME = "Camera Motion Blur (FF7 Rebirth) v2.2";
extern "C" __declspec(dllexport) const char *DESCRIPTION =
    "Adds the camera's motion to the game's motion blur, and keeps near things sharp.";

static const char *SECTION = "CameraBlur";

//----------------------------------------------------------------------------
// Settings: the same keys and ranges as the FF7 Remake add-on

struct settings
{
    std::atomic<bool> enabled{true};
    std::atomic<float> strength{1.0f}; // 0..1, share of the top setting
    std::atomic<float> scale{0.7f};    // 0..1, share of the top setting; multiplies the strength
    std::atomic<int> limit{2};         // longest blur: 1, 2 or 3 % of the screen height
    std::atomic<int> near_m{0};        // things nearer than this many metres are kept sharp
    std::atomic<bool> debug{false};    // blur sideways as long as allowed, except what is kept sharp
};
static settings g_settings;
static std::atomic<int> g_sample_quality{0};
static std::atomic<int> g_ca{0};
static std::atomic<int> g_lens{100};
static std::atomic<bool> g_own_requested{true};
static std::atomic<bool> g_own_startup{true};
static std::atomic<unsigned> g_quality_pipelines{0};
static std::atomic<unsigned> g_quality_binds{0};
static std::unordered_set<uint64_t> g_quality_confirmed, g_quality_seen_bound;
#define FF7_NATIVE_REBIRTH
#include "native_look.h"

static void load_settings()
{
    native_look::load();
    int ca=0;
    reshade::get_config_value(nullptr,SECTION,"ChromaticAberration",ca);
    ca=std::clamp(ca,0,100); g_ca=((ca+12)/25)*25;int lens=100;reshade::get_config_value(nullptr,SECTION,"PeripheralDefocus",lens);if(lens==1)lens=100; // Preserve the legacy boolean "on" value as full strength.
    lens=std::clamp(lens,0,100);g_lens=((lens+12)/25)*25; // Persisted values snap to the five compiled shader strengths.
    int quality=0;
    reshade::get_config_value(nullptr, SECTION, "MotionBlurQuality", quality);
    g_sample_quality=std::clamp(quality,0,1);
    int own = 1;
    reshade::get_config_value(nullptr, SECTION, "OwnBlur", own);
    g_own_requested = own != 0;
    int enabled = 1, strength = 100, scale = 70, limit = 2, near_m = 0, debug = 0;
    reshade::get_config_value(nullptr, SECTION, "Enabled", enabled);
    reshade::get_config_value(nullptr, SECTION, "BlurAmount", strength);
    reshade::get_config_value(nullptr, SECTION, "BlurScale", scale);
    reshade::get_config_value(nullptr, SECTION, "BlurLength", limit);
    reshade::get_config_value(nullptr, SECTION, "KeepNearSharp", near_m);
    reshade::get_config_value(nullptr, SECTION, "Debug", debug);
    // OwnBlur selects the custom quality filter at device startup.
    g_settings.enabled = enabled != 0;
    g_settings.strength = float(std::clamp(strength, 0, 100)) / 100.0f;
    g_settings.scale = float(std::clamp(scale, 10, 100)) / 100.0f;
    g_settings.limit = std::clamp(limit, 1, 3);
    g_settings.near_m = std::clamp(near_m, 0, 10);
    g_settings.debug = debug != 0;
}

//----------------------------------------------------------------------------
// Log, next to the add-on. Small on purpose.

static FILE *g_log = nullptr;
static std::mutex g_log_mutex;
static int g_log_lines = 0;

static void mb_log(const char *fmt, ...)
{
    std::lock_guard<std::mutex> lock(g_log_mutex);
    if (!g_log || g_log_lines >= 300)
        return;
    ++g_log_lines;
    char text[512];
    va_list args;
    va_start(args, fmt);
    vsnprintf(text, sizeof(text), fmt, args);
    va_end(args);
    fprintf(g_log, "%s\n", text);
    fflush(g_log);
}

static void open_log(HMODULE module)
{
    wchar_t path[MAX_PATH];
    const DWORD n = GetModuleFileNameW(module, path, MAX_PATH);
    if (n == 0 || n >= MAX_PATH)
        return;
    std::wstring p(path, n);
    const size_t dot = p.find_last_of(L'.');
    if (dot != std::wstring::npos)
        p.resize(dot);
    p += L".log";
    g_log = _wfopen(p.c_str(), L"w");
}

//----------------------------------------------------------------------------
// State

static std::recursive_mutex g_mutex; // everything below

struct cbv_param
{
    uint32_t param;
    uint32_t reg;
    uint32_t space;
};
struct table_range_info
{
    uint32_t param, binding, reg, space, count;
    descriptor_type type;
};
struct layout_info
{
    std::vector<cbv_param> root_cbvs;
    std::vector<table_range_info> table_ranges;
};
// Root CBVs and descriptor-table ranges for each root signature.
static std::unordered_map<uint64_t, layout_info> g_layouts;
struct table_binding_info { uint32_t param; descriptor_table table; };
struct descriptor_write_info { descriptor_table table; uint32_t binding; buffer_range range; };
static std::unordered_map<command_list *, std::vector<table_binding_info>> g_bound_tables;
static std::vector<descriptor_write_info> g_recent_cbv_writes;
static unsigned g_descriptor_logs = 0;

struct flatten_info
{
    pipeline_layout layout = {};
    pipeline ours = {}; // made on the first dispatch
    bool failed = false;
};
// The game's velocity flatten pipelines, by handle.
static std::unordered_map<uint64_t, flatten_info> g_flatten;
static thread_local bool g_internal = false;
struct internal_scope { internal_scope() { g_internal = true; } ~internal_scope() { g_internal = false; } };
static std::unordered_map<uint64_t, pipeline> g_cache;
static std::unordered_map<uint64_t, pipeline> g_quality_clones, g_high_clones;
static std::unordered_map<uint64_t, pipeline> g_ca_lens_clones[5][5], g_high_ca_lens_clones[5][5];
static std::unordered_map<uint64_t, pipeline> g_forced_clones;
static std::unordered_map<uint64_t, uint32_t> g_pipeline_crc;
static std::atomic<bool> g_rendergraph_capture{false};
static std::atomic<unsigned> g_rendergraph_logs{0};
static constexpr unsigned MAX_RENDERGRAPH_LOGS = 24000;
static std::atomic<bool> g_force_pixel{false};
static std::atomic<unsigned> g_forced_binds{0};
static std::unordered_set<uint32_t> g_quality_variants;
static std::vector<pipeline> g_quality_retired;


static const uint32_t MAX_PARAMS = 16;
struct cmd_state
{
    uint64_t compute = 0; // the compute pipeline last bound
    uint64_t graphics = 0;
    std::vector<uint64_t> render_targets;
    uint64_t depth_target = 0;
    uint64_t last_draw_pipeline = ~uint64_t(0);
    uint64_t last_draw_targets = ~uint64_t(0);
    uint64_t last_dispatch_pipeline = ~uint64_t(0);
    bool has[MAX_PARAMS] = {};
    buffer_range cbv[MAX_PARAMS] = {}; // the last root constant buffer set at each parameter
};
static std::unordered_map<command_list *, cmd_state> g_cmds;



static constexpr uint32_t GAME_CB0_BYTES = 432;
static constexpr uint32_t OUR_CB0_BYTES = 512;
// All possible slider combinations, immutable after upload. No CPU/GPU races
// when a slider is moved while old dispatches are still in flight.
static constexpr uint32_t SETTINGS_COUNT = 101u * 91u * 3u * 11u * 2u;
static constexpr uint64_t SETTINGS_BYTES = uint64_t(SETTINGS_COUNT) * 16u * 2u;
static resource g_settings_upload{};
static std::unordered_map<command_list *, resource> g_work_buffers;
static std::vector<resource> g_retired_buffers; // release only at device teardown
static device *g_owner = nullptr;
static uint32_t setting_index(int strength, int scale, int limit, int near_m, bool debug)
{
    return ((((uint32_t(strength) * 91u + uint32_t(scale - 10)) * 3u + uint32_t(limit - 1)) * 11u + uint32_t(near_m)) * 2u + uint32_t(debug));
}
static bool ensure_settings_upload(device *dev)
{
    if (g_owner && g_owner != dev) return false;
    g_owner = dev;
    if (g_settings_upload.handle) return true;
    const resource_desc desc(SETTINGS_BYTES, memory_heap::upload, resource_usage::copy_source);
    if (!dev->create_resource(desc, nullptr, resource_usage::cpu_access, &g_settings_upload)) return false;
    void *data = nullptr;
    if (!dev->map_buffer_region(g_settings_upload, 0, SETTINGS_BYTES, map_access::write_only, &data) || !data)
    {
        dev->destroy_resource(g_settings_upload); g_settings_upload = {}; return false;
    }
    auto *f = static_cast<float *>(data);
    for (int strength = 0; strength <= 100; ++strength)
    for (int scale = 10; scale <= 100; ++scale)
    for (int limit = 1; limit <= 3; ++limit)
    for (int near_m = 0; near_m <= 10; ++near_m)
    for (int debug = 0; debug <= 1; ++debug)
    {
        float *v = f + 4u * setting_index(strength, scale, limit, near_m, debug != 0);
        v[0] = 3.75f * float(strength) * float(scale) / 10000.0f;
        v[1] = float(limit) / 100.0f;
        v[2] = float(near_m) * 100.0f;
        v[3] = float(debug);
        float *q = v + 4u * SETTINGS_COUNT;
        // Negative sign marks quality mode, including zero via an offset of 1.
        q[0] = -1.0f - 0.75f * float(strength) * float(scale) / 10000.0f;
        q[1] = v[1]; q[2] = v[2]; q[3] = v[3];
    }
    dev->unmap_buffer_region(g_settings_upload);
    mb_log("immutable settings upload created (%llu bytes)", static_cast<unsigned long long>(SETTINGS_BYTES));
    return true;
}
static resource get_work_buffer(device *dev, command_list *cmd)
{
    const auto it = g_work_buffers.find(cmd);
    if (it != g_work_buffers.end()) return it->second;
    resource r{};
    const resource_desc desc(OUR_CB0_BYTES, memory_heap::default_, resource_usage::copy_dest | resource_usage::constant_buffer);
    if (!dev->create_resource(desc, nullptr, resource_usage::copy_dest, &r)) return {};
    g_work_buffers.emplace(cmd, r);
    return r;
}

struct statistics
{
    unsigned flatten_dispatches = 0, replaced = 0, left_to_game = 0;
};
static statistics g_stats;
static unsigned g_frame = 0;
static unsigned g_reasons_logged = 0;

// Says why the game's own pass was left to run, the first few times.
static bool give_back(const char *reason)
{
    ++g_stats.left_to_game;
    if (g_reasons_logged < 8)
    {
        ++g_reasons_logged;
        mb_log("the game's own flatten pass runs: %s", reason);
    }
    return false;
}

//----------------------------------------------------------------------------
// Finding the flatten pass

// The 128-bit hash of VelocityFlattenMain's bytecode, as in the container header.
static const unsigned char FLATTEN_HASH[16] = {0xb1, 0x13, 0xd9, 0xb2, 0x18, 0x60, 0xca, 0xba,
                                               0xbc, 0x08, 0x5a, 0xa1, 0xe3, 0x86, 0x7e, 0x36};

static bool is_flatten_shader(const void *code, size_t size, bool *by_hash)
{
    const unsigned char *c = static_cast<const unsigned char *>(code);
    if (size < 32 || memcmp(c, "DXBC", 4) != 0)
        return false;
    if (memcmp(c + 4, FLATTEN_HASH, 16) == 0)
    {
        *by_hash = true;
        return true;
    }
    static const char name[] = "VelocityFlattenMain";
    *by_hash = false;
    return std::search(c, c + size, name, name + sizeof(name) - 1) != c + size;
}

static void on_init_pipeline_layout(device *dev, uint32_t count, const pipeline_layout_param *params,
                                    pipeline_layout layout)
{
    if (dev->get_api() != device_api::d3d12)
        return;
    layout_info info;
    for (uint32_t i = 0; i < count; ++i)
    {
        const auto type = params[i].type;
        if (type == pipeline_layout_param_type::push_descriptors &&
            params[i].push_descriptors.type == descriptor_type::constant_buffer)
            info.root_cbvs.push_back({i, params[i].push_descriptors.dx_register_index, params[i].push_descriptors.dx_register_space});
        else if (type == pipeline_layout_param_type::descriptor_table ||
                 type == pipeline_layout_param_type::descriptor_table_with_flags ||
                 type == pipeline_layout_param_type::push_descriptors_with_ranges ||
                 type == pipeline_layout_param_type::push_descriptors_with_ranges_and_flags)
        {
            const bool with_flags = type == pipeline_layout_param_type::descriptor_table_with_flags ||
                                    type == pipeline_layout_param_type::push_descriptors_with_ranges_and_flags;
            const uint32_t n = with_flags ? params[i].descriptor_table_with_flags.count : params[i].descriptor_table.count;
            for (uint32_t r = 0; r < n; ++r)
            {
                const descriptor_range &range = with_flags ? static_cast<const descriptor_range &>(params[i].descriptor_table_with_flags.ranges[r]) : params[i].descriptor_table.ranges[r];
                if (type == pipeline_layout_param_type::push_descriptors_with_ranges ||
                    type == pipeline_layout_param_type::push_descriptors_with_ranges_and_flags)
                {
                    if (range.type == descriptor_type::constant_buffer)
                        info.root_cbvs.push_back({i, range.dx_register_index, range.dx_register_space});
                }
                else
                    info.table_ranges.push_back({i, range.binding, range.dx_register_index, range.dx_register_space, range.count, range.type});
            }
        }
    }
    std::lock_guard<std::recursive_mutex> lock(g_mutex);
    g_layouts[layout.handle] = std::move(info);
}

// ReShade shader dump names normally use IEEE CRC32 over the entire blob.
static uint32_t shader_crc(const void *code, size_t size)
{
    static const auto table = [] { std::vector<uint32_t> t(256); for (uint32_t i=0;i<256;++i) { uint32_t c=i; for(int j=0;j<8;++j) c=(c>>1)^((c&1)?0xedb88320u:0u); t[i]=c; } return t; }();
    uint32_t c=0xffffffffu; const auto *p=static_cast<const unsigned char *>(code);
    for(size_t i=0;i<size;++i) c=(c>>8)^table[(c^p[i])&255];
    return c^0xffffffffu;
}
static bool has_shader_text(const void *code, size_t size, const char *name)
{
    const auto *p=static_cast<const unsigned char *>(code);
    return p && std::search(p,p+size,name,name+strlen(name))!=p+size;
}
static void on_init_pipeline(device *dev, pipeline_layout layout, uint32_t count, const pipeline_subobject *subobjects,
                             pipeline pipe)
{
    if (g_internal || dev->get_api() != device_api::d3d12 || pipe.handle == 0)
        return;
    for (uint32_t i = 0; i < count; ++i)
    {
        if (subobjects[i].type == pipeline_subobject_type::pixel_shader && subobjects[i].count && subobjects[i].data)
        {
            const auto &ps=*static_cast<const shader_desc *>(subobjects[i].data);
            if (ps.code && ps.code_size) { std::lock_guard<std::recursive_mutex> lock(g_mutex); g_pipeline_crc[pipe.handle] = shader_crc(ps.code, ps.code_size); }
            if (g_own_startup && ps.code && ps.code_size == 11888 && layout.handle)
            {
                const uint32_t crc = shader_crc(ps.code, ps.code_size);
                if (crc == 0xFB598D89u || crc == 0xD144E9E1u)
                {
                    std::lock_guard<std::recursive_mutex> lock(g_mutex);
                    if (!g_quality_clones.count(pipe.handle))
                    {
                        std::vector<pipeline_subobject> clone(subobjects, subobjects + count);
                        shader_desc replacement = ps;
                        replacement.code = quality_ps;
                        replacement.code_size = sizeof(quality_ps);
                        clone[i].data = &replacement;
                        pipeline out{};
                        internal_scope guard;
                        if (dev->create_pipeline(layout, count, clone.data(), &out) && out.handle)
                        {
                            g_quality_clones.emplace(pipe.handle, out);
                            replacement.code=quality_high_ps;
                            replacement.code_size=sizeof(quality_high_ps);
                            pipeline high{};
                            if(dev->create_pipeline(layout,count,clone.data(),&high)&&high.handle)g_high_clones.emplace(pipe.handle,high);
                                                        // Independent CA and peripheral-defocus levels; each combination is a cached PSO.
                            {
                                const void *variants8[5][5] = {
                                    {ca_lens_0_0_ps, ca_lens_0_1_ps, ca_lens_0_2_ps, ca_lens_0_3_ps, ca_lens_0_4_ps},
                                    {ca_lens_1_0_ps, ca_lens_1_1_ps, ca_lens_1_2_ps, ca_lens_1_3_ps, ca_lens_1_4_ps},
                                    {ca_lens_2_0_ps, ca_lens_2_1_ps, ca_lens_2_2_ps, ca_lens_2_3_ps, ca_lens_2_4_ps},
                                    {ca_lens_3_0_ps, ca_lens_3_1_ps, ca_lens_3_2_ps, ca_lens_3_3_ps, ca_lens_3_4_ps},
                                    {ca_lens_4_0_ps, ca_lens_4_1_ps, ca_lens_4_2_ps, ca_lens_4_3_ps, ca_lens_4_4_ps}
                                };
                                const size_t sizes8[5][5] = {
                                    {sizeof(ca_lens_0_0_ps), sizeof(ca_lens_0_1_ps), sizeof(ca_lens_0_2_ps), sizeof(ca_lens_0_3_ps), sizeof(ca_lens_0_4_ps)},
                                    {sizeof(ca_lens_1_0_ps), sizeof(ca_lens_1_1_ps), sizeof(ca_lens_1_2_ps), sizeof(ca_lens_1_3_ps), sizeof(ca_lens_1_4_ps)},
                                    {sizeof(ca_lens_2_0_ps), sizeof(ca_lens_2_1_ps), sizeof(ca_lens_2_2_ps), sizeof(ca_lens_2_3_ps), sizeof(ca_lens_2_4_ps)},
                                    {sizeof(ca_lens_3_0_ps), sizeof(ca_lens_3_1_ps), sizeof(ca_lens_3_2_ps), sizeof(ca_lens_3_3_ps), sizeof(ca_lens_3_4_ps)},
                                    {sizeof(ca_lens_4_0_ps), sizeof(ca_lens_4_1_ps), sizeof(ca_lens_4_2_ps), sizeof(ca_lens_4_3_ps), sizeof(ca_lens_4_4_ps)}
                                };
                                const void *variants16[5][5] = {
                                    {ca_lens_0_0_high_ps, ca_lens_0_1_high_ps, ca_lens_0_2_high_ps, ca_lens_0_3_high_ps, ca_lens_0_4_high_ps},
                                    {ca_lens_1_0_high_ps, ca_lens_1_1_high_ps, ca_lens_1_2_high_ps, ca_lens_1_3_high_ps, ca_lens_1_4_high_ps},
                                    {ca_lens_2_0_high_ps, ca_lens_2_1_high_ps, ca_lens_2_2_high_ps, ca_lens_2_3_high_ps, ca_lens_2_4_high_ps},
                                    {ca_lens_3_0_high_ps, ca_lens_3_1_high_ps, ca_lens_3_2_high_ps, ca_lens_3_3_high_ps, ca_lens_3_4_high_ps},
                                    {ca_lens_4_0_high_ps, ca_lens_4_1_high_ps, ca_lens_4_2_high_ps, ca_lens_4_3_high_ps, ca_lens_4_4_high_ps}
                                };
                                const size_t sizes16[5][5] = {
                                    {sizeof(ca_lens_0_0_high_ps), sizeof(ca_lens_0_1_high_ps), sizeof(ca_lens_0_2_high_ps), sizeof(ca_lens_0_3_high_ps), sizeof(ca_lens_0_4_high_ps)},
                                    {sizeof(ca_lens_1_0_high_ps), sizeof(ca_lens_1_1_high_ps), sizeof(ca_lens_1_2_high_ps), sizeof(ca_lens_1_3_high_ps), sizeof(ca_lens_1_4_high_ps)},
                                    {sizeof(ca_lens_2_0_high_ps), sizeof(ca_lens_2_1_high_ps), sizeof(ca_lens_2_2_high_ps), sizeof(ca_lens_2_3_high_ps), sizeof(ca_lens_2_4_high_ps)},
                                    {sizeof(ca_lens_3_0_high_ps), sizeof(ca_lens_3_1_high_ps), sizeof(ca_lens_3_2_high_ps), sizeof(ca_lens_3_3_high_ps), sizeof(ca_lens_3_4_high_ps)},
                                    {sizeof(ca_lens_4_0_high_ps), sizeof(ca_lens_4_1_high_ps), sizeof(ca_lens_4_2_high_ps), sizeof(ca_lens_4_3_high_ps), sizeof(ca_lens_4_4_high_ps)}
                                };
                                for (int ca = 0; ca < 5; ++ca) for (int lens = 0; lens < 5; ++lens) {
                                    replacement.code = variants8[ca][lens]; replacement.code_size = sizes8[ca][lens];
                                    pipeline p8{}; if (dev->create_pipeline(layout,count,clone.data(),&p8)&&p8.handle) g_ca_lens_clones[ca][lens].emplace(pipe.handle,p8);
                                    replacement.code = variants16[ca][lens]; replacement.code_size = sizes16[ca][lens];
                                    pipeline p16{}; if (dev->create_pipeline(layout,count,clone.data(),&p16)&&p16.handle) g_high_ca_lens_clones[ca][lens].emplace(pipe.handle,p16);
                                }
                            }

                            replacement.code = quality_forced_ps;
                            replacement.code_size = sizeof(quality_forced_ps);
                            pipeline forced{};
                            if (dev->create_pipeline(layout, count, clone.data(), &forced) && forced.handle) {
                                g_forced_clones.emplace(pipe.handle, forced);
                                mb_log("VELOCITY VIEW: diagnostic clone ready for ps_%08X", unsigned(crc));
                            } else mb_log("VELOCITY VIEW: diagnostic clone failed for ps_%08X", unsigned(crc));

                            g_quality_variants.insert(crc);
                            mb_log("QUALITY FILTER: cloned ps_%08X original %p replacement %p", unsigned(crc), reinterpret_cast<void *>(pipe.handle), reinterpret_cast<void *>(out.handle));
                            if (g_quality_variants.size() == 2) g_quality_pipelines = unsigned(g_quality_clones.size());
                        }
                        else mb_log("QUALITY FILTER: clone FAILED for ps_%08X (native fallback)", unsigned(crc));
                    }
                }
            }
            if (ps.code && ps.code_size==sizeof(quality_ps) && memcmp(ps.code,quality_ps,sizeof(quality_ps))==0)
            { std::lock_guard<std::recursive_mutex> lock(g_mutex); g_quality_confirmed.insert(pipe.handle); mb_log("QUALITY FILTER: initialized replacement PSO %p",reinterpret_cast<void *>(pipe.handle)); }
        }
        if (subobjects[i].type != pipeline_subobject_type::compute_shader || subobjects[i].count == 0)
            continue;
        const shader_desc *desc = static_cast<const shader_desc *>(subobjects[i].data);
        if (!desc || !desc->code || desc->code_size == 0)
            continue;
        { std::lock_guard<std::recursive_mutex> lock(g_mutex); g_pipeline_crc[pipe.handle] = shader_crc(desc->code, desc->code_size); }
        bool by_hash = false;
        if (!is_flatten_shader(desc->code, desc->code_size, &by_hash))
            continue;
        {
            std::lock_guard<std::recursive_mutex> lock(g_mutex);
            if (g_flatten.find(pipe.handle) != g_flatten.end()) continue;
            flatten_info fi;
            fi.layout = layout;
            g_flatten[pipe.handle] = fi;
            const auto it = g_layouts.find(layout.handle);
            const size_t roots = it != g_layouts.end() ? it->second.root_cbvs.size() : 0;
            const size_t ranges = it != g_layouts.end() ? it->second.table_ranges.size() : 0;
            mb_log("velocity flatten compute shader %p, %zu bytes (%s), root signature %p: %zu root CBVs, %zu table ranges",
                   reinterpret_cast<void *>(pipe.handle), desc->code_size, by_hash ? "by hash" : "by its name",
                   reinterpret_cast<void *>(layout.handle), roots, ranges);
            if (it != g_layouts.end())
            {
                for (const cbv_param &c : it->second.root_cbvs)
                    mb_log("  root parameter %u: CBV b%u space %u", c.param, c.reg, c.space);
                for (const table_range_info &r : it->second.table_ranges)
                    mb_log("  table parameter %u: type %u, table offset %u, register %u space %u, count %u",
                           r.param, unsigned(r.type), r.binding, r.reg, r.space, r.count);
            }
        }
    }
}

static void on_destroy_pipeline(device *, pipeline pipe)
{
    if (g_internal) return;
    std::lock_guard<std::recursive_mutex> lock(g_mutex);
    g_pipeline_crc.erase(pipe.handle);
    g_quality_confirmed.erase(pipe.handle); g_quality_seen_bound.erase(pipe.handle);
    auto fc = g_forced_clones.find(pipe.handle);
    if (fc != g_forced_clones.end()) { g_quality_retired.push_back(fc->second); g_forced_clones.erase(fc); }
    for (int ca=0; ca<5; ++ca) for (int lens=0; lens<5; ++lens) { for (auto *m : {&g_ca_lens_clones[ca][lens], &g_high_ca_lens_clones[ca][lens]}) { auto it=m->find(pipe.handle); if(it!=m->end()){g_quality_retired.push_back(it->second);m->erase(it);} } }
    auto hc = g_high_clones.find(pipe.handle);
    if(hc != g_high_clones.end()){g_quality_retired.push_back(hc->second);g_high_clones.erase(hc);}
    auto qc = g_quality_clones.find(pipe.handle);
    if (qc != g_quality_clones.end()) { g_quality_retired.push_back(qc->second); g_quality_clones.erase(qc); }
    const auto it = g_flatten.find(pipe.handle);
    if (it == g_flatten.end())
        return;
    // Ours may still be in a command list on the GPU: it is freed with the device.
    // Replacement is owned by the layout cache, not by the game PSO.
    g_flatten.erase(it);
}

//----------------------------------------------------------------------------
// What the game does to the compute stage of each command list

static void on_bind_pipeline(command_list *cmd, pipeline_stage stages, pipeline pipe)
{
    if (g_internal) return;
    if ((static_cast<uint32_t>(stages) & static_cast<uint32_t>(pipeline_stage::pixel_shader)) != 0) {
        std::lock_guard<std::recursive_mutex> lock(g_mutex);
        g_cmds[cmd].graphics = pipe.handle;
        auto qc = g_quality_clones.find(pipe.handle);
        if (g_own_startup && g_quality_pipelines.load() && qc != g_quality_clones.end())
        {
            internal_scope guard;
            auto fc = g_forced_clones.find(pipe.handle);
            const bool force = g_force_pixel.load() && g_settings.enabled.load() && fc != g_forced_clones.end();
            auto hc=g_high_clones.find(pipe.handle);
            pipeline chosen=g_sample_quality.load() && hc!=g_high_clones.end()?hc->second:qc->second;
            { const int ca=std::clamp((g_ca.load()+12)/25,0,4); const int lens=std::clamp((g_lens.load()+12)/25,0,4); const bool hi=g_sample_quality.load()!=0;
                auto &m=hi?g_high_ca_lens_clones[ca][lens]:g_ca_lens_clones[ca][lens];
                auto it=m.find(pipe.handle); if(it!=m.end()) chosen=it->second;
            }
            cmd->bind_pipeline(pipeline_stage::all_graphics,force?fc->second:chosen);
            if (force && ++g_forced_binds == 1) mb_log("VELOCITY VIEW: first diagnostic filter rebind");
            ++g_quality_binds;
            if (g_quality_seen_bound.insert(pipe.handle).second)
                mb_log("QUALITY FILTER: cloned PSO rebound for original %p", reinterpret_cast<void *>(pipe.handle));
        }
    }
    if ((static_cast<uint32_t>(stages) & static_cast<uint32_t>(pipeline_stage::pixel_shader)) != 0)
    { std::lock_guard<std::recursive_mutex> lock(g_mutex); if (g_quality_confirmed.count(pipe.handle)) { ++g_quality_binds; if(g_quality_seen_bound.insert(pipe.handle).second) mb_log("QUALITY FILTER: replacement PSO bound %p",reinterpret_cast<void *>(pipe.handle)); } }
    if ((static_cast<uint32_t>(stages) & static_cast<uint32_t>(pipeline_stage::compute_shader)) == 0)
        return;
    std::lock_guard<std::recursive_mutex> lock(g_mutex);
    g_cmds[cmd].compute = pipe.handle;
}

static void on_bind_render_targets_and_depth_stencil(command_list *cmd, uint32_t count, const resource_view *rtvs, resource_view dsv)
{
    if (g_internal) return;
    std::lock_guard<std::recursive_mutex> lock(g_mutex);
    cmd_state &st = g_cmds[cmd];
    st.render_targets.clear();
    for (uint32_t i = 0; i < count && rtvs; ++i) {
        const resource target = cmd->get_device()->get_resource_from_view(rtvs[i]);
        st.render_targets.push_back(target.handle);
    }
    const resource depth = dsv.handle ? cmd->get_device()->get_resource_from_view(dsv) : resource{};
    st.depth_target = depth.handle;
}

static uint64_t render_target_signature(const cmd_state &st)
{
    uint64_t h = 1469598103934665603ull;
    for (uint64_t v : st.render_targets) { h ^= v; h *= 1099511628211ull; }
    h ^= st.depth_target; h *= 1099511628211ull;
    return h;
}

static void log_rendergraph_draw(command_list *cmd, const char *kind, uint32_t a, uint32_t b)
{
    if (!g_rendergraph_capture.load() || g_rendergraph_logs.load() >= MAX_RENDERGRAPH_LOGS) return;
    std::lock_guard<std::recursive_mutex> lock(g_mutex);
    cmd_state &st = g_cmds[cmd];
    const uint64_t target_sig = render_target_signature(st);
    if (st.graphics == st.last_draw_pipeline && target_sig == st.last_draw_targets) return;
    st.last_draw_pipeline = st.graphics;
    st.last_draw_targets = target_sig;
    const auto it = g_pipeline_crc.find(st.graphics);
    const uint32_t crc = it == g_pipeline_crc.end() ? 0u : it->second;
    char targets[256] = {};
    size_t used = 0;
    for (size_t i = 0; i < st.render_targets.size() && used < sizeof(targets); ++i) {
        const int n = snprintf(targets + used, sizeof(targets) - used, "%s%llX", i ? "," : "", static_cast<unsigned long long>(st.render_targets[i]));
        if (n <= 0) break;
        used += static_cast<size_t>(n) < sizeof(targets) - used ? static_cast<size_t>(n) : sizeof(targets) - used;
    }
    mb_log("RG DRAW frame=%u cmd=%p kind=%s args=%u,%u pso=%llX ps_crc=%08X rt=[%s] ds=%llX",
           g_frame, reinterpret_cast<void *>(cmd), kind, a, b, static_cast<unsigned long long>(st.graphics), crc,
           targets, static_cast<unsigned long long>(st.depth_target));
    ++g_rendergraph_logs;
}

static bool on_draw(command_list *cmd, uint32_t vertex_count, uint32_t instance_count, uint32_t, uint32_t)
{
    log_rendergraph_draw(cmd, "draw", vertex_count, instance_count);
    return false;
}
static bool on_draw_indexed(command_list *cmd, uint32_t index_count, uint32_t instance_count, uint32_t, int32_t, uint32_t)
{
    log_rendergraph_draw(cmd, "draw_indexed", index_count, instance_count);
    return false;
}

static void on_push_descriptors(command_list *cmd, shader_stage stages, pipeline_layout, uint32_t param,
                                const descriptor_table_update &update)
{
    if (update.type != descriptor_type::constant_buffer || update.count == 0 || !update.descriptors ||
        param >= MAX_PARAMS)
        return;
    if (g_internal) return;
    if ((static_cast<uint32_t>(stages) & static_cast<uint32_t>(shader_stage::compute)) == 0)
        return;
    const buffer_range range = static_cast<const buffer_range *>(update.descriptors)[0];
    std::lock_guard<std::recursive_mutex> lock(g_mutex);
    cmd_state &st = g_cmds[cmd];
    st.cbv[param] = range;
    st.has[param] = true;
}

// Track descriptor-table bindings and CBV descriptor writes. These callbacks are
// diagnostic only in this build: the game's descriptor tables are never modified.
static void on_bind_descriptor_tables(command_list *cmd, shader_stage stages, pipeline_layout layout,
                                      uint32_t first, uint32_t count, const descriptor_table *tables,
                                      uint32_t, const uint32_t *)
{
    if (g_internal) return;
    if ((static_cast<uint32_t>(stages) & static_cast<uint32_t>(shader_stage::compute)) == 0 || !tables)
        return;
    std::lock_guard<std::recursive_mutex> lock(g_mutex);
    auto &bound = g_bound_tables[cmd];
    for (uint32_t i = 0; i < count; ++i)
    {
        const uint32_t param = first + i;
        auto it = std::find_if(bound.begin(), bound.end(), [param](const table_binding_info &v) { return v.param == param; });
        if (it == bound.end()) bound.push_back({param, tables[i]}); else it->table = tables[i];
    }
    (void)layout; // Actual layout/range correlation is performed at the flatten dispatch.
}

static bool on_update_descriptor_tables(device *dev, uint32_t count, const descriptor_table_update *updates)
{
    if (!dev || dev->get_api() != device_api::d3d12 || !updates)
        return false;
    std::lock_guard<std::recursive_mutex> lock(g_mutex);
    for (uint32_t i = 0; i < count; ++i)
    {
        const auto &u = updates[i];
        if (u.type != descriptor_type::constant_buffer || !u.descriptors)
            continue;
        const auto *ranges = static_cast<const buffer_range *>(u.descriptors);
        for (uint32_t j = 0; j < u.count; ++j)
        {
            g_recent_cbv_writes.push_back({u.table, u.binding + j, ranges[j]});
            if (g_recent_cbv_writes.size() > 4096) g_recent_cbv_writes.erase(g_recent_cbv_writes.begin(), g_recent_cbv_writes.begin() + 1024);
            if (g_descriptor_logs < 80)
            {
                ++g_descriptor_logs;
                mb_log("descriptor CBV write: table %p offset %u -> buffer %p, byte offset %llu, size %llu",
                       reinterpret_cast<void *>(u.table.handle), u.binding + j,
                       reinterpret_cast<void *>(ranges[j].buffer.handle),
                       static_cast<unsigned long long>(ranges[j].offset), static_cast<unsigned long long>(ranges[j].size));
            }
        }
    }
    return false; // allow ReShade/the game to perform the original descriptor update
}

static void on_destroy_command_list(command_list *cmd)
{
    std::lock_guard<std::recursive_mutex> lock(g_mutex);
    g_cmds.erase(cmd);
    g_bound_tables.erase(cmd);
    const auto work = g_work_buffers.find(cmd);
    if (work != g_work_buffers.end()) { g_retired_buffers.push_back(work->second); g_work_buffers.erase(work); }
}

//----------------------------------------------------------------------------
// The game's flatten dispatch, taken over

static bool ensure_device_resources(device *dev, flatten_info &fi)
{
    const auto cached = g_cache.find(fi.layout.handle);
    if (cached != g_cache.end()) { fi.ours = cached->second; return true; }
    if (!fi.ours.handle)
    {
        shader_desc sd = {};
        sd.code = flatten_cs;
        sd.code_size = sizeof(flatten_cs);
        const pipeline_subobject sub = {pipeline_subobject_type::compute_shader, 1, &sd};
        if (!dev->create_pipeline(fi.layout, 1, &sub, &fi.ours))
        {
            mb_log("could not create the replacement pipeline on the game's root signature");
            fi.ours = {};
            fi.failed = true;
            return false;
        }
        g_cache.emplace(fi.layout.handle, fi.ours);
        mb_log("replacement pipeline %p made on the game's root signature", reinterpret_cast<void *>(fi.ours.handle));
    }
    return true;
}

static bool replace_flatten(command_list *cmd, flatten_info &fi, cmd_state &st, uint32_t gx, uint32_t gy, uint32_t gz)
{
    ++g_stats.flatten_dispatches;
    if (fi.failed)
        return give_back("replacement pipeline previously failed");

    const auto lay = g_layouts.find(fi.layout.handle);
    if (lay == g_layouts.end())
        return give_back("the root signature's parameters were not seen");
    int cb0_param = -1;
    for (const cbv_param &c : lay->second.root_cbvs)
        if (c.reg == 0 && c.space == 0) cb0_param = int(c.param);
    if (cb0_param < 0)
    {
        if (!lay->second.table_ranges.empty())
        {
            if (g_reasons_logged < 8) {
                ++g_reasons_logged;
                mb_log("b0 is in a descriptor table; diagnostic bindings follow (replacement deliberately disabled)");
                const auto bt = g_bound_tables.find(cmd);
                for (const table_range_info &r : lay->second.table_ranges)
                {
                    if (r.type != descriptor_type::constant_buffer || r.space != 0 || (r.reg > 1) || r.count == 0) continue;
                    descriptor_table table{}; bool found = false;
                    if (bt != g_bound_tables.end()) for (const auto &b : bt->second) if (b.param == r.param) { table = b.table; found = true; }
                    mb_log("  CBV b%u space %u: root param %u, table offset %u, bound table %p (%s)",
                           r.reg, r.space, r.param, r.binding, reinterpret_cast<void *>(table.handle), found ? "bound" : "not seen");
                    if (found)
                        for (const auto &w : g_recent_cbv_writes) if (w.table.handle == table.handle && w.binding >= r.binding && w.binding < r.binding + r.count)
                            mb_log("    descriptor offset %u -> buffer %p, byte offset %llu, size %llu", w.binding,
                                   reinterpret_cast<void *>(w.range.buffer.handle), static_cast<unsigned long long>(w.range.offset),
                                   static_cast<unsigned long long>(w.range.size));
                }
            }
            return give_back("CBVs are in descriptor tables; the add-on does not alter game tables");
        }
        return give_back("the root signature has no root constant buffer at b0");
    }
    if (cb0_param >= int(MAX_PARAMS)) return give_back("root CBV parameter index exceeds tracking limit");
    if (!st.has[cb0_param])
        return give_back("the game's constants for the pass were not seen");
    const buffer_range game_cb = st.cbv[cb0_param];
    if (!game_cb.buffer.handle)
        return give_back("the game's constants are not in a buffer");

    device *dev = cmd->get_device();
    if (!ensure_device_resources(dev, fi))
        return give_back("the working resources could not be made");


    // Only copy from upload buffers: D3D12 upload heaps are GENERIC_READ,
    // including COPY_SOURCE. Do not transition or mutate the game's resource.
    const auto source_desc = dev->get_resource_desc(game_cb.buffer);
    if (source_desc.type != resource_type::buffer ||
        (source_desc.heap != memory_heap::upload && source_desc.heap != memory_heap::gpu_upload) ||
        game_cb.offset > source_desc.buffer.size || source_desc.buffer.size - game_cb.offset < GAME_CB0_BYTES)
        return give_back("b0 is not a sufficiently large upload buffer; unsafe copy avoided");
    if (!dev->check_capability(device_caps::copy_buffer_region) || !ensure_settings_upload(dev))
        return give_back("settings upload unavailable");
    const resource work = get_work_buffer(dev, cmd);
    if (!work.handle) return give_back("working constant buffer unavailable");
    const bool quality = g_own_startup && g_quality_pipelines.load() != 0;
    const int strength = g_settings.enabled ? std::clamp(int(std::lround(g_settings.strength.load() * 100.0f)), 0, 100) : 0;
    const int scale = std::clamp(int(std::lround(g_settings.scale.load() * 100.0f)), 10, 100);
    const int limit = std::clamp(g_settings.limit.load(), 1, 3);
    const int near_m = std::clamp(g_settings.near_m.load(), 0, 10);
    const bool debug = g_settings.enabled && g_settings.debug.load();
    const uint64_t slot = (uint64_t(setting_index(strength, scale, limit, near_m, debug)) + (quality ? SETTINGS_COUNT : 0u)) * 16u;
    cmd->copy_buffer_region(game_cb.buffer, game_cb.offset, work, 0, GAME_CB0_BYTES);
    cmd->copy_buffer_region(g_settings_upload, slot, work, GAME_CB0_BYTES, 16);
    cmd->barrier(work, resource_usage::copy_dest, resource_usage::constant_buffer);
    const pipeline original{st.compute};
    buffer_range ours{};
    ours.buffer = work; ours.offset = 0; ours.size = OUR_CB0_BYTES;
    descriptor_table_update update{};
    update.type = descriptor_type::constant_buffer; update.count = 1; update.descriptors = &ours;
    cmd->push_descriptors(shader_stage::all_compute, fi.layout, uint32_t(cb0_param), update);
    cmd->bind_pipeline(pipeline_stage::all_compute, fi.ours);
    cmd->dispatch(gx, gy, gz);
    update.descriptors = &game_cb;
    cmd->push_descriptors(shader_stage::all_compute, fi.layout, uint32_t(cb0_param), update);
    cmd->bind_pipeline(pipeline_stage::all_compute, original);
    cmd->barrier(work, resource_usage::constant_buffer, resource_usage::copy_dest);
    if (++g_stats.replaced == 1)
        mb_log("CAMERA VELOCITY: first replacement dispatch %ux%ux%u, strength %d%% scale %d%% limit %d near %d debug %d quality %d", gx, gy, gz, strength, scale, limit, near_m, int(debug), int(quality));
    return true; // the game's own dispatch is skipped
}

static bool on_dispatch(command_list *cmd, uint32_t gx, uint32_t gy, uint32_t gz)
{
    if (g_internal) return false;
    std::lock_guard<std::recursive_mutex> lock(g_mutex);
    auto &state = g_cmds[cmd];
    if (g_rendergraph_capture.load() && g_rendergraph_logs.load() < MAX_RENDERGRAPH_LOGS &&
        state.compute != state.last_dispatch_pipeline)
    {
        state.last_dispatch_pipeline = state.compute;
        const auto crc_it = g_pipeline_crc.find(state.compute);
        const uint32_t crc = crc_it == g_pipeline_crc.end() ? 0u : crc_it->second;
        mb_log("RG DISPATCH frame=%u cmd=%p pso=%llX cs_crc=%08X groups=%u,%u,%u",
               g_frame, reinterpret_cast<void *>(cmd), static_cast<unsigned long long>(state.compute), crc, gx, gy, gz);
        ++g_rendergraph_logs;
    }
    if (!g_settings.enabled && !(g_own_startup && g_quality_pipelines.load()))
        return false;
    const auto st = g_cmds.find(cmd);
    if (st == g_cmds.end())
        return false;
    const auto fi = g_flatten.find(st->second.compute);
    if (fi == g_flatten.end())
        return false;
    internal_scope guard;
    return replace_flatten(cmd, fi->second, st->second, gx, gy, gz);
}

//----------------------------------------------------------------------------
// Events

static void on_init_device(device *dev)
{
    if (dev->get_api() == device_api::d3d12)
    {
        load_settings();
        g_own_startup = g_own_requested.load();
        g_quality_pipelines = 0; g_quality_binds = 0;
        mb_log("Direct3D 12 device %p created; quality filter requested %d", reinterpret_cast<void *>(dev->get_native()), int(g_own_startup.load()));
    }
}

static void on_destroy_device(device *dev)
{
    std::lock_guard<std::recursive_mutex> lock(g_mutex);
    internal_scope guard;
    if (g_owner && dev != g_owner) return;
    for (const auto &kv : g_work_buffers) dev->destroy_resource(kv.second);
    for (resource r : g_retired_buffers) dev->destroy_resource(r);
    g_work_buffers.clear(); g_retired_buffers.clear();
    if (g_settings_upload.handle) dev->destroy_resource(g_settings_upload);
    g_settings_upload = {}; g_owner = nullptr;
    for (const auto &kv : g_cache) dev->destroy_pipeline(kv.second);
    g_cache.clear();
    for (const auto &kv : g_quality_clones) dev->destroy_pipeline(kv.second);
    for (pipeline q : g_quality_retired) dev->destroy_pipeline(q);
    for (const auto &kv : g_forced_clones) dev->destroy_pipeline(kv.second);
    g_forced_clones.clear(); g_forced_binds = 0; g_force_pixel = false;
    for(const auto &kv:g_high_clones)dev->destroy_pipeline(kv.second);
    g_high_clones.clear();
    for (int ca=0; ca<5; ++ca) for (int lens=0; lens<5; ++lens) { for (const auto &kv:g_ca_lens_clones[ca][lens]) dev->destroy_pipeline(kv.second); g_ca_lens_clones[ca][lens].clear(); for (const auto &kv:g_high_ca_lens_clones[ca][lens]) dev->destroy_pipeline(kv.second); g_high_ca_lens_clones[ca][lens].clear(); }
    g_quality_clones.clear(); g_quality_retired.clear(); g_quality_variants.clear();
    g_quality_pipelines = 0; g_quality_binds = 0;
    g_flatten.clear();
    g_cmds.clear();
    g_layouts.clear();

}

static void on_init_effect_runtime(effect_runtime *)
{
    load_settings();
    native_look::ensure();
    mb_log("settings: %s, motion blur %d%%, scale %d%%, longest blur %d%%, keep sharp nearer than %d m",
           g_settings.enabled ? "on" : "off", int(std::lround(g_settings.strength * 100.0f)),
           int(std::lround(g_settings.scale * 100.0f)), g_settings.limit.load(), g_settings.near_m.load());
}

static void on_present(effect_runtime *)
{
    std::lock_guard<std::recursive_mutex> lock(g_mutex);
    ++g_frame;
    if (g_frame == 300 || g_frame % 18000 == 0)
        mb_log("frame %u: %zu flatten shaders known, flatten pass dispatched %u times, taken over %u, left to the "
               "game %u",
               g_frame, g_flatten.size(), g_stats.flatten_dispatches, g_stats.replaced, g_stats.left_to_game);
}

//----------------------------------------------------------------------------
// The overlay window

static void draw_window(effect_runtime *)
{
    native_look::draw();
    bool enabled = g_settings.enabled;
    if (ImGui::Checkbox("Enabled", &enabled))
    {
        g_settings.enabled = enabled;
        reshade::set_config_value(nullptr, SECTION, "Enabled", enabled ? 1 : 0);
    }
    bool own = g_own_requested;
    if (ImGui::Checkbox("Use this add-on's blur", &own))
    {
        g_own_requested = own;
        reshade::set_config_value(nullptr, SECTION, "OwnBlur", own ? 1 : 0);
    }
    ImGui::TextDisabled("Restart game after changing the blur renderer. Keep game Motion Blur on.");
    int quality=g_sample_quality.load();
    if(ImGui::Combo("Motion blur quality",&quality,"Performance (8)\0Quality (16)\0")){g_sample_quality=quality;reshade::set_config_value(nullptr,SECTION,"MotionBlurQuality",quality);}
    int lens=g_lens.load();if(ImGui::SliderInt("Peripheral defocus",&lens,0,100,"%d%%")){lens=((lens+12)/25)*25;lens=std::clamp(lens,0,100);g_lens=lens;reshade::set_config_value(nullptr,SECTION,"PeripheralDefocus",lens);}
    int ca=g_ca.load();
    if(ImGui::SliderInt("Chromatic aberration",&ca,0,100,"%d%%")){ca=((ca+12)/25)*25;ca=std::clamp(ca,0,100);g_ca=ca;reshade::set_config_value(nullptr,SECTION,"ChromaticAberration",ca);}
    ImGui::TextWrapped("Native fallback if target shaders are not matched.");
    int blur = int(std::lround(g_settings.strength * 100.0f));
    if (ImGui::SliderInt("Motion blur intensity", &blur, 0, 100, "%d%%"))
    {
        g_settings.strength = float(blur) / 100.0f;
        reshade::set_config_value(nullptr, SECTION, "BlurAmount", blur);
    }
    int scale = int(std::lround(g_settings.scale * 100.0f));
    if (ImGui::SliderInt("Overall scale", &scale, 10, 100, "%d%%"))
    {
        g_settings.scale = float(scale) / 100.0f;
        reshade::set_config_value(nullptr, SECTION, "BlurScale", scale);
    }
    if (ImGui::IsItemHovered())
        ImGui::SetTooltip("Multiplies the Motion blur slider.");

    int limit = std::clamp(g_settings.limit.load(), 1, 3);
    if (ImGui::SliderInt("Maximum blur length", &limit, 1, 3, "%d%%"))
    {
        g_settings.limit = limit;
        reshade::set_config_value(nullptr, SECTION, "BlurLength", limit);
    }
    if (ImGui::IsItemHovered())
        ImGui::SetTooltip("The longest streak a fast camera turn can make, as a share of the screen height. "
                          "Quality mode caps the whole shutter displacement; native mode preserves existing blur that exceeds the cap.");

    int near_m = g_settings.near_m;
    if (ImGui::SliderInt("Keep near things sharp", &near_m, 0, 10, "%d m"))
    {
        g_settings.near_m = near_m;
        reshade::set_config_value(nullptr, SECTION, "KeepNearSharp", near_m);
    }
    if (ImGui::IsItemHovered())
        ImGui::SetTooltip("Things nearer than this many metres have their motion attenuated. Quality mode also rejects substantially nearer color taps. "
                          "0 blurs everything.");

    if (ImGui::TreeNode("Advanced diagnostics"))
    {
        bool capture = g_rendergraph_capture.load();
        if (ImGui::Checkbox("Capture render graph trace", &capture)) {
            g_rendergraph_logs = 0;
            g_rendergraph_capture = capture;
            mb_log("RG CAPTURE %s (limit %u events); reproduce a camera pan/reflection scene, then disable capture",
                   capture ? "START" : "STOP", MAX_RENDERGRAPH_LOGS);
        }
        ImGui::TextDisabled("Render graph events: %u / %u | see the add-on .log", g_rendergraph_logs.load(), MAX_RENDERGRAPH_LOGS);
        ImGui::TextDisabled("Quality cloned PSOs: %u | confirmed rebinds: %u", g_quality_pipelines.load(), g_quality_binds.load());
        bool force_pixel = g_force_pixel.load();
        if (ImGui::Checkbox("Visualize velocity (red X, green Y, blue tile)", &force_pixel)) g_force_pixel = force_pixel;
        ImGui::TextDisabled("Velocity view rebinds: %u", g_forced_binds.load());
        ImGui::TextDisabled("Velocity view: brighter = more motion; switch off for normal blur.");
        if (g_own_startup && g_quality_pipelines.load()) ImGui::TextDisabled("Quality mode: Enabled off sets shutter to zero.");
        bool debug = g_settings.debug;
        if (ImGui::Checkbox("Show the sharp zone (debug)", &debug))
        {
            g_settings.debug = debug;
            reshade::set_config_value(nullptr, SECTION, "Debug", debug ? 1 : 0);
        }
        if (ImGui::IsItemHovered())
            ImGui::SetTooltip("Blurs everything sideways, as long as the longest blur allows, except what is kept "
                              "sharp. Shows where the distance above falls.");

        std::lock_guard<std::recursive_mutex> lock(g_mutex);
        ImGui::TextDisabled("flatten pass dispatched %u times, taken over %u, left to the game %u",
                            g_stats.flatten_dispatches, g_stats.replaced, g_stats.left_to_game);
        ImGui::TreePop();
    }
}

//----------------------------------------------------------------------------

BOOL APIENTRY DllMain(HMODULE module, DWORD reason, LPVOID reserved)
{
    switch (reason)
    {
    case DLL_PROCESS_ATTACH:
        if (!reshade::register_addon(module))
            return FALSE;
        open_log(module);
        mb_log("Camera Motion Blur (FF7 Rebirth) v2.2 Remake-style defocus slider loaded");
        reshade::register_event<reshade::addon_event::init_device>(on_init_device);
        reshade::register_event<reshade::addon_event::destroy_device>(on_destroy_device);
        reshade::register_event<reshade::addon_event::init_pipeline_layout>(on_init_pipeline_layout);
        reshade::register_event<reshade::addon_event::init_pipeline>(on_init_pipeline);
        reshade::register_event<reshade::addon_event::destroy_pipeline>(on_destroy_pipeline);
        reshade::register_event<reshade::addon_event::bind_pipeline>(on_bind_pipeline);
        reshade::register_event<reshade::addon_event::bind_render_targets_and_depth_stencil>(on_bind_render_targets_and_depth_stencil);
        reshade::register_event<reshade::addon_event::draw>(on_draw);
        reshade::register_event<reshade::addon_event::draw_indexed>(on_draw_indexed);
        reshade::register_event<reshade::addon_event::push_descriptors>(on_push_descriptors);
        reshade::register_event<reshade::addon_event::bind_descriptor_tables>(on_bind_descriptor_tables);
        reshade::register_event<reshade::addon_event::update_descriptor_tables>(on_update_descriptor_tables);
        reshade::register_event<reshade::addon_event::destroy_command_list>(on_destroy_command_list);
        reshade::register_event<reshade::addon_event::dispatch>(on_dispatch);
        reshade::register_event<reshade::addon_event::init_effect_runtime>(on_init_effect_runtime);
        reshade::register_event<reshade::addon_event::reshade_present>(on_present);
        reshade::register_overlay("Vector Motion Blur", draw_window);
        break;
    case DLL_PROCESS_DETACH:
        if(!reserved) native_look::shutdown();
        reshade::unregister_addon(module);
        if (g_log)
            fclose(g_log);
        break;
    }
    return TRUE;
}
