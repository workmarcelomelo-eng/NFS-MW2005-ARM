# NFS Most Wanted port for the RG52 Mini (ROCKNIX, RK3562). Cross build on Ubuntu 22.04 (glibc 2.35).
#
#   cmake -S . -B build -DCMAKE_TOOLCHAIN_FILE=toolchain-aarch64.cmake -DCMAKE_BUILD_TYPE=Release
#   cmake --build build -j12          -> build/nfsmw.aarch64
#   cmake --build build --target nfs_guest -j12   (only the lifted game code, gen/)
#   bash tests/link_check.sh build/nfsmw.aarch64  (glibc symbol ceiling)
#
# Inputs that are not in git: gen/ (Task 2 lift output, see docs/LIFT_MW.md). The game folder is never read by
# the build; it is read at run time only.

cmake_minimum_required(VERSION 3.22)
project(NFSMW_PORT C CXX)

set(PORT_ROOT "${CMAKE_CURRENT_SOURCE_DIR}")
set(GEN_DIR "${PORT_ROOT}/gen")
set(RUNTIME_DIR "${PORT_ROOT}/runtime")
set(GUEST_DIR "${RUNTIME_DIR}/guest")
set(RECOMP_INC "${RUNTIME_DIR}/sdk/include/recomp32")

if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Release)
endif()

# Not position independent (see the link options at the end).
add_compile_options(-fno-pie)

# --- Runtime objects (SDL lifecycle, guest runtime, D3D9 bridge, D3D9->GLES, mojoshader) -----------------
set(NFSMW_BUILD_RUNTIME_OBJECTS ON)
add_subdirectory("${RUNTIME_DIR}" "${CMAKE_BINARY_DIR}/runtime")

# --- Lifted game code (gen/recomp_*.c) -----------------------------------------------------------------
file(GLOB GEN_SOURCES CONFIGURE_DEPENDS "${GEN_DIR}/recomp_*.c")
if(NOT GEN_SOURCES)
    message(FATAL_ERROR "gen/recomp_*.c is missing: run lift/run_lift.sh first (docs/LIFT_MW.md)")
endif()

# The defines below must match the runtime's APP_DEFS in runtime/CMakeLists.txt (one guest ABI for both sides):
# RECOMP_TLS=__thread with RECOMP_TLS_STRUCT (guest CPU state in g_cpu), NFS_FIXED_GUEST_BASE (guest memory
# reserved at 0x1000000000), NFS_X87_LOCAL (x87 stack in locals; lift/state_pass.py says
# in each function how, see arm64_guest.h).
add_library(nfs_guest OBJECT ${GEN_SOURCES})
target_include_directories(nfs_guest PRIVATE "${GEN_DIR}" "${RECOMP_INC}" "${GUEST_DIR}")
target_compile_definitions(nfs_guest PRIVATE
    RECOMP_STRICT_ICALL RECOMP_LOCAL_REGS RECOMP_X87_WINDOW "RECOMP_MEM_QUAL="
    RECOMP_TLS=__thread RECOMP_TLS_STRUCT NFS_X87_LOCAL NFS_HOST_SP NFS_PARALLEL_GUEST NFS_FIXED_GUEST_BASE=0x1000000000ULL)
# Same flags as the Android port's nfs_guest (generated code: warnings suppressed there too).
target_compile_options(nfs_guest PRIVATE -O2 -w -fwrapv -fno-strict-aliasing -fexceptions -ffp-contract=off
    -g0 -fvisibility=hidden -ftls-model=local-exec "SHELL:-include ${GUEST_DIR}/arm64_guest.h")

# Verification build: every call checks that the callee left the x87 stack where lift/state_pass.py says ([X87] in the log).
option(NFS_LW_CHECK "Check the x87 depth of every lifted call at run time" OFF)
if(NFS_LW_CHECK)
    target_compile_definitions(nfs_guest PRIVATE NFS_LW_CHECK)
endif()

# --- Shims for the Win32/D3DX/CRT imports the lifted code calls (runtime/shims_mw.c) ----------------------
set(SHIM_SOURCES "${RUNTIME_DIR}/shims_mw.c")
if(EXISTS "${SHIM_SOURCES}")
    add_library(nfs_shims OBJECT "${SHIM_SOURCES}")
    target_include_directories(nfs_shims PRIVATE "${GUEST_DIR}" "${RECOMP_INC}")
    # Same guest ABI as nfs_guest (guest memory and CPU state macros), and unwind tables so that a stop
    # raised by a shim (nfs_mw_stop throws) unwinds through its frame.
    target_compile_definitions(nfs_shims PRIVATE
        RECOMP_STRICT_ICALL RECOMP_LOCAL_REGS RECOMP_X87_WINDOW "RECOMP_MEM_QUAL="
        RECOMP_TLS=__thread RECOMP_TLS_STRUCT NFS_X87_LOCAL NFS_PARALLEL_GUEST NFS_FIXED_GUEST_BASE=0x1000000000ULL)
    target_compile_options(nfs_shims PRIVATE -O2 -fexceptions -ffp-contract=off -Wall -Wextra)  # rounds as the lifted code
endif()

# --- Executable -----------------------------------------------------------------------------------------
set(NFSMW_OBJECTS $<TARGET_OBJECTS:nfs_guest> $<TARGET_OBJECTS:nfsmw_app_objs>
    $<TARGET_OBJECTS:mojoshader_objs> $<TARGET_OBJECTS:d3d9_gles_objs>)
if(EXISTS "${SHIM_SOURCES}")
    list(APPEND NFSMW_OBJECTS $<TARGET_OBJECTS:nfs_shims>)
endif()
add_executable(nfsmw.aarch64 ${NFSMW_OBJECTS})
set_target_properties(nfsmw.aarch64 PROPERTIES LINKER_LANGUAGE CXX)
# arm64 SDL2 and GLES libraries (Ubuntu ports, multiarch dir; the cross sysroot /usr/aarch64-linux-gnu has none).
set(NFSMW_ARM64_LIBDIR "/usr/lib/aarch64-linux-gnu" CACHE PATH "Multiarch dir with the arm64 SDL2/EGL/GLES libs")
foreach(lib SDL2 EGL GLESv2)
    find_library(NFSMW_${lib}_LIB ${lib} PATHS "${NFSMW_ARM64_LIBDIR}" NO_DEFAULT_PATH REQUIRED)
endforeach()
target_link_libraries(nfsmw.aarch64 PRIVATE nfsmw_common
    "${NFSMW_SDL2_LIB}" "${NFSMW_EGL_LIB}" "${NFSMW_GLESv2_LIB}" m dl pthread)
# -no-pie: function addresses fit in 32 bits, which the cache of indirect-call targets needs (arm64_guest.h).
target_link_options(nfsmw.aarch64 PRIVATE -Wl,--as-needed -no-pie)
