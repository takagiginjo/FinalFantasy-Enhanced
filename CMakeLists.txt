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
set(CA_LENS_HEADERS)
set(CA_LENS_0_0_HEADER "${GENERATED_DIR}/ca_lens_0_0.h")
add_custom_command(
    OUTPUT "${CA_LENS_0_0_HEADER}"
    COMMAND "${CMAKE_COMMAND}" -E make_directory "${GENERATED_DIR}"
    COMMAND "${DXC_EXECUTABLE}" -nologo -E main -T ps_6_0 -O3 -Ges -D CA_STRENGTH=0 -D LENS_STRENGTH=0 -Fo "${GENERATED_DIR}/ca_lens_0_0.dxil" "${CMAKE_CURRENT_SOURCE_DIR}/quality_blur.hlsl"
    COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tools/bin2header.py" --input "${GENERATED_DIR}/ca_lens_0_0.dxil" --output "${GENERATED_DIR}/ca_lens_0_0.h" --symbol ca_lens_0_0_ps
    DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/quality_blur.hlsl" "${CMAKE_CURRENT_SOURCE_DIR}/tools/bin2header.py"
    VERBATIM
)
list(APPEND CA_LENS_HEADERS "${CA_LENS_0_0_HEADER}")
set(CA_LENS_0_0_HIGH_HEADER "${GENERATED_DIR}/ca_lens_0_0_high.h")
add_custom_command(
    OUTPUT "${CA_LENS_0_0_HIGH_HEADER}"
    COMMAND "${CMAKE_COMMAND}" -E make_directory "${GENERATED_DIR}"
    COMMAND "${DXC_EXECUTABLE}" -nologo -E main -T ps_6_0 -O3 -Ges -D CA_STRENGTH=0 -D LENS_STRENGTH=0 -D BLUR_TAPS=16 -Fo "${GENERATED_DIR}/ca_lens_0_0_high.dxil" "${CMAKE_CURRENT_SOURCE_DIR}/quality_blur.hlsl"
    COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tools/bin2header.py" --input "${GENERATED_DIR}/ca_lens_0_0_high.dxil" --output "${GENERATED_DIR}/ca_lens_0_0_high.h" --symbol ca_lens_0_0_high_ps
    DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/quality_blur.hlsl" "${CMAKE_CURRENT_SOURCE_DIR}/tools/bin2header.py"
    VERBATIM
)
list(APPEND CA_LENS_HEADERS "${CA_LENS_0_0_HIGH_HEADER}")
set(CA_LENS_0_1_HEADER "${GENERATED_DIR}/ca_lens_0_1.h")
add_custom_command(
    OUTPUT "${CA_LENS_0_1_HEADER}"
    COMMAND "${CMAKE_COMMAND}" -E make_directory "${GENERATED_DIR}"
    COMMAND "${DXC_EXECUTABLE}" -nologo -E main -T ps_6_0 -O3 -Ges -D CA_STRENGTH=0 -D LENS_STRENGTH=25 -Fo "${GENERATED_DIR}/ca_lens_0_1.dxil" "${CMAKE_CURRENT_SOURCE_DIR}/quality_blur.hlsl"
    COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tools/bin2header.py" --input "${GENERATED_DIR}/ca_lens_0_1.dxil" --output "${GENERATED_DIR}/ca_lens_0_1.h" --symbol ca_lens_0_1_ps
    DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/quality_blur.hlsl" "${CMAKE_CURRENT_SOURCE_DIR}/tools/bin2header.py"
    VERBATIM
)
list(APPEND CA_LENS_HEADERS "${CA_LENS_0_1_HEADER}")
set(CA_LENS_0_1_HIGH_HEADER "${GENERATED_DIR}/ca_lens_0_1_high.h")
add_custom_command(
    OUTPUT "${CA_LENS_0_1_HIGH_HEADER}"
    COMMAND "${CMAKE_COMMAND}" -E make_directory "${GENERATED_DIR}"
    COMMAND "${DXC_EXECUTABLE}" -nologo -E main -T ps_6_0 -O3 -Ges -D CA_STRENGTH=0 -D LENS_STRENGTH=25 -D BLUR_TAPS=16 -Fo "${GENERATED_DIR}/ca_lens_0_1_high.dxil" "${CMAKE_CURRENT_SOURCE_DIR}/quality_blur.hlsl"
    COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tools/bin2header.py" --input "${GENERATED_DIR}/ca_lens_0_1_high.dxil" --output "${GENERATED_DIR}/ca_lens_0_1_high.h" --symbol ca_lens_0_1_high_ps
    DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/quality_blur.hlsl" "${CMAKE_CURRENT_SOURCE_DIR}/tools/bin2header.py"
    VERBATIM
)
list(APPEND CA_LENS_HEADERS "${CA_LENS_0_1_HIGH_HEADER}")
set(CA_LENS_0_2_HEADER "${GENERATED_DIR}/ca_lens_0_2.h")
add_custom_command(
    OUTPUT "${CA_LENS_0_2_HEADER}"
    COMMAND "${CMAKE_COMMAND}" -E make_directory "${GENERATED_DIR}"
    COMMAND "${DXC_EXECUTABLE}" -nologo -E main -T ps_6_0 -O3 -Ges -D CA_STRENGTH=0 -D LENS_STRENGTH=50 -Fo "${GENERATED_DIR}/ca_lens_0_2.dxil" "${CMAKE_CURRENT_SOURCE_DIR}/quality_blur.hlsl"
    COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tools/bin2header.py" --input "${GENERATED_DIR}/ca_lens_0_2.dxil" --output "${GENERATED_DIR}/ca_lens_0_2.h" --symbol ca_lens_0_2_ps
    DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/quality_blur.hlsl" "${CMAKE_CURRENT_SOURCE_DIR}/tools/bin2header.py"
    VERBATIM
)
list(APPEND CA_LENS_HEADERS "${CA_LENS_0_2_HEADER}")
set(CA_LENS_0_2_HIGH_HEADER "${GENERATED_DIR}/ca_lens_0_2_high.h")
add_custom_command(
    OUTPUT "${CA_LENS_0_2_HIGH_HEADER}"
    COMMAND "${CMAKE_COMMAND}" -E make_directory "${GENERATED_DIR}"
    COMMAND "${DXC_EXECUTABLE}" -nologo -E main -T ps_6_0 -O3 -Ges -D CA_STRENGTH=0 -D LENS_STRENGTH=50 -D BLUR_TAPS=16 -Fo "${GENERATED_DIR}/ca_lens_0_2_high.dxil" "${CMAKE_CURRENT_SOURCE_DIR}/quality_blur.hlsl"
    COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tools/bin2header.py" --input "${GENERATED_DIR}/ca_lens_0_2_high.dxil" --output "${GENERATED_DIR}/ca_lens_0_2_high.h" --symbol ca_lens_0_2_high_ps
    DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/quality_blur.hlsl" "${CMAKE_CURRENT_SOURCE_DIR}/tools/bin2header.py"
    VERBATIM
)
list(APPEND CA_LENS_HEADERS "${CA_LENS_0_2_HIGH_HEADER}")
set(CA_LENS_0_3_HEADER "${GENERATED_DIR}/ca_lens_0_3.h")
add_custom_command(
    OUTPUT "${CA_LENS_0_3_HEADER}"
    COMMAND "${CMAKE_COMMAND}" -E make_directory "${GENERATED_DIR}"
    COMMAND "${DXC_EXECUTABLE}" -nologo -E main -T ps_6_0 -O3 -Ges -D CA_STRENGTH=0 -D LENS_STRENGTH=75 -Fo "${GENERATED_DIR}/ca_lens_0_3.dxil" "${CMAKE_CURRENT_SOURCE_DIR}/quality_blur.hlsl"
    COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tools/bin2header.py" --input "${GENERATED_DIR}/ca_lens_0_3.dxil" --output "${GENERATED_DIR}/ca_lens_0_3.h" --symbol ca_lens_0_3_ps
    DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/quality_blur.hlsl" "${CMAKE_CURRENT_SOURCE_DIR}/tools/bin2header.py"
    VERBATIM
)
list(APPEND CA_LENS_HEADERS "${CA_LENS_0_3_HEADER}")
set(CA_LENS_0_3_HIGH_HEADER "${GENERATED_DIR}/ca_lens_0_3_high.h")
add_custom_command(
    OUTPUT "${CA_LENS_0_3_HIGH_HEADER}"
    COMMAND "${CMAKE_COMMAND}" -E make_directory "${GENERATED_DIR}"
    COMMAND "${DXC_EXECUTABLE}" -nologo -E main -T ps_6_0 -O3 -Ges -D CA_STRENGTH=0 -D LENS_STRENGTH=75 -D BLUR_TAPS=16 -Fo "${GENERATED_DIR}/ca_lens_0_3_high.dxil" "${CMAKE_CURRENT_SOURCE_DIR}/quality_blur.hlsl"
    COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tools/bin2header.py" --input "${GENERATED_DIR}/ca_lens_0_3_high.dxil" --output "${GENERATED_DIR}/ca_lens_0_3_high.h" --symbol ca_lens_0_3_high_ps
    DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/quality_blur.hlsl" "${CMAKE_CURRENT_SOURCE_DIR}/tools/bin2header.py"
    VERBATIM
)
list(APPEND CA_LENS_HEADERS "${CA_LENS_0_3_HIGH_HEADER}")
set(CA_LENS_0_4_HEADER "${GENERATED_DIR}/ca_lens_0_4.h")
add_custom_command(
    OUTPUT "${CA_LENS_0_4_HEADER}"
    COMMAND "${CMAKE_COMMAND}" -E make_directory "${GENERATED_DIR}"
    COMMAND "${DXC_EXECUTABLE}" -nologo -E main -T ps_6_0 -O3 -Ges -D CA_STRENGTH=0 -D LENS_STRENGTH=100 -Fo "${GENERATED_DIR}/ca_lens_0_4.dxil" "${CMAKE_CURRENT_SOURCE_DIR}/quality_blur.hlsl"
    COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tools/bin2header.py" --input "${GENERATED_DIR}/ca_lens_0_4.dxil" --output "${GENERATED_DIR}/ca_lens_0_4.h" --symbol ca_lens_0_4_ps
    DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/quality_blur.hlsl" "${CMAKE_CURRENT_SOURCE_DIR}/tools/bin2header.py"
    VERBATIM
)
list(APPEND CA_LENS_HEADERS "${CA_LENS_0_4_HEADER}")
set(CA_LENS_0_4_HIGH_HEADER "${GENERATED_DIR}/ca_lens_0_4_high.h")
add_custom_command(
    OUTPUT "${CA_LENS_0_4_HIGH_HEADER}"
    COMMAND "${CMAKE_COMMAND}" -E make_directory "${GENERATED_DIR}"
    COMMAND "${DXC_EXECUTABLE}" -nologo -E main -T ps_6_0 -O3 -Ges -D CA_STRENGTH=0 -D LENS_STRENGTH=100 -D BLUR_TAPS=16 -Fo "${GENERATED_DIR}/ca_lens_0_4_high.dxil" "${CMAKE_CURRENT_SOURCE_DIR}/quality_blur.hlsl"
    COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tools/bin2header.py" --input "${GENERATED_DIR}/ca_lens_0_4_high.dxil" --output "${GENERATED_DIR}/ca_lens_0_4_high.h" --symbol ca_lens_0_4_high_ps
    DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/quality_blur.hlsl" "${CMAKE_CURRENT_SOURCE_DIR}/tools/bin2header.py"
    VERBATIM
)
list(APPEND CA_LENS_HEADERS "${CA_LENS_0_4_HIGH_HEADER}")
set(CA_LENS_1_0_HEADER "${GENERATED_DIR}/ca_lens_1_0.h")
add_custom_command(
    OUTPUT "${CA_LENS_1_0_HEADER}"
    COMMAND "${CMAKE_COMMAND}" -E make_directory "${GENERATED_DIR}"
    COMMAND "${DXC_EXECUTABLE}" -nologo -E main -T ps_6_0 -O3 -Ges -D CA_STRENGTH=25 -D LENS_STRENGTH=0 -Fo "${GENERATED_DIR}/ca_lens_1_0.dxil" "${CMAKE_CURRENT_SOURCE_DIR}/quality_blur.hlsl"
    COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tools/bin2header.py" --input "${GENERATED_DIR}/ca_lens_1_0.dxil" --output "${GENERATED_DIR}/ca_lens_1_0.h" --symbol ca_lens_1_0_ps
    DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/quality_blur.hlsl" "${CMAKE_CURRENT_SOURCE_DIR}/tools/bin2header.py"
    VERBATIM
)
list(APPEND CA_LENS_HEADERS "${CA_LENS_1_0_HEADER}")
set(CA_LENS_1_0_HIGH_HEADER "${GENERATED_DIR}/ca_lens_1_0_high.h")
add_custom_command(
    OUTPUT "${CA_LENS_1_0_HIGH_HEADER}"
    COMMAND "${CMAKE_COMMAND}" -E make_directory "${GENERATED_DIR}"
    COMMAND "${DXC_EXECUTABLE}" -nologo -E main -T ps_6_0 -O3 -Ges -D CA_STRENGTH=25 -D LENS_STRENGTH=0 -D BLUR_TAPS=16 -Fo "${GENERATED_DIR}/ca_lens_1_0_high.dxil" "${CMAKE_CURRENT_SOURCE_DIR}/quality_blur.hlsl"
    COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tools/bin2header.py" --input "${GENERATED_DIR}/ca_lens_1_0_high.dxil" --output "${GENERATED_DIR}/ca_lens_1_0_high.h" --symbol ca_lens_1_0_high_ps
    DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/quality_blur.hlsl" "${CMAKE_CURRENT_SOURCE_DIR}/tools/bin2header.py"
    VERBATIM
)
list(APPEND CA_LENS_HEADERS "${CA_LENS_1_0_HIGH_HEADER}")
set(CA_LENS_1_1_HEADER "${GENERATED_DIR}/ca_lens_1_1.h")
add_custom_command(
    OUTPUT "${CA_LENS_1_1_HEADER}"
    COMMAND "${CMAKE_COMMAND}" -E make_directory "${GENERATED_DIR}"
    COMMAND "${DXC_EXECUTABLE}" -nologo -E main -T ps_6_0 -O3 -Ges -D CA_STRENGTH=25 -D LENS_STRENGTH=25 -Fo "${GENERATED_DIR}/ca_lens_1_1.dxil" "${CMAKE_CURRENT_SOURCE_DIR}/quality_blur.hlsl"
    COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tools/bin2header.py" --input "${GENERATED_DIR}/ca_lens_1_1.dxil" --output "${GENERATED_DIR}/ca_lens_1_1.h" --symbol ca_lens_1_1_ps
    DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/quality_blur.hlsl" "${CMAKE_CURRENT_SOURCE_DIR}/tools/bin2header.py"
    VERBATIM
)
list(APPEND CA_LENS_HEADERS "${CA_LENS_1_1_HEADER}")
set(CA_LENS_1_1_HIGH_HEADER "${GENERATED_DIR}/ca_lens_1_1_high.h")
add_custom_command(
    OUTPUT "${CA_LENS_1_1_HIGH_HEADER}"
    COMMAND "${CMAKE_COMMAND}" -E make_directory "${GENERATED_DIR}"
    COMMAND "${DXC_EXECUTABLE}" -nologo -E main -T ps_6_0 -O3 -Ges -D CA_STRENGTH=25 -D LENS_STRENGTH=25 -D BLUR_TAPS=16 -Fo "${GENERATED_DIR}/ca_lens_1_1_high.dxil" "${CMAKE_CURRENT_SOURCE_DIR}/quality_blur.hlsl"
    COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tools/bin2header.py" --input "${GENERATED_DIR}/ca_lens_1_1_high.dxil" --output "${GENERATED_DIR}/ca_lens_1_1_high.h" --symbol ca_lens_1_1_high_ps
    DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/quality_blur.hlsl" "${CMAKE_CURRENT_SOURCE_DIR}/tools/bin2header.py"
    VERBATIM
)
list(APPEND CA_LENS_HEADERS "${CA_LENS_1_1_HIGH_HEADER}")
set(CA_LENS_1_2_HEADER "${GENERATED_DIR}/ca_lens_1_2.h")
add_custom_command(
    OUTPUT "${CA_LENS_1_2_HEADER}"
    COMMAND "${CMAKE_COMMAND}" -E make_directory "${GENERATED_DIR}"
    COMMAND "${DXC_EXECUTABLE}" -nologo -E main -T ps_6_0 -O3 -Ges -D CA_STRENGTH=25 -D LENS_STRENGTH=50 -Fo "${GENERATED_DIR}/ca_lens_1_2.dxil" "${CMAKE_CURRENT_SOURCE_DIR}/quality_blur.hlsl"
    COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tools/bin2header.py" --input "${GENERATED_DIR}/ca_lens_1_2.dxil" --output "${GENERATED_DIR}/ca_lens_1_2.h" --symbol ca_lens_1_2_ps
    DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/quality_blur.hlsl" "${CMAKE_CURRENT_SOURCE_DIR}/tools/bin2header.py"
    VERBATIM
)
list(APPEND CA_LENS_HEADERS "${CA_LENS_1_2_HEADER}")
set(CA_LENS_1_2_HIGH_HEADER "${GENERATED_DIR}/ca_lens_1_2_high.h")
add_custom_command(
    OUTPUT "${CA_LENS_1_2_HIGH_HEADER}"
    COMMAND "${CMAKE_COMMAND}" -E make_directory "${GENERATED_DIR}"
    COMMAND "${DXC_EXECUTABLE}" -nologo -E main -T ps_6_0 -O3 -Ges -D CA_STRENGTH=25 -D LENS_STRENGTH=50 -D BLUR_TAPS=16 -Fo "${GENERATED_DIR}/ca_lens_1_2_high.dxil" "${CMAKE_CURRENT_SOURCE_DIR}/quality_blur.hlsl"
    COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tools/bin2header.py" --input "${GENERATED_DIR}/ca_lens_1_2_high.dxil" --output "${GENERATED_DIR}/ca_lens_1_2_high.h" --symbol ca_lens_1_2_high_ps
    DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/quality_blur.hlsl" "${CMAKE_CURRENT_SOURCE_DIR}/tools/bin2header.py"
    VERBATIM
)
list(APPEND CA_LENS_HEADERS "${CA_LENS_1_2_HIGH_HEADER}")
set(CA_LENS_1_3_HEADER "${GENERATED_DIR}/ca_lens_1_3.h")
add_custom_command(
    OUTPUT "${CA_LENS_1_3_HEADER}"
    COMMAND "${CMAKE_COMMAND}" -E make_directory "${GENERATED_DIR}"
    COMMAND "${DXC_EXECUTABLE}" -nologo -E main -T ps_6_0 -O3 -Ges -D CA_STRENGTH=25 -D LENS_STRENGTH=75 -Fo "${GENERATED_DIR}/ca_lens_1_3.dxil" "${CMAKE_CURRENT_SOURCE_DIR}/quality_blur.hlsl"
    COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tools/bin2header.py" --input "${GENERATED_DIR}/ca_lens_1_3.dxil" --output "${GENERATED_DIR}/ca_lens_1_3.h" --symbol ca_lens_1_3_ps
    DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/quality_blur.hlsl" "${CMAKE_CURRENT_SOURCE_DIR}/tools/bin2header.py"
    VERBATIM
)
list(APPEND CA_LENS_HEADERS "${CA_LENS_1_3_HEADER}")
set(CA_LENS_1_3_HIGH_HEADER "${GENERATED_DIR}/ca_lens_1_3_high.h")
add_custom_command(
    OUTPUT "${CA_LENS_1_3_HIGH_HEADER}"
    COMMAND "${CMAKE_COMMAND}" -E make_directory "${GENERATED_DIR}"
    COMMAND "${DXC_EXECUTABLE}" -nologo -E main -T ps_6_0 -O3 -Ges -D CA_STRENGTH=25 -D LENS_STRENGTH=75 -D BLUR_TAPS=16 -Fo "${GENERATED_DIR}/ca_lens_1_3_high.dxil" "${CMAKE_CURRENT_SOURCE_DIR}/quality_blur.hlsl"
    COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tools/bin2header.py" --input "${GENERATED_DIR}/ca_lens_1_3_high.dxil" --output "${GENERATED_DIR}/ca_lens_1_3_high.h" --symbol ca_lens_1_3_high_ps
    DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/quality_blur.hlsl" "${CMAKE_CURRENT_SOURCE_DIR}/tools/bin2header.py"
    VERBATIM
)
list(APPEND CA_LENS_HEADERS "${CA_LENS_1_3_HIGH_HEADER}")
set(CA_LENS_1_4_HEADER "${GENERATED_DIR}/ca_lens_1_4.h")
add_custom_command(
    OUTPUT "${CA_LENS_1_4_HEADER}"
    COMMAND "${CMAKE_COMMAND}" -E make_directory "${GENERATED_DIR}"
    COMMAND "${DXC_EXECUTABLE}" -nologo -E main -T ps_6_0 -O3 -Ges -D CA_STRENGTH=25 -D LENS_STRENGTH=100 -Fo "${GENERATED_DIR}/ca_lens_1_4.dxil" "${CMAKE_CURRENT_SOURCE_DIR}/quality_blur.hlsl"
    COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tools/bin2header.py" --input "${GENERATED_DIR}/ca_lens_1_4.dxil" --output "${GENERATED_DIR}/ca_lens_1_4.h" --symbol ca_lens_1_4_ps
    DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/quality_blur.hlsl" "${CMAKE_CURRENT_SOURCE_DIR}/tools/bin2header.py"
    VERBATIM
)
list(APPEND CA_LENS_HEADERS "${CA_LENS_1_4_HEADER}")
set(CA_LENS_1_4_HIGH_HEADER "${GENERATED_DIR}/ca_lens_1_4_high.h")
add_custom_command(
    OUTPUT "${CA_LENS_1_4_HIGH_HEADER}"
    COMMAND "${CMAKE_COMMAND}" -E make_directory "${GENERATED_DIR}"
    COMMAND "${DXC_EXECUTABLE}" -nologo -E main -T ps_6_0 -O3 -Ges -D CA_STRENGTH=25 -D LENS_STRENGTH=100 -D BLUR_TAPS=16 -Fo "${GENERATED_DIR}/ca_lens_1_4_high.dxil" "${CMAKE_CURRENT_SOURCE_DIR}/quality_blur.hlsl"
    COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tools/bin2header.py" --input "${GENERATED_DIR}/ca_lens_1_4_high.dxil" --output "${GENERATED_DIR}/ca_lens_1_4_high.h" --symbol ca_lens_1_4_high_ps
    DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/quality_blur.hlsl" "${CMAKE_CURRENT_SOURCE_DIR}/tools/bin2header.py"
    VERBATIM
)
list(APPEND CA_LENS_HEADERS "${CA_LENS_1_4_HIGH_HEADER}")
set(CA_LENS_2_0_HEADER "${GENERATED_DIR}/ca_lens_2_0.h")
add_custom_command(
    OUTPUT "${CA_LENS_2_0_HEADER}"
    COMMAND "${CMAKE_COMMAND}" -E make_directory "${GENERATED_DIR}"
    COMMAND "${DXC_EXECUTABLE}" -nologo -E main -T ps_6_0 -O3 -Ges -D CA_STRENGTH=50 -D LENS_STRENGTH=0 -Fo "${GENERATED_DIR}/ca_lens_2_0.dxil" "${CMAKE_CURRENT_SOURCE_DIR}/quality_blur.hlsl"
    COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tools/bin2header.py" --input "${GENERATED_DIR}/ca_lens_2_0.dxil" --output "${GENERATED_DIR}/ca_lens_2_0.h" --symbol ca_lens_2_0_ps
    DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/quality_blur.hlsl" "${CMAKE_CURRENT_SOURCE_DIR}/tools/bin2header.py"
    VERBATIM
)
list(APPEND CA_LENS_HEADERS "${CA_LENS_2_0_HEADER}")
set(CA_LENS_2_0_HIGH_HEADER "${GENERATED_DIR}/ca_lens_2_0_high.h")
add_custom_command(
    OUTPUT "${CA_LENS_2_0_HIGH_HEADER}"
    COMMAND "${CMAKE_COMMAND}" -E make_directory "${GENERATED_DIR}"
    COMMAND "${DXC_EXECUTABLE}" -nologo -E main -T ps_6_0 -O3 -Ges -D CA_STRENGTH=50 -D LENS_STRENGTH=0 -D BLUR_TAPS=16 -Fo "${GENERATED_DIR}/ca_lens_2_0_high.dxil" "${CMAKE_CURRENT_SOURCE_DIR}/quality_blur.hlsl"
    COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tools/bin2header.py" --input "${GENERATED_DIR}/ca_lens_2_0_high.dxil" --output "${GENERATED_DIR}/ca_lens_2_0_high.h" --symbol ca_lens_2_0_high_ps
    DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/quality_blur.hlsl" "${CMAKE_CURRENT_SOURCE_DIR}/tools/bin2header.py"
    VERBATIM
)
list(APPEND CA_LENS_HEADERS "${CA_LENS_2_0_HIGH_HEADER}")
set(CA_LENS_2_1_HEADER "${GENERATED_DIR}/ca_lens_2_1.h")
add_custom_command(
    OUTPUT "${CA_LENS_2_1_HEADER}"
    COMMAND "${CMAKE_COMMAND}" -E make_directory "${GENERATED_DIR}"
    COMMAND "${DXC_EXECUTABLE}" -nologo -E main -T ps_6_0 -O3 -Ges -D CA_STRENGTH=50 -D LENS_STRENGTH=25 -Fo "${GENERATED_DIR}/ca_lens_2_1.dxil" "${CMAKE_CURRENT_SOURCE_DIR}/quality_blur.hlsl"
    COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tools/bin2header.py" --input "${GENERATED_DIR}/ca_lens_2_1.dxil" --output "${GENERATED_DIR}/ca_lens_2_1.h" --symbol ca_lens_2_1_ps
    DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/quality_blur.hlsl" "${CMAKE_CURRENT_SOURCE_DIR}/tools/bin2header.py"
    VERBATIM
)
list(APPEND CA_LENS_HEADERS "${CA_LENS_2_1_HEADER}")
set(CA_LENS_2_1_HIGH_HEADER "${GENERATED_DIR}/ca_lens_2_1_high.h")
add_custom_command(
    OUTPUT "${CA_LENS_2_1_HIGH_HEADER}"
    COMMAND "${CMAKE_COMMAND}" -E make_directory "${GENERATED_DIR}"
    COMMAND "${DXC_EXECUTABLE}" -nologo -E main -T ps_6_0 -O3 -Ges -D CA_STRENGTH=50 -D LENS_STRENGTH=25 -D BLUR_TAPS=16 -Fo "${GENERATED_DIR}/ca_lens_2_1_high.dxil" "${CMAKE_CURRENT_SOURCE_DIR}/quality_blur.hlsl"
    COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tools/bin2header.py" --input "${GENERATED_DIR}/ca_lens_2_1_high.dxil" --output "${GENERATED_DIR}/ca_lens_2_1_high.h" --symbol ca_lens_2_1_high_ps
    DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/quality_blur.hlsl" "${CMAKE_CURRENT_SOURCE_DIR}/tools/bin2header.py"
    VERBATIM
)
list(APPEND CA_LENS_HEADERS "${CA_LENS_2_1_HIGH_HEADER}")
set(CA_LENS_2_2_HEADER "${GENERATED_DIR}/ca_lens_2_2.h")
add_custom_command(
    OUTPUT "${CA_LENS_2_2_HEADER}"
    COMMAND "${CMAKE_COMMAND}" -E make_directory "${GENERATED_DIR}"
    COMMAND "${DXC_EXECUTABLE}" -nologo -E main -T ps_6_0 -O3 -Ges -D CA_STRENGTH=50 -D LENS_STRENGTH=50 -Fo "${GENERATED_DIR}/ca_lens_2_2.dxil" "${CMAKE_CURRENT_SOURCE_DIR}/quality_blur.hlsl"
    COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tools/bin2header.py" --input "${GENERATED_DIR}/ca_lens_2_2.dxil" --output "${GENERATED_DIR}/ca_lens_2_2.h" --symbol ca_lens_2_2_ps
    DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/quality_blur.hlsl" "${CMAKE_CURRENT_SOURCE_DIR}/tools/bin2header.py"
    VERBATIM
)
list(APPEND CA_LENS_HEADERS "${CA_LENS_2_2_HEADER}")
set(CA_LENS_2_2_HIGH_HEADER "${GENERATED_DIR}/ca_lens_2_2_high.h")
add_custom_command(
    OUTPUT "${CA_LENS_2_2_HIGH_HEADER}"
    COMMAND "${CMAKE_COMMAND}" -E make_directory "${GENERATED_DIR}"
    COMMAND "${DXC_EXECUTABLE}" -nologo -E main -T ps_6_0 -O3 -Ges -D CA_STRENGTH=50 -D LENS_STRENGTH=50 -D BLUR_TAPS=16 -Fo "${GENERATED_DIR}/ca_lens_2_2_high.dxil" "${CMAKE_CURRENT_SOURCE_DIR}/quality_blur.hlsl"
    COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tools/bin2header.py" --input "${GENERATED_DIR}/ca_lens_2_2_high.dxil" --output "${GENERATED_DIR}/ca_lens_2_2_high.h" --symbol ca_lens_2_2_high_ps
    DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/quality_blur.hlsl" "${CMAKE_CURRENT_SOURCE_DIR}/tools/bin2header.py"
    VERBATIM
)
list(APPEND CA_LENS_HEADERS "${CA_LENS_2_2_HIGH_HEADER}")
set(CA_LENS_2_3_HEADER "${GENERATED_DIR}/ca_lens_2_3.h")
add_custom_command(
    OUTPUT "${CA_LENS_2_3_HEADER}"
    COMMAND "${CMAKE_COMMAND}" -E make_directory "${GENERATED_DIR}"
    COMMAND "${DXC_EXECUTABLE}" -nologo -E main -T ps_6_0 -O3 -Ges -D CA_STRENGTH=50 -D LENS_STRENGTH=75 -Fo "${GENERATED_DIR}/ca_lens_2_3.dxil" "${CMAKE_CURRENT_SOURCE_DIR}/quality_blur.hlsl"
    COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tools/bin2header.py" --input "${GENERATED_DIR}/ca_lens_2_3.dxil" --output "${GENERATED_DIR}/ca_lens_2_3.h" --symbol ca_lens_2_3_ps
    DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/quality_blur.hlsl" "${CMAKE_CURRENT_SOURCE_DIR}/tools/bin2header.py"
    VERBATIM
)
list(APPEND CA_LENS_HEADERS "${CA_LENS_2_3_HEADER}")
set(CA_LENS_2_3_HIGH_HEADER "${GENERATED_DIR}/ca_lens_2_3_high.h")
add_custom_command(
    OUTPUT "${CA_LENS_2_3_HIGH_HEADER}"
    COMMAND "${CMAKE_COMMAND}" -E make_directory "${GENERATED_DIR}"
    COMMAND "${DXC_EXECUTABLE}" -nologo -E main -T ps_6_0 -O3 -Ges -D CA_STRENGTH=50 -D LENS_STRENGTH=75 -D BLUR_TAPS=16 -Fo "${GENERATED_DIR}/ca_lens_2_3_high.dxil" "${CMAKE_CURRENT_SOURCE_DIR}/quality_blur.hlsl"
    COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tools/bin2header.py" --input "${GENERATED_DIR}/ca_lens_2_3_high.dxil" --output "${GENERATED_DIR}/ca_lens_2_3_high.h" --symbol ca_lens_2_3_high_ps
    DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/quality_blur.hlsl" "${CMAKE_CURRENT_SOURCE_DIR}/tools/bin2header.py"
    VERBATIM
)
list(APPEND CA_LENS_HEADERS "${CA_LENS_2_3_HIGH_HEADER}")
set(CA_LENS_2_4_HEADER "${GENERATED_DIR}/ca_lens_2_4.h")
add_custom_command(
    OUTPUT "${CA_LENS_2_4_HEADER}"
    COMMAND "${CMAKE_COMMAND}" -E make_directory "${GENERATED_DIR}"
    COMMAND "${DXC_EXECUTABLE}" -nologo -E main -T ps_6_0 -O3 -Ges -D CA_STRENGTH=50 -D LENS_STRENGTH=100 -Fo "${GENERATED_DIR}/ca_lens_2_4.dxil" "${CMAKE_CURRENT_SOURCE_DIR}/quality_blur.hlsl"
    COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tools/bin2header.py" --input "${GENERATED_DIR}/ca_lens_2_4.dxil" --output "${GENERATED_DIR}/ca_lens_2_4.h" --symbol ca_lens_2_4_ps
    DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/quality_blur.hlsl" "${CMAKE_CURRENT_SOURCE_DIR}/tools/bin2header.py"
    VERBATIM
)
list(APPEND CA_LENS_HEADERS "${CA_LENS_2_4_HEADER}")
set(CA_LENS_2_4_HIGH_HEADER "${GENERATED_DIR}/ca_lens_2_4_high.h")
add_custom_command(
    OUTPUT "${CA_LENS_2_4_HIGH_HEADER}"
    COMMAND "${CMAKE_COMMAND}" -E make_directory "${GENERATED_DIR}"
    COMMAND "${DXC_EXECUTABLE}" -nologo -E main -T ps_6_0 -O3 -Ges -D CA_STRENGTH=50 -D LENS_STRENGTH=100 -D BLUR_TAPS=16 -Fo "${GENERATED_DIR}/ca_lens_2_4_high.dxil" "${CMAKE_CURRENT_SOURCE_DIR}/quality_blur.hlsl"
    COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tools/bin2header.py" --input "${GENERATED_DIR}/ca_lens_2_4_high.dxil" --output "${GENERATED_DIR}/ca_lens_2_4_high.h" --symbol ca_lens_2_4_high_ps
    DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/quality_blur.hlsl" "${CMAKE_CURRENT_SOURCE_DIR}/tools/bin2header.py"
    VERBATIM
)
list(APPEND CA_LENS_HEADERS "${CA_LENS_2_4_HIGH_HEADER}")
set(CA_LENS_3_0_HEADER "${GENERATED_DIR}/ca_lens_3_0.h")
add_custom_command(
    OUTPUT "${CA_LENS_3_0_HEADER}"
    COMMAND "${CMAKE_COMMAND}" -E make_directory "${GENERATED_DIR}"
    COMMAND "${DXC_EXECUTABLE}" -nologo -E main -T ps_6_0 -O3 -Ges -D CA_STRENGTH=75 -D LENS_STRENGTH=0 -Fo "${GENERATED_DIR}/ca_lens_3_0.dxil" "${CMAKE_CURRENT_SOURCE_DIR}/quality_blur.hlsl"
    COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tools/bin2header.py" --input "${GENERATED_DIR}/ca_lens_3_0.dxil" --output "${GENERATED_DIR}/ca_lens_3_0.h" --symbol ca_lens_3_0_ps
    DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/quality_blur.hlsl" "${CMAKE_CURRENT_SOURCE_DIR}/tools/bin2header.py"
    VERBATIM
)
list(APPEND CA_LENS_HEADERS "${CA_LENS_3_0_HEADER}")
set(CA_LENS_3_0_HIGH_HEADER "${GENERATED_DIR}/ca_lens_3_0_high.h")
add_custom_command(
    OUTPUT "${CA_LENS_3_0_HIGH_HEADER}"
    COMMAND "${CMAKE_COMMAND}" -E make_directory "${GENERATED_DIR}"
    COMMAND "${DXC_EXECUTABLE}" -nologo -E main -T ps_6_0 -O3 -Ges -D CA_STRENGTH=75 -D LENS_STRENGTH=0 -D BLUR_TAPS=16 -Fo "${GENERATED_DIR}/ca_lens_3_0_high.dxil" "${CMAKE_CURRENT_SOURCE_DIR}/quality_blur.hlsl"
    COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tools/bin2header.py" --input "${GENERATED_DIR}/ca_lens_3_0_high.dxil" --output "${GENERATED_DIR}/ca_lens_3_0_high.h" --symbol ca_lens_3_0_high_ps
    DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/quality_blur.hlsl" "${CMAKE_CURRENT_SOURCE_DIR}/tools/bin2header.py"
    VERBATIM
)
list(APPEND CA_LENS_HEADERS "${CA_LENS_3_0_HIGH_HEADER}")
set(CA_LENS_3_1_HEADER "${GENERATED_DIR}/ca_lens_3_1.h")
add_custom_command(
    OUTPUT "${CA_LENS_3_1_HEADER}"
    COMMAND "${CMAKE_COMMAND}" -E make_directory "${GENERATED_DIR}"
    COMMAND "${DXC_EXECUTABLE}" -nologo -E main -T ps_6_0 -O3 -Ges -D CA_STRENGTH=75 -D LENS_STRENGTH=25 -Fo "${GENERATED_DIR}/ca_lens_3_1.dxil" "${CMAKE_CURRENT_SOURCE_DIR}/quality_blur.hlsl"
    COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tools/bin2header.py" --input "${GENERATED_DIR}/ca_lens_3_1.dxil" --output "${GENERATED_DIR}/ca_lens_3_1.h" --symbol ca_lens_3_1_ps
    DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/quality_blur.hlsl" "${CMAKE_CURRENT_SOURCE_DIR}/tools/bin2header.py"
    VERBATIM
)
list(APPEND CA_LENS_HEADERS "${CA_LENS_3_1_HEADER}")
set(CA_LENS_3_1_HIGH_HEADER "${GENERATED_DIR}/ca_lens_3_1_high.h")
add_custom_command(
    OUTPUT "${CA_LENS_3_1_HIGH_HEADER}"
    COMMAND "${CMAKE_COMMAND}" -E make_directory "${GENERATED_DIR}"
    COMMAND "${DXC_EXECUTABLE}" -nologo -E main -T ps_6_0 -O3 -Ges -D CA_STRENGTH=75 -D LENS_STRENGTH=25 -D BLUR_TAPS=16 -Fo "${GENERATED_DIR}/ca_lens_3_1_high.dxil" "${CMAKE_CURRENT_SOURCE_DIR}/quality_blur.hlsl"
    COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tools/bin2header.py" --input "${GENERATED_DIR}/ca_lens_3_1_high.dxil" --output "${GENERATED_DIR}/ca_lens_3_1_high.h" --symbol ca_lens_3_1_high_ps
    DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/quality_blur.hlsl" "${CMAKE_CURRENT_SOURCE_DIR}/tools/bin2header.py"
    VERBATIM
)
list(APPEND CA_LENS_HEADERS "${CA_LENS_3_1_HIGH_HEADER}")
set(CA_LENS_3_2_HEADER "${GENERATED_DIR}/ca_lens_3_2.h")
add_custom_command(
    OUTPUT "${CA_LENS_3_2_HEADER}"
    COMMAND "${CMAKE_COMMAND}" -E make_directory "${GENERATED_DIR}"
    COMMAND "${DXC_EXECUTABLE}" -nologo -E main -T ps_6_0 -O3 -Ges -D CA_STRENGTH=75 -D LENS_STRENGTH=50 -Fo "${GENERATED_DIR}/ca_lens_3_2.dxil" "${CMAKE_CURRENT_SOURCE_DIR}/quality_blur.hlsl"
    COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tools/bin2header.py" --input "${GENERATED_DIR}/ca_lens_3_2.dxil" --output "${GENERATED_DIR}/ca_lens_3_2.h" --symbol ca_lens_3_2_ps
    DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/quality_blur.hlsl" "${CMAKE_CURRENT_SOURCE_DIR}/tools/bin2header.py"
    VERBATIM
)
list(APPEND CA_LENS_HEADERS "${CA_LENS_3_2_HEADER}")
set(CA_LENS_3_2_HIGH_HEADER "${GENERATED_DIR}/ca_lens_3_2_high.h")
add_custom_command(
    OUTPUT "${CA_LENS_3_2_HIGH_HEADER}"
    COMMAND "${CMAKE_COMMAND}" -E make_directory "${GENERATED_DIR}"
    COMMAND "${DXC_EXECUTABLE}" -nologo -E main -T ps_6_0 -O3 -Ges -D CA_STRENGTH=75 -D LENS_STRENGTH=50 -D BLUR_TAPS=16 -Fo "${GENERATED_DIR}/ca_lens_3_2_high.dxil" "${CMAKE_CURRENT_SOURCE_DIR}/quality_blur.hlsl"
    COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tools/bin2header.py" --input "${GENERATED_DIR}/ca_lens_3_2_high.dxil" --output "${GENERATED_DIR}/ca_lens_3_2_high.h" --symbol ca_lens_3_2_high_ps
    DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/quality_blur.hlsl" "${CMAKE_CURRENT_SOURCE_DIR}/tools/bin2header.py"
    VERBATIM
)
list(APPEND CA_LENS_HEADERS "${CA_LENS_3_2_HIGH_HEADER}")
set(CA_LENS_3_3_HEADER "${GENERATED_DIR}/ca_lens_3_3.h")
add_custom_command(
    OUTPUT "${CA_LENS_3_3_HEADER}"
    COMMAND "${CMAKE_COMMAND}" -E make_directory "${GENERATED_DIR}"
    COMMAND "${DXC_EXECUTABLE}" -nologo -E main -T ps_6_0 -O3 -Ges -D CA_STRENGTH=75 -D LENS_STRENGTH=75 -Fo "${GENERATED_DIR}/ca_lens_3_3.dxil" "${CMAKE_CURRENT_SOURCE_DIR}/quality_blur.hlsl"
    COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tools/bin2header.py" --input "${GENERATED_DIR}/ca_lens_3_3.dxil" --output "${GENERATED_DIR}/ca_lens_3_3.h" --symbol ca_lens_3_3_ps
    DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/quality_blur.hlsl" "${CMAKE_CURRENT_SOURCE_DIR}/tools/bin2header.py"
    VERBATIM
)
list(APPEND CA_LENS_HEADERS "${CA_LENS_3_3_HEADER}")
set(CA_LENS_3_3_HIGH_HEADER "${GENERATED_DIR}/ca_lens_3_3_high.h")
add_custom_command(
    OUTPUT "${CA_LENS_3_3_HIGH_HEADER}"
    COMMAND "${CMAKE_COMMAND}" -E make_directory "${GENERATED_DIR}"
    COMMAND "${DXC_EXECUTABLE}" -nologo -E main -T ps_6_0 -O3 -Ges -D CA_STRENGTH=75 -D LENS_STRENGTH=75 -D BLUR_TAPS=16 -Fo "${GENERATED_DIR}/ca_lens_3_3_high.dxil" "${CMAKE_CURRENT_SOURCE_DIR}/quality_blur.hlsl"
    COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tools/bin2header.py" --input "${GENERATED_DIR}/ca_lens_3_3_high.dxil" --output "${GENERATED_DIR}/ca_lens_3_3_high.h" --symbol ca_lens_3_3_high_ps
    DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/quality_blur.hlsl" "${CMAKE_CURRENT_SOURCE_DIR}/tools/bin2header.py"
    VERBATIM
)
list(APPEND CA_LENS_HEADERS "${CA_LENS_3_3_HIGH_HEADER}")
set(CA_LENS_3_4_HEADER "${GENERATED_DIR}/ca_lens_3_4.h")
add_custom_command(
    OUTPUT "${CA_LENS_3_4_HEADER}"
    COMMAND "${CMAKE_COMMAND}" -E make_directory "${GENERATED_DIR}"
    COMMAND "${DXC_EXECUTABLE}" -nologo -E main -T ps_6_0 -O3 -Ges -D CA_STRENGTH=75 -D LENS_STRENGTH=100 -Fo "${GENERATED_DIR}/ca_lens_3_4.dxil" "${CMAKE_CURRENT_SOURCE_DIR}/quality_blur.hlsl"
    COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tools/bin2header.py" --input "${GENERATED_DIR}/ca_lens_3_4.dxil" --output "${GENERATED_DIR}/ca_lens_3_4.h" --symbol ca_lens_3_4_ps
    DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/quality_blur.hlsl" "${CMAKE_CURRENT_SOURCE_DIR}/tools/bin2header.py"
    VERBATIM
)
list(APPEND CA_LENS_HEADERS "${CA_LENS_3_4_HEADER}")
set(CA_LENS_3_4_HIGH_HEADER "${GENERATED_DIR}/ca_lens_3_4_high.h")
add_custom_command(
    OUTPUT "${CA_LENS_3_4_HIGH_HEADER}"
    COMMAND "${CMAKE_COMMAND}" -E make_directory "${GENERATED_DIR}"
    COMMAND "${DXC_EXECUTABLE}" -nologo -E main -T ps_6_0 -O3 -Ges -D CA_STRENGTH=75 -D LENS_STRENGTH=100 -D BLUR_TAPS=16 -Fo "${GENERATED_DIR}/ca_lens_3_4_high.dxil" "${CMAKE_CURRENT_SOURCE_DIR}/quality_blur.hlsl"
    COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tools/bin2header.py" --input "${GENERATED_DIR}/ca_lens_3_4_high.dxil" --output "${GENERATED_DIR}/ca_lens_3_4_high.h" --symbol ca_lens_3_4_high_ps
    DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/quality_blur.hlsl" "${CMAKE_CURRENT_SOURCE_DIR}/tools/bin2header.py"
    VERBATIM
)
list(APPEND CA_LENS_HEADERS "${CA_LENS_3_4_HIGH_HEADER}")
set(CA_LENS_4_0_HEADER "${GENERATED_DIR}/ca_lens_4_0.h")
add_custom_command(
    OUTPUT "${CA_LENS_4_0_HEADER}"
    COMMAND "${CMAKE_COMMAND}" -E make_directory "${GENERATED_DIR}"
    COMMAND "${DXC_EXECUTABLE}" -nologo -E main -T ps_6_0 -O3 -Ges -D CA_STRENGTH=100 -D LENS_STRENGTH=0 -Fo "${GENERATED_DIR}/ca_lens_4_0.dxil" "${CMAKE_CURRENT_SOURCE_DIR}/quality_blur.hlsl"
    COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tools/bin2header.py" --input "${GENERATED_DIR}/ca_lens_4_0.dxil" --output "${GENERATED_DIR}/ca_lens_4_0.h" --symbol ca_lens_4_0_ps
    DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/quality_blur.hlsl" "${CMAKE_CURRENT_SOURCE_DIR}/tools/bin2header.py"
    VERBATIM
)
list(APPEND CA_LENS_HEADERS "${CA_LENS_4_0_HEADER}")
set(CA_LENS_4_0_HIGH_HEADER "${GENERATED_DIR}/ca_lens_4_0_high.h")
add_custom_command(
    OUTPUT "${CA_LENS_4_0_HIGH_HEADER}"
    COMMAND "${CMAKE_COMMAND}" -E make_directory "${GENERATED_DIR}"
    COMMAND "${DXC_EXECUTABLE}" -nologo -E main -T ps_6_0 -O3 -Ges -D CA_STRENGTH=100 -D LENS_STRENGTH=0 -D BLUR_TAPS=16 -Fo "${GENERATED_DIR}/ca_lens_4_0_high.dxil" "${CMAKE_CURRENT_SOURCE_DIR}/quality_blur.hlsl"
    COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tools/bin2header.py" --input "${GENERATED_DIR}/ca_lens_4_0_high.dxil" --output "${GENERATED_DIR}/ca_lens_4_0_high.h" --symbol ca_lens_4_0_high_ps
    DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/quality_blur.hlsl" "${CMAKE_CURRENT_SOURCE_DIR}/tools/bin2header.py"
    VERBATIM
)
list(APPEND CA_LENS_HEADERS "${CA_LENS_4_0_HIGH_HEADER}")
set(CA_LENS_4_1_HEADER "${GENERATED_DIR}/ca_lens_4_1.h")
add_custom_command(
    OUTPUT "${CA_LENS_4_1_HEADER}"
    COMMAND "${CMAKE_COMMAND}" -E make_directory "${GENERATED_DIR}"
    COMMAND "${DXC_EXECUTABLE}" -nologo -E main -T ps_6_0 -O3 -Ges -D CA_STRENGTH=100 -D LENS_STRENGTH=25 -Fo "${GENERATED_DIR}/ca_lens_4_1.dxil" "${CMAKE_CURRENT_SOURCE_DIR}/quality_blur.hlsl"
    COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tools/bin2header.py" --input "${GENERATED_DIR}/ca_lens_4_1.dxil" --output "${GENERATED_DIR}/ca_lens_4_1.h" --symbol ca_lens_4_1_ps
    DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/quality_blur.hlsl" "${CMAKE_CURRENT_SOURCE_DIR}/tools/bin2header.py"
    VERBATIM
)
list(APPEND CA_LENS_HEADERS "${CA_LENS_4_1_HEADER}")
set(CA_LENS_4_1_HIGH_HEADER "${GENERATED_DIR}/ca_lens_4_1_high.h")
add_custom_command(
    OUTPUT "${CA_LENS_4_1_HIGH_HEADER}"
    COMMAND "${CMAKE_COMMAND}" -E make_directory "${GENERATED_DIR}"
    COMMAND "${DXC_EXECUTABLE}" -nologo -E main -T ps_6_0 -O3 -Ges -D CA_STRENGTH=100 -D LENS_STRENGTH=25 -D BLUR_TAPS=16 -Fo "${GENERATED_DIR}/ca_lens_4_1_high.dxil" "${CMAKE_CURRENT_SOURCE_DIR}/quality_blur.hlsl"
    COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tools/bin2header.py" --input "${GENERATED_DIR}/ca_lens_4_1_high.dxil" --output "${GENERATED_DIR}/ca_lens_4_1_high.h" --symbol ca_lens_4_1_high_ps
    DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/quality_blur.hlsl" "${CMAKE_CURRENT_SOURCE_DIR}/tools/bin2header.py"
    VERBATIM
)
list(APPEND CA_LENS_HEADERS "${CA_LENS_4_1_HIGH_HEADER}")
set(CA_LENS_4_2_HEADER "${GENERATED_DIR}/ca_lens_4_2.h")
add_custom_command(
    OUTPUT "${CA_LENS_4_2_HEADER}"
    COMMAND "${CMAKE_COMMAND}" -E make_directory "${GENERATED_DIR}"
    COMMAND "${DXC_EXECUTABLE}" -nologo -E main -T ps_6_0 -O3 -Ges -D CA_STRENGTH=100 -D LENS_STRENGTH=50 -Fo "${GENERATED_DIR}/ca_lens_4_2.dxil" "${CMAKE_CURRENT_SOURCE_DIR}/quality_blur.hlsl"
    COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tools/bin2header.py" --input "${GENERATED_DIR}/ca_lens_4_2.dxil" --output "${GENERATED_DIR}/ca_lens_4_2.h" --symbol ca_lens_4_2_ps
    DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/quality_blur.hlsl" "${CMAKE_CURRENT_SOURCE_DIR}/tools/bin2header.py"
    VERBATIM
)
list(APPEND CA_LENS_HEADERS "${CA_LENS_4_2_HEADER}")
set(CA_LENS_4_2_HIGH_HEADER "${GENERATED_DIR}/ca_lens_4_2_high.h")
add_custom_command(
    OUTPUT "${CA_LENS_4_2_HIGH_HEADER}"
    COMMAND "${CMAKE_COMMAND}" -E make_directory "${GENERATED_DIR}"
    COMMAND "${DXC_EXECUTABLE}" -nologo -E main -T ps_6_0 -O3 -Ges -D CA_STRENGTH=100 -D LENS_STRENGTH=50 -D BLUR_TAPS=16 -Fo "${GENERATED_DIR}/ca_lens_4_2_high.dxil" "${CMAKE_CURRENT_SOURCE_DIR}/quality_blur.hlsl"
    COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tools/bin2header.py" --input "${GENERATED_DIR}/ca_lens_4_2_high.dxil" --output "${GENERATED_DIR}/ca_lens_4_2_high.h" --symbol ca_lens_4_2_high_ps
    DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/quality_blur.hlsl" "${CMAKE_CURRENT_SOURCE_DIR}/tools/bin2header.py"
    VERBATIM
)
list(APPEND CA_LENS_HEADERS "${CA_LENS_4_2_HIGH_HEADER}")
set(CA_LENS_4_3_HEADER "${GENERATED_DIR}/ca_lens_4_3.h")
add_custom_command(
    OUTPUT "${CA_LENS_4_3_HEADER}"
    COMMAND "${CMAKE_COMMAND}" -E make_directory "${GENERATED_DIR}"
    COMMAND "${DXC_EXECUTABLE}" -nologo -E main -T ps_6_0 -O3 -Ges -D CA_STRENGTH=100 -D LENS_STRENGTH=75 -Fo "${GENERATED_DIR}/ca_lens_4_3.dxil" "${CMAKE_CURRENT_SOURCE_DIR}/quality_blur.hlsl"
    COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tools/bin2header.py" --input "${GENERATED_DIR}/ca_lens_4_3.dxil" --output "${GENERATED_DIR}/ca_lens_4_3.h" --symbol ca_lens_4_3_ps
    DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/quality_blur.hlsl" "${CMAKE_CURRENT_SOURCE_DIR}/tools/bin2header.py"
    VERBATIM
)
list(APPEND CA_LENS_HEADERS "${CA_LENS_4_3_HEADER}")
set(CA_LENS_4_3_HIGH_HEADER "${GENERATED_DIR}/ca_lens_4_3_high.h")
add_custom_command(
    OUTPUT "${CA_LENS_4_3_HIGH_HEADER}"
    COMMAND "${CMAKE_COMMAND}" -E make_directory "${GENERATED_DIR}"
    COMMAND "${DXC_EXECUTABLE}" -nologo -E main -T ps_6_0 -O3 -Ges -D CA_STRENGTH=100 -D LENS_STRENGTH=75 -D BLUR_TAPS=16 -Fo "${GENERATED_DIR}/ca_lens_4_3_high.dxil" "${CMAKE_CURRENT_SOURCE_DIR}/quality_blur.hlsl"
    COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tools/bin2header.py" --input "${GENERATED_DIR}/ca_lens_4_3_high.dxil" --output "${GENERATED_DIR}/ca_lens_4_3_high.h" --symbol ca_lens_4_3_high_ps
    DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/quality_blur.hlsl" "${CMAKE_CURRENT_SOURCE_DIR}/tools/bin2header.py"
    VERBATIM
)
list(APPEND CA_LENS_HEADERS "${CA_LENS_4_3_HIGH_HEADER}")
set(CA_LENS_4_4_HEADER "${GENERATED_DIR}/ca_lens_4_4.h")
add_custom_command(
    OUTPUT "${CA_LENS_4_4_HEADER}"
    COMMAND "${CMAKE_COMMAND}" -E make_directory "${GENERATED_DIR}"
    COMMAND "${DXC_EXECUTABLE}" -nologo -E main -T ps_6_0 -O3 -Ges -D CA_STRENGTH=100 -D LENS_STRENGTH=100 -Fo "${GENERATED_DIR}/ca_lens_4_4.dxil" "${CMAKE_CURRENT_SOURCE_DIR}/quality_blur.hlsl"
    COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tools/bin2header.py" --input "${GENERATED_DIR}/ca_lens_4_4.dxil" --output "${GENERATED_DIR}/ca_lens_4_4.h" --symbol ca_lens_4_4_ps
    DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/quality_blur.hlsl" "${CMAKE_CURRENT_SOURCE_DIR}/tools/bin2header.py"
    VERBATIM
)
list(APPEND CA_LENS_HEADERS "${CA_LENS_4_4_HEADER}")
set(CA_LENS_4_4_HIGH_HEADER "${GENERATED_DIR}/ca_lens_4_4_high.h")
add_custom_command(
    OUTPUT "${CA_LENS_4_4_HIGH_HEADER}"
    COMMAND "${CMAKE_COMMAND}" -E make_directory "${GENERATED_DIR}"
    COMMAND "${DXC_EXECUTABLE}" -nologo -E main -T ps_6_0 -O3 -Ges -D CA_STRENGTH=100 -D LENS_STRENGTH=100 -D BLUR_TAPS=16 -Fo "${GENERATED_DIR}/ca_lens_4_4_high.dxil" "${CMAKE_CURRENT_SOURCE_DIR}/quality_blur.hlsl"
    COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tools/bin2header.py" --input "${GENERATED_DIR}/ca_lens_4_4_high.dxil" --output "${GENERATED_DIR}/ca_lens_4_4_high.h" --symbol ca_lens_4_4_high_ps
    DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/quality_blur.hlsl" "${CMAKE_CURRENT_SOURCE_DIR}/tools/bin2header.py"
    VERBATIM
)
list(APPEND CA_LENS_HEADERS "${CA_LENS_4_4_HIGH_HEADER}")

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
    "${CA_LENS_HEADERS}"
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
