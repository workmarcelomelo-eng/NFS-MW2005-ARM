# NFS Most Wanted runtime (origin and licences: THIRD_PARTY_NOTICES.md).
#
#   Host unit tests (x86-64, fast):
#     cmake -S runtime -B build/host && cmake --build build/host && ctest --test-dir build/host --output-on-failure
#   aarch64 compile check of the runtime objects (no link: the lifted guest objects come in Task 5):
#     cmake -S runtime -B build/aarch64 -DCMAKE_TOOLCHAIN_FILE=$PWD/runtime/toolchain-aarch64.cmake \
#           -DNFSMW_BUILD_RUNTIME_OBJECTS=ON && cmake --build build/aarch64
#   The toolchain path must be absolute: a relative one is resolved against -S (runtime/), not the shell's directory.
#
# mojoshader is vendored under runtime/third_party/mojoshader (zlib licence, LICENSE.txt kept there; source
# revision unknown). The root /third_party/ git ignore rule does not cover it.
#
# Video driver: main.cpp sets SDL_VIDEODRIVER from NFS_VIDEO_DRIVER (default kmsdrm) unless SDL_VIDEODRIVER is
# already set. ROCKNIX runs with DISPLAYSERVER=wl, so Task 5 must test NFS_VIDEO_DRIVER=wayland as well.

