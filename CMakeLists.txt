cmake_minimum_required(VERSION 3.24)
project(FF7RebirthCameraMotionBlur LANGUAGES CXX)

if(NOT WIN32)
    message(FATAL_ERROR "This add-on targets Windows and Direct3D 12.")
endif()
if(NOT CMAKE_SIZEOF_VOID_P EQUAL 8)
    message(FATAL_ERROR "Build the 64-bit add-on (x64).")
endif()

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

set(RESHADE_ROOT "" CACHE PATH "Path to a ReShade source checkout (matching the installed ReShade version)")
if(NOT EXISTS "${RESHADE_ROOT}/include/reshade.hpp")
    message(FATAL_ERROR "RESHADE_ROOT must point to a ReShade checkout containing include/reshade.hpp")
endif()
if(NOT EXISTS "${RESHADE_ROOT}/deps/imgui/imgui.h")
    message(FATAL_ERROR "ReShade Dear ImGui headers were not found. Clone ReShade with --recurse-submodules.")
endif()

find_package(Python3 REQUIRED COMPONENTS Interpreter)
find_program(DXC_EXECUTABLE NAMES dxc HINTS ENV DXC_PATH)
if(NOT DXC_EXECUTABLE)
    message(FATAL_ERROR "DXC was not found. Set -DDXC_EXECUTABLE=... or add dxc.exe to PATH.")
endif()

set(GENERATED_DIR "${CMAKE_CURRENT_BINARY_DIR}/generated")
set(DXIL_FILE "${GENERATED_DIR}/flatten.dxil")
set(SHADER_HEADER "${GENERATED_DIR}/flatten.h")

add_custom_command(
    OUTPUT "${SHADER_HEADER}"
    COMMAND "${CMAKE_COMMAND}" -E make_directory "${GENERATED_DIR}"
    COMMAND "${DXC_EXECUTABLE}" -nologo -E main -T cs_6_0 -O3 -Ges -Fo "${DXIL_FILE}" "${CMAKE_CURRENT_SOURCE_DIR}/flatten.hlsl"
    COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tools/bin2header.py"
            --input "${DXIL_FILE}" --output "${SHADER_HEADER}" --symbol flatten_cs
    DEPENDS
        "${CMAKE_CURRENT_SOURCE_DIR}/flatten.hlsl"
        "${CMAKE_CURRENT_SOURCE_DIR}/tools/bin2header.py"
    COMMENT "Compiling Rebirth velocity-flatten shader to DXIL and embedding it"
    VERBATIM
)

