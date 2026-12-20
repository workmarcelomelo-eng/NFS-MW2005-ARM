# Cross toolchain for the RG52 Mini (RK3562, Cortex-A53) built on Ubuntu 22.04 (glibc 2.35).
# The shared settings (compiler names, search roots, -mcpu) live in runtime/toolchain-aarch64.cmake.
include("${CMAKE_CURRENT_LIST_DIR}/runtime/toolchain-aarch64.cmake")