cmake_minimum_required(VERSION 3.20)
project(NFSMW_RUNTIME C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

set(PORT_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/..")
set(COMMON_DIR "${CMAKE_CURRENT_SOURCE_DIR}/common")
set(GUEST_DIR "${CMAKE_CURRENT_SOURCE_DIR}/guest")
set(HOSTRT_DIR "${CMAKE_CURRENT_SOURCE_DIR}/hostrt")
set(SDK_DIR "${CMAKE_CURRENT_SOURCE_DIR}/sdk/include")
set(DXVK_NATIVE "${SDK_DIR}/dxvk/native")
set(MOJO_DIR "${CMAKE_CURRENT_SOURCE_DIR}/third_party/mojoshader")
option(NFSMW_BUILD_RUNTIME_OBJECTS "Compile the SDL/GLES runtime objects (aarch64 check)" OFF)

# --- Host-testable part: guest path resolution and the resolution/video-driver helpers -------------
add_library(nfsmw_common STATIC "${COMMON_DIR}/guest_path.cpp")
target_include_directories(nfsmw_common PUBLIC "${COMMON_DIR}")

if(NOT CMAKE_CROSSCOMPILING)
    enable_testing()
    foreach(t test_case_resolve test_resolution test_render_size test_stretch_rect test_relock_policy test_quick_play test_graphics_level test_settings_menu test_alpha_test_glsl test_present_pacer test_path_index test_discard_ring test_car_shadow test_car_unlit test_scene_scale test_steady_time test_stick_pointer test_world_map test_road_texture)
        add_executable(${t} "${PORT_ROOT}/tests/runtime/${t}.cpp")
        target_include_directories(${t} PRIVATE "${PORT_ROOT}/tests/runtime")
        target_link_libraries(${t} PRIVATE nfsmw_common)
        add_test(NAME ${t} COMMAND ${t})
    endforeach()

    # Gamepad to guest keys (runtime/sdl_gamepad.h); SDL headers only for the button and axis constants.
    add_executable(test_gamepad_map "${PORT_ROOT}/tests/runtime/test_gamepad_map.cpp")
    target_include_directories(test_gamepad_map PRIVATE "${PORT_ROOT}/tests/runtime" "${CMAKE_CURRENT_SOURCE_DIR}" "${SDK_DIR}/SDL2")
    add_test(NAME test_gamepad_map COMMAND test_gamepad_map)

    # The icon shown for each keyboard key of the game against the key its button sends.
    add_executable(test_button_icons "${PORT_ROOT}/tests/runtime/test_button_icons.cpp")
    target_include_directories(test_button_icons PRIVATE "${PORT_ROOT}/tests/runtime" "${COMMON_DIR}" "${CMAKE_CURRENT_SOURCE_DIR}" "${SDK_DIR}/SDL2")
    add_test(NAME test_button_icons COMMAND test_button_icons)

    # The free list of the game's heap against the plain search it replaces.
    add_executable(test_free_ranges "${PORT_ROOT}/tests/runtime/test_free_ranges.cpp")
    target_include_directories(test_free_ranges PRIVATE "${PORT_ROOT}/tests/runtime" "${CMAKE_CURRENT_SOURCE_DIR}/guest")
    add_test(NAME test_free_ranges COMMAND test_free_ranges)

    # How far the game's sound writes stay ahead of playback (runtime/guest/audio_mixer.h).
    add_executable(test_audio_lead "${PORT_ROOT}/tests/runtime/test_audio_lead.cpp")
    target_include_directories(test_audio_lead PRIVATE "${PORT_ROOT}/tests/runtime" "${CMAKE_CURRENT_SOURCE_DIR}/guest")
    add_test(NAME test_audio_lead COMMAND test_audio_lead)

    # Texts in Portuguese and movie subtitles (runtime/common/guest_texts.h).
    add_executable(test_guest_texts "${PORT_ROOT}/tests/runtime/test_guest_texts.cpp")
    target_include_directories(test_guest_texts PRIVATE "${PORT_ROOT}/tests/runtime" "${COMMON_DIR}")
    add_test(NAME test_guest_texts COMMAND test_guest_texts)

    # Hand-over of the game thread's commands, remembered indirect-call targets, D3DX matrix products.
    foreach(t test_ring_head test_icall_cache test_handle_cache test_mat4)
        add_executable(${t} "${PORT_ROOT}/tests/runtime/${t}.cpp")
        target_include_directories(${t} PRIVATE "${PORT_ROOT}/tests/runtime" "${CMAKE_CURRENT_SOURCE_DIR}" "${CMAKE_CURRENT_SOURCE_DIR}/guest")
        add_test(NAME ${t} COMMAND ${t})
    endforeach()

    # GL command queue between the render thread and the GL thread (runtime/d3d9_gles/gl_command_queue.h).
    find_package(Threads REQUIRED)
    # Draws from the caller's memory are copied for the GL thread (runtime/d3d9_gles/gl_state_cache.h); stand-in GL functions.
    add_executable(test_gl_state_cache "${PORT_ROOT}/tests/runtime/test_gl_state_cache.cpp")
    target_include_directories(test_gl_state_cache PRIVATE "${PORT_ROOT}/tests/runtime" "${CMAKE_CURRENT_SOURCE_DIR}/d3d9_gles" "${SDK_DIR}")
    target_link_libraries(test_gl_state_cache PRIVATE Threads::Threads)
    add_test(NAME test_gl_state_cache COMMAND test_gl_state_cache)
    # A loader thread's file read lets the other guest threads run (runtime/common/unlocked_read.h).
    add_executable(test_unlocked_read "${PORT_ROOT}/tests/runtime/test_unlocked_read.cpp")
    target_include_directories(test_unlocked_read PRIVATE "${PORT_ROOT}/tests/runtime" "${COMMON_DIR}")
    target_link_libraries(test_unlocked_read PRIVATE Threads::Threads)
    add_test(NAME test_unlocked_read COMMAND test_unlocked_read)
    # 16-bit x87 stores of the lifted code (runtime/sdk/include/recomp32/recomp_types.h).
    add_executable(test_fist16 "${PORT_ROOT}/tests/runtime/test_fist16.cpp")
    target_include_directories(test_fist16 PRIVATE "${PORT_ROOT}/tests/runtime" "${SDK_DIR}")
    add_test(NAME test_fist16 COMMAND test_fist16)
    add_executable(test_gl_command_queue "${PORT_ROOT}/tests/runtime/test_gl_command_queue.cpp")
    target_include_directories(test_gl_command_queue PRIVATE "${PORT_ROOT}/tests/runtime" "${CMAKE_CURRENT_SOURCE_DIR}/d3d9_gles")
    target_link_libraries(test_gl_command_queue PRIVATE Threads::Threads)
    add_test(NAME test_gl_command_queue COMMAND test_gl_command_queue)

    # IDI_FE_FX from speed.exe through the MojoShader effect parser (needs NFSMW_SPEED_EXE, else it skips).
    set(MOJO_HOST_DEFS
        SUPPORT_PROFILE_ARB1=0 SUPPORT_PROFILE_ARB1_NV=0 SUPPORT_PROFILE_HLSL=0 SUPPORT_PROFILE_METAL=0
        SUPPORT_PROFILE_D3D=0 SUPPORT_PROFILE_BYTECODE=0 SUPPORT_PROFILE_SPIRV=0 SUPPORT_PROFILE_GLSPIRV=0
        MOJOSHADER_DEPTH_CLIPPING MOJOSHADER_FLIP_RENDERTARGET MOJOSHADER_EFFECT_SUPPORT=1)
    add_executable(test_fx_resource "${PORT_ROOT}/tests/runtime/test_fx_resource.cpp"
        "${MOJO_DIR}/mojoshader.c"
        "${MOJO_DIR}/mojoshader_common.c"
        "${MOJO_DIR}/mojoshader_effects.c"
        "${MOJO_DIR}/profiles/mojoshader_profile_common.c"
        "${MOJO_DIR}/profiles/mojoshader_profile_glsl.c")
    target_include_directories(test_fx_resource PRIVATE "${PORT_ROOT}/tests/runtime" "${PORT_ROOT}/runtime/guest" "${COMMON_DIR}" "${MOJO_DIR}")
    target_compile_definitions(test_fx_resource PRIVATE ${MOJO_HOST_DEFS})
    add_test(NAME test_fx_resource COMMAND test_fx_resource)
endif()

# --- Runtime objects (SDL2 headers from sdk/include; libraries are on the device) ----------------------
if(NFSMW_BUILD_RUNTIME_OBJECTS)
    set(MOJO_DEFS
        SUPPORT_PROFILE_ARB1=0 SUPPORT_PROFILE_ARB1_NV=0 SUPPORT_PROFILE_HLSL=0 SUPPORT_PROFILE_METAL=0
        SUPPORT_PROFILE_D3D=0 SUPPORT_PROFILE_BYTECODE=0 SUPPORT_PROFILE_SPIRV=0 SUPPORT_PROFILE_GLSPIRV=0
        MOJOSHADER_DEPTH_CLIPPING MOJOSHADER_FLIP_RENDERTARGET MOJOSHADER_EFFECT_SUPPORT=1)

    # Mojoshader (MIT-style zlib licence, from the R36S repo). The effect parser (D3DX9 .fx, MW menu) is included.
    add_library(mojoshader_objs OBJECT
        "${MOJO_DIR}/mojoshader.c"
        "${MOJO_DIR}/mojoshader_common.c"
        "${MOJO_DIR}/mojoshader_effects.c"
        "${MOJO_DIR}/profiles/mojoshader_profile_common.c"
        "${MOJO_DIR}/profiles/mojoshader_profile_glsl.c")
    target_include_directories(mojoshader_objs PRIVATE "${MOJO_DIR}")
    target_compile_definitions(mojoshader_objs PRIVATE ${MOJO_DEFS} NFS_R36S NFS_GLES)

    # D3D9 -> GLES translation
    add_library(d3d9_gles_objs OBJECT "${CMAKE_CURRENT_SOURCE_DIR}/d3d9_gles/d3d9_gles.cpp")
    target_include_directories(d3d9_gles_objs PRIVATE
        "${CMAKE_CURRENT_SOURCE_DIR}/d3d9_gles" "${COMMON_DIR}" "${MOJO_DIR}"
        "${SDK_DIR}" "${SDK_DIR}/SDL2" "${SDK_DIR}/dxvk" "${DXVK_NATIVE}" "${DXVK_NATIVE}/windows" "${DXVK_NATIVE}/directx")
    target_compile_definitions(d3d9_gles_objs PRIVATE ${MOJO_DEFS} NFS_R36S NFS_GLES)

    # Host application part (SDL lifecycle, guest runtime, D3D9 bridge)
    set(APP_INCLUDES
        "${CMAKE_CURRENT_SOURCE_DIR}" "${CMAKE_CURRENT_SOURCE_DIR}/d3d9_gles" "${COMMON_DIR}"
        "${GUEST_DIR}" "${HOSTRT_DIR}" "${SDK_DIR}" "${SDK_DIR}/SDL2" "${SDK_DIR}/recomp32" "${SDK_DIR}/win32hle"
        "${SDK_DIR}/dxvk" "${DXVK_NATIVE}" "${DXVK_NATIVE}/windows" "${DXVK_NATIVE}/directx" "${MOJO_DIR}")
    set(APP_DEFS NFS_GAME_MW NFS_R36S NFS_GLES NFS_D3D9_BACKEND NFS_SDL_AUDIO RECOMP_STRICT_ICALL RECOMP_X87_WINDOW
        RECOMP_TLS=__thread RECOMP_TLS_STRUCT NFS_PARALLEL_GUEST NFS_FIXED_GUEST_BASE=0x1000000000ULL
        MOJOSHADER_EFFECT_SUPPORT=1)

    add_library(nfsmw_app_objs OBJECT
        "${CMAKE_CURRENT_SOURCE_DIR}/main.cpp"
        "${GUEST_DIR}/guest_runtime.cpp"
        "${GUEST_DIR}/d3d9_bridge.cpp"
        "${GUEST_DIR}/d3dx_effect.cpp")
    target_include_directories(nfsmw_app_objs PRIVATE ${APP_INCLUDES})
    target_compile_definitions(nfsmw_app_objs PRIVATE ${APP_DEFS})
    target_compile_options(nfsmw_app_objs PRIVATE -O2 -fno-strict-aliasing -ffp-contract=off -Wall -Wextra -Wno-missing-field-initializers)
endif()