set(QUALITY_HEADER "${GENERATED_DIR}/quality_blur.h")
add_custom_command(
    OUTPUT "${QUALITY_HEADER}"
    COMMAND "${CMAKE_COMMAND}" -E make_directory "${GENERATED_DIR}"
    COMMAND "${DXC_EXECUTABLE}" -nologo -E main -T ps_6_0 -O3 -Ges -Fo "${GENERATED_DIR}/quality.dxil" "${CMAKE_CURRENT_SOURCE_DIR}/quality_blur.hlsl"
    COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tools/bin2header.py" --input "${GENERATED_DIR}/quality.dxil" --output "${QUALITY_HEADER}" --symbol quality_ps
    DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/quality_blur.hlsl" "${CMAKE_CURRENT_SOURCE_DIR}/tools/bin2header.py"
    VERBATIM
)
set(HIGH_QUALITY_HEADER "${GENERATED_DIR}/quality_high.h")
add_custom_command(
    OUTPUT "${HIGH_QUALITY_HEADER}"
    COMMAND "${CMAKE_COMMAND}" -E make_directory "${GENERATED_DIR}"
    COMMAND "${DXC_EXECUTABLE}" -nologo -E main -T ps_6_0 -O3 -Ges -D BLUR_TAPS=16 -Fo "${GENERATED_DIR}/quality_high.dxil" "${CMAKE_CURRENT_SOURCE_DIR}/quality_blur.hlsl"
    COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tools/bin2header.py" --input "${GENERATED_DIR}/quality_high.dxil" --output "${HIGH_QUALITY_HEADER}" --symbol quality_high_ps
    DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/quality_blur.hlsl" "${CMAKE_CURRENT_SOURCE_DIR}/tools/bin2header.py"
    VERBATIM
)
set(CA_HEADER "${GENERATED_DIR}/quality_ca.h")
add_custom_command(
    OUTPUT "${CA_HEADER}"
    COMMAND "${CMAKE_COMMAND}" -E make_directory "${GENERATED_DIR}"
    COMMAND "${DXC_EXECUTABLE}" -nologo -E main -T ps_6_0 -O3 -Ges -D ENABLE_CA=1 -Fo "${GENERATED_DIR}/quality_ca.dxil" "${CMAKE_CURRENT_SOURCE_DIR}/quality_blur.hlsl"
    COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tools/bin2header.py" --input "${GENERATED_DIR}/quality_ca.dxil" --output "${CA_HEADER}" --symbol quality_ca_ps
    DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/quality_blur.hlsl" "${CMAKE_CURRENT_SOURCE_DIR}/tools/bin2header.py"
    VERBATIM
)
set(HIGH_CA_HEADER "${GENERATED_DIR}/quality_high_ca.h")
add_custom_command(
    OUTPUT "${HIGH_CA_HEADER}"
    COMMAND "${CMAKE_COMMAND}" -E make_directory "${GENERATED_DIR}"
    COMMAND "${DXC_EXECUTABLE}" -nologo -E main -T ps_6_0 -O3 -Ges -D ENABLE_CA=1 -D BLUR_TAPS=16 -Fo "${GENERATED_DIR}/quality_high_ca.dxil" "${CMAKE_CURRENT_SOURCE_DIR}/quality_blur.hlsl"
    COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tools/bin2header.py" --input "${GENERATED_DIR}/quality_high_ca.dxil" --output "${HIGH_CA_HEADER}" --symbol quality_high_ca_ps
    DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/quality_blur.hlsl" "${CMAKE_CURRENT_SOURCE_DIR}/tools/bin2header.py"
    VERBATIM
)
set(LENS_HEADER "${GENERATED_DIR}/quality_lens.h")
add_custom_command(
    OUTPUT "${LENS_HEADER}"
    COMMAND "${CMAKE_COMMAND}" -E make_directory "${GENERATED_DIR}"
    COMMAND "${DXC_EXECUTABLE}" -nologo -E main -T ps_6_0 -O3 -Ges -D LENS=1 -Fo "${GENERATED_DIR}/quality_lens.dxil" "${CMAKE_CURRENT_SOURCE_DIR}/quality_blur.hlsl"
    COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tools/bin2header.py" --input "${GENERATED_DIR}/quality_lens.dxil" --output "${LENS_HEADER}" --symbol quality_lens_ps
    DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/quality_blur.hlsl" "${CMAKE_CURRENT_SOURCE_DIR}/tools/bin2header.py"
    VERBATIM
)
set(HIGH_LENS_HEADER "${GENERATED_DIR}/quality_high_lens.h")
add_custom_command(
    OUTPUT "${HIGH_LENS_HEADER}"
    COMMAND "${CMAKE_COMMAND}" -E make_directory "${GENERATED_DIR}"
    COMMAND "${DXC_EXECUTABLE}" -nologo -E main -T ps_6_0 -O3 -Ges -D LENS=1 -D BLUR_TAPS=16 -Fo "${GENERATED_DIR}/quality_high_lens.dxil" "${CMAKE_CURRENT_SOURCE_DIR}/quality_blur.hlsl"
    COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tools/bin2header.py" --input "${GENERATED_DIR}/quality_high_lens.dxil" --output "${HIGH_LENS_HEADER}" --symbol quality_high_lens_ps
    DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/quality_blur.hlsl" "${CMAKE_CURRENT_SOURCE_DIR}/tools/bin2header.py"
    VERBATIM
)
set(BOTH_HEADER "${GENERATED_DIR}/quality_both.h")
add_custom_command(
    OUTPUT "${BOTH_HEADER}"
    COMMAND "${CMAKE_COMMAND}" -E make_directory "${GENERATED_DIR}"
    COMMAND "${DXC_EXECUTABLE}" -nologo -E main -T ps_6_0 -O3 -Ges -D ENABLE_CA=1 -D LENS=1 -Fo "${GENERATED_DIR}/quality_both.dxil" "${CMAKE_CURRENT_SOURCE_DIR}/quality_blur.hlsl"
    COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tools/bin2header.py" --input "${GENERATED_DIR}/quality_both.dxil" --output "${BOTH_HEADER}" --symbol quality_both_ps
    DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/quality_blur.hlsl" "${CMAKE_CURRENT_SOURCE_DIR}/tools/bin2header.py"
    VERBATIM
)
set(HIGH_BOTH_HEADER "${GENERATED_DIR}/quality_high_both.h")
add_custom_command(
    OUTPUT "${HIGH_BOTH_HEADER}"
    COMMAND "${CMAKE_COMMAND}" -E make_directory "${GENERATED_DIR}"
    COMMAND "${DXC_EXECUTABLE}" -nologo -E main -T ps_6_0 -O3 -Ges -D ENABLE_CA=1 -D LENS=1 -D BLUR_TAPS=16 -Fo "${GENERATED_DIR}/quality_high_both.dxil" "${CMAKE_CURRENT_SOURCE_DIR}/quality_blur.hlsl"
    COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tools/bin2header.py" --input "${GENERATED_DIR}/quality_high_both.dxil" --output "${HIGH_BOTH_HEADER}" --symbol quality_high_both_ps
    DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/quality_blur.hlsl" "${CMAKE_CURRENT_SOURCE_DIR}/tools/bin2header.py"
    VERBATIM
)
set(QUALITY_LENS25_HEADER "${GENERATED_DIR}/quality_lens25.h")
add_custom_command(
    OUTPUT "${GENERATED_DIR}/quality_lens25.h"
    COMMAND "${CMAKE_COMMAND}" -E make_directory "${GENERATED_DIR}"
    COMMAND "${DXC_EXECUTABLE}" -nologo -E main -T ps_6_0 -O3 -Ges -D LENS=1 -D LENS_STRENGTH=0.25 -Fo "${GENERATED_DIR}/quality_lens25.dxil" "${CMAKE_CURRENT_SOURCE_DIR}/quality_blur.hlsl"
    COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tools/bin2header.py" --input "${GENERATED_DIR}/quality_lens25.dxil" --output "${GENERATED_DIR}/quality_lens25.h" --symbol quality_lens25_ps
    DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/quality_blur.hlsl" "${CMAKE_CURRENT_SOURCE_DIR}/tools/bin2header.py"
    VERBATIM
)
set(QUALITY_HIGH_LENS25_HEADER "${GENERATED_DIR}/quality_high_lens25.h")
add_custom_command(
    OUTPUT "${GENERATED_DIR}/quality_high_lens25.h"
    COMMAND "${CMAKE_COMMAND}" -E make_directory "${GENERATED_DIR}"
    COMMAND "${DXC_EXECUTABLE}" -nologo -E main -T ps_6_0 -O3 -Ges -D LENS=1 -D LENS_STRENGTH=0.25 -D BLUR_TAPS=16 -Fo "${GENERATED_DIR}/quality_high_lens25.dxil" "${CMAKE_CURRENT_SOURCE_DIR}/quality_blur.hlsl"
    COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tools/bin2header.py" --input "${GENERATED_DIR}/quality_high_lens25.dxil" --output "${GENERATED_DIR}/quality_high_lens25.h" --symbol quality_high_lens25_ps
    DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/quality_blur.hlsl" "${CMAKE_CURRENT_SOURCE_DIR}/tools/bin2header.py"
    VERBATIM
)
set(QUALITY_BOTH25_HEADER "${GENERATED_DIR}/quality_both25.h")
add_custom_command(
    OUTPUT "${GENERATED_DIR}/quality_both25.h"
    COMMAND "${CMAKE_COMMAND}" -E make_directory "${GENERATED_DIR}"
    COMMAND "${DXC_EXECUTABLE}" -nologo -E main -T ps_6_0 -O3 -Ges -D ENABLE_CA=1 -D LENS=1 -D LENS_STRENGTH=0.25 -Fo "${GENERATED_DIR}/quality_both25.dxil" "${CMAKE_CURRENT_SOURCE_DIR}/quality_blur.hlsl"
    COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tools/bin2header.py" --input "${GENERATED_DIR}/quality_both25.dxil" --output "${GENERATED_DIR}/quality_both25.h" --symbol quality_both25_ps
    DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/quality_blur.hlsl" "${CMAKE_CURRENT_SOURCE_DIR}/tools/bin2header.py"
    VERBATIM
)
set(QUALITY_HIGH_BOTH25_HEADER "${GENERATED_DIR}/quality_high_both25.h")
add_custom_command(
    OUTPUT "${GENERATED_DIR}/quality_high_both25.h"
    COMMAND "${CMAKE_COMMAND}" -E make_directory "${GENERATED_DIR}"
    COMMAND "${DXC_EXECUTABLE}" -nologo -E main -T ps_6_0 -O3 -Ges -D ENABLE_CA=1 -D LENS=1 -D LENS_STRENGTH=0.25 -D BLUR_TAPS=16 -Fo "${GENERATED_DIR}/quality_high_both25.dxil" "${CMAKE_CURRENT_SOURCE_DIR}/quality_blur.hlsl"
    COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tools/bin2header.py" --input "${GENERATED_DIR}/quality_high_both25.dxil" --output "${GENERATED_DIR}/quality_high_both25.h" --symbol quality_high_both25_ps
    DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/quality_blur.hlsl" "${CMAKE_CURRENT_SOURCE_DIR}/tools/bin2header.py"
    VERBATIM
)
set(QUALITY_LENS50_HEADER "${GENERATED_DIR}/quality_lens50.h")
add_custom_command(
    OUTPUT "${GENERATED_DIR}/quality_lens50.h"
    COMMAND "${CMAKE_COMMAND}" -E make_directory "${GENERATED_DIR}"
    COMMAND "${DXC_EXECUTABLE}" -nologo -E main -T ps_6_0 -O3 -Ges -D LENS=1 -D LENS_STRENGTH=0.50 -Fo "${GENERATED_DIR}/quality_lens50.dxil" "${CMAKE_CURRENT_SOURCE_DIR}/quality_blur.hlsl"
    COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tools/bin2header.py" --input "${GENERATED_DIR}/quality_lens50.dxil" --output "${GENERATED_DIR}/quality_lens50.h" --symbol quality_lens50_ps
    DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/quality_blur.hlsl" "${CMAKE_CURRENT_SOURCE_DIR}/tools/bin2header.py"
    VERBATIM
)
set(QUALITY_HIGH_LENS50_HEADER "${GENERATED_DIR}/quality_high_lens50.h")
add_custom_command(
    OUTPUT "${GENERATED_DIR}/quality_high_lens50.h"
    COMMAND "${CMAKE_COMMAND}" -E make_directory "${GENERATED_DIR}"
    COMMAND "${DXC_EXECUTABLE}" -nologo -E main -T ps_6_0 -O3 -Ges -D LENS=1 -D LENS_STRENGTH=0.50 -D BLUR_TAPS=16 -Fo "${GENERATED_DIR}/quality_high_lens50.dxil" "${CMAKE_CURRENT_SOURCE_DIR}/quality_blur.hlsl"
    COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tools/bin2header.py" --input "${GENERATED_DIR}/quality_high_lens50.dxil" --output "${GENERATED_DIR}/quality_high_lens50.h" --symbol quality_high_lens50_ps
    DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/quality_blur.hlsl" "${CMAKE_CURRENT_SOURCE_DIR}/tools/bin2header.py"
    VERBATIM
)
set(QUALITY_BOTH50_HEADER "${GENERATED_DIR}/quality_both50.h")
add_custom_command(
    OUTPUT "${GENERATED_DIR}/quality_both50.h"
    COMMAND "${CMAKE_COMMAND}" -E make_directory "${GENERATED_DIR}"
    COMMAND "${DXC_EXECUTABLE}" -nologo -E main -T ps_6_0 -O3 -Ges -D ENABLE_CA=1 -D LENS=1 -D LENS_STRENGTH=0.50 -Fo "${GENERATED_DIR}/quality_both50.dxil" "${CMAKE_CURRENT_SOURCE_DIR}/quality_blur.hlsl"
    COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tools/bin2header.py" --input "${GENERATED_DIR}/quality_both50.dxil" --output "${GENERATED_DIR}/quality_both50.h" --symbol quality_both50_ps
    DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/quality_blur.hlsl" "${CMAKE_CURRENT_SOURCE_DIR}/tools/bin2header.py"
    VERBATIM
)
set(QUALITY_HIGH_BOTH50_HEADER "${GENERATED_DIR}/quality_high_both50.h")
add_custom_command(
    OUTPUT "${GENERATED_DIR}/quality_high_both50.h"
    COMMAND "${CMAKE_COMMAND}" -E make_directory "${GENERATED_DIR}"
    COMMAND "${DXC_EXECUTABLE}" -nologo -E main -T ps_6_0 -O3 -Ges -D ENABLE_CA=1 -D LENS=1 -D LENS_STRENGTH=0.50 -D BLUR_TAPS=16 -Fo "${GENERATED_DIR}/quality_high_both50.dxil" "${CMAKE_CURRENT_SOURCE_DIR}/quality_blur.hlsl"
    COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tools/bin2header.py" --input "${GENERATED_DIR}/quality_high_both50.dxil" --output "${GENERATED_DIR}/quality_high_both50.h" --symbol quality_high_both50_ps
    DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/quality_blur.hlsl" "${CMAKE_CURRENT_SOURCE_DIR}/tools/bin2header.py"
    VERBATIM
)
set(QUALITY_LENS75_HEADER "${GENERATED_DIR}/quality_lens75.h")
add_custom_command(
    OUTPUT "${GENERATED_DIR}/quality_lens75.h"
    COMMAND "${CMAKE_COMMAND}" -E make_directory "${GENERATED_DIR}"
    COMMAND "${DXC_EXECUTABLE}" -nologo -E main -T ps_6_0 -O3 -Ges -D LENS=1 -D LENS_STRENGTH=0.75 -Fo "${GENERATED_DIR}/quality_lens75.dxil" "${CMAKE_CURRENT_SOURCE_DIR}/quality_blur.hlsl"
    COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tools/bin2header.py" --input "${GENERATED_DIR}/quality_lens75.dxil" --output "${GENERATED_DIR}/quality_lens75.h" --symbol quality_lens75_ps
    DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/quality_blur.hlsl" "${CMAKE_CURRENT_SOURCE_DIR}/tools/bin2header.py"
    VERBATIM
)
set(QUALITY_HIGH_LENS75_HEADER "${GENERATED_DIR}/quality_high_lens75.h")
add_custom_command(
    OUTPUT "${GENERATED_DIR}/quality_high_lens75.h"
    COMMAND "${CMAKE_COMMAND}" -E make_directory "${GENERATED_DIR}"
    COMMAND "${DXC_EXECUTABLE}" -nologo -E main -T ps_6_0 -O3 -Ges -D LENS=1 -D LENS_STRENGTH=0.75 -D BLUR_TAPS=16 -Fo "${GENERATED_DIR}/quality_high_lens75.dxil" "${CMAKE_CURRENT_SOURCE_DIR}/quality_blur.hlsl"
    COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tools/bin2header.py" --input "${GENERATED_DIR}/quality_high_lens75.dxil" --output "${GENERATED_DIR}/quality_high_lens75.h" --symbol quality_high_lens75_ps
    DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/quality_blur.hlsl" "${CMAKE_CURRENT_SOURCE_DIR}/tools/bin2header.py"
    VERBATIM
)
set(QUALITY_BOTH75_HEADER "${GENERATED_DIR}/quality_both75.h")
add_custom_command(
    OUTPUT "${GENERATED_DIR}/quality_both75.h"
    COMMAND "${CMAKE_COMMAND}" -E make_directory "${GENERATED_DIR}"
    COMMAND "${DXC_EXECUTABLE}" -nologo -E main -T ps_6_0 -O3 -Ges -D ENABLE_CA=1 -D LENS=1 -D LENS_STRENGTH=0.75 -Fo "${GENERATED_DIR}/quality_both75.dxil" "${CMAKE_CURRENT_SOURCE_DIR}/quality_blur.hlsl"
    COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tools/bin2header.py" --input "${GENERATED_DIR}/quality_both75.dxil" --output "${GENERATED_DIR}/quality_both75.h" --symbol quality_both75_ps
    DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/quality_blur.hlsl" "${CMAKE_CURRENT_SOURCE_DIR}/tools/bin2header.py"
    VERBATIM
)
set(QUALITY_HIGH_BOTH75_HEADER "${GENERATED_DIR}/quality_high_both75.h")
add_custom_command(
    OUTPUT "${GENERATED_DIR}/quality_high_both75.h"
    COMMAND "${CMAKE_COMMAND}" -E make_directory "${GENERATED_DIR}"
    COMMAND "${DXC_EXECUTABLE}" -nologo -E main -T ps_6_0 -O3 -Ges -D ENABLE_CA=1 -D LENS=1 -D LENS_STRENGTH=0.75 -D BLUR_TAPS=16 -Fo "${GENERATED_DIR}/quality_high_both75.dxil" "${CMAKE_CURRENT_SOURCE_DIR}/quality_blur.hlsl"
    COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tools/bin2header.py" --input "${GENERATED_DIR}/quality_high_both75.dxil" --output "${GENERATED_DIR}/quality_high_both75.h" --symbol quality_high_both75_ps
    DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/quality_blur.hlsl" "${CMAKE_CURRENT_SOURCE_DIR}/tools/bin2header.py"
    VERBATIM
)

set(FORCED_QUALITY_HEADER "${GENERATED_DIR}/quality_forced.h")
add_custom_command(
    OUTPUT "${FORCED_QUALITY_HEADER}"
    COMMAND "${CMAKE_COMMAND}" -E make_directory "${GENERATED_DIR}"
    COMMAND "${DXC_EXECUTABLE}" -nologo -E main -T ps_6_0 -O3 -Ges -D FORCE_PIXEL_BLUR=1 -Fo "${GENERATED_DIR}/quality_forced.dxil" "${CMAKE_CURRENT_SOURCE_DIR}/quality_blur.hlsl"
    COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tools/bin2header.py" --input "${GENERATED_DIR}/quality_forced.dxil" --output "${FORCED_QUALITY_HEADER}" --symbol quality_forced_ps
    DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/quality_blur.hlsl" "${CMAKE_CURRENT_SOURCE_DIR}/tools/bin2header.py"
    VERBATIM
)
add_library(FF7RebirthCameraMotionBlur MODULE
    ff7rebirth.cpp
    "${SHADER_HEADER}"
    "${QUALITY_HEADER}"
    "${HIGH_QUALITY_HEADER}"
    "${CA_HEADER}"
    "${HIGH_CA_HEADER}" "${LENS_HEADER}" "${HIGH_LENS_HEADER}" "${BOTH_HEADER}" "${HIGH_BOTH_HEADER}" "${QUALITY_LENS25_HEADER}" "${QUALITY_HIGH_LENS25_HEADER}" "${QUALITY_BOTH25_HEADER}" "${QUALITY_HIGH_BOTH25_HEADER}" "${QUALITY_LENS50_HEADER}" "${QUALITY_HIGH_LENS50_HEADER}" "${QUALITY_BOTH50_HEADER}" "${QUALITY_HIGH_BOTH50_HEADER}" "${QUALITY_LENS75_HEADER}" "${QUALITY_HIGH_LENS75_HEADER}" "${QUALITY_BOTH75_HEADER}" "${QUALITY_HIGH_BOTH75_HEADER}"
    "${FORCED_QUALITY_HEADER}"
)

target_include_directories(FF7RebirthCameraMotionBlur PRIVATE
    "${GENERATED_DIR}"
    "${RESHADE_ROOT}/include"
    "${RESHADE_ROOT}/deps/imgui"
)

include(FetchContent)
FetchContent_Declare(safetyhook GIT_REPOSITORY https://github.com/cursey/safetyhook.git GIT_TAG v0.6.9 GIT_SHALLOW TRUE)
set(BUILD_SHARED_LIBS OFF CACHE BOOL "" FORCE)
FetchContent_MakeAvailable(safetyhook)
target_link_libraries(FF7RebirthCameraMotionBlur PRIVATE safetyhook::safetyhook)

target_compile_options(FF7RebirthCameraMotionBlur PRIVATE
    /W4 /permissive- /EHsc /Zc:__cplusplus /utf-8
)

set_target_properties(FF7RebirthCameraMotionBlur PROPERTIES
    OUTPUT_NAME "FF7RebirthCameraMotionBlur"
    PREFIX ""
    SUFFIX ".addon"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/out/$<CONFIG>"
    LIBRARY_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/out/$<CONFIG>"
)
