# Third-party code and licences

The `LICENSE` file (MIT) covers the code of this repository, except the parts below, which keep their own licences.

| Part | Origin | Licence |
|---|---|---|
| Starting point of `runtime/` (guest runtime, D3D9 to OpenGL ES layer, SDL host), `lift/run_lift.py`, `lift/normalize_exe.py`, and `patches/pcrecomp/0001` to `0014` | [codepdbh/nfsu2-recompiled](https://github.com/codepdbh/nfsu2-recompiled) and [manuelpllull/nfsu2-recompiled-r36s](https://github.com/manuelpllull/nfsu2-recompiled-r36s), changed for this game | MIT (stated in the "Legal" section of both READMEs) |
| The lifter (not included, fetched at build time), `runtime/sdk/include/recomp32`, `runtime/sdk/include/win32hle` | [sp00nznet/pcrecomp](https://github.com/sp00nznet/pcrecomp), Copyright (c) 2026 sp00nz | MIT |
| `runtime/third_party/mojoshader` (modified: ps_1_x constants are clamped to [-1, 1]) | [icculus/mojoshader](https://github.com/icculus/mojoshader), Copyright (c) 2008-2025 Ryan C. Gordon | zlib, see `LICENSE.txt` there |
| `runtime/d3d9_gles/fsr1_glsl.h` (rewritten for OpenGL ES from `ffx_fsr1.h`) | [AMD FidelityFX Super Resolution 1.0](https://github.com/GPUOpen-Effects/FidelityFX-FSR), Copyright (c) 2021 Advanced Micro Devices, Inc. | MIT, see `runtime/licenses/ffx-fsr1-LICENSE.txt` |
| `runtime/sdk/include/SDL2` | [SDL 2](https://www.libsdl.org), Copyright (C) Sam Lantinga | zlib, see each header |
| `runtime/sdk/include/EGL`, `GLES2`, `KHR`, `dxvk/vulkan`, `dxvk/spirv` | The Khronos Group | MIT or Apache-2.0, see each header |
| `runtime/sdk/include/dxvk/native/directx` | MinGW-w64 and Wine authors | LGPL-2.1-or-later; `README.txt` there has the text. Headers only (structures and declarations) |
| `runtime/sdk/include/dxvk/native/windows`, `wsi` | [DXVK](https://github.com/doitsujin/dxvk), Copyright (c) 2017 Philip Rebohle, (c) 2019 Joshua Ashton, (c) 2019 Robin Kertels, (c) 2023 Jeffrey Ellison | zlib |
| `runtime/sdk/include/dxvk/openvr` | Valve Corporation | BSD-3-Clause, see `LICENSE` there |
| `runtime/d3d9_gles/vkbd_font.h` | Bitmap generated from DejaVu Sans Bold | [DejaVu fonts licence](https://dejavu-fonts.github.io/License.html) |

MIT text for the parts under MIT: see `LICENSE`. zlib text: see `runtime/licenses/mojoshader-LICENSE.txt`.
DXVK is used only for its headers: the port does not run DXVK or Vulkan.

## Tools inside the Windows builder zip

Not in this repository; `montador/empacotar.py` adds them unmodified to the zip. Versions, checksums and links:
[montador/README.md](montador/README.md).

| Tool | Licence |
|---|---|
| Arm GNU Toolchain 11.3.Rel1 (GCC, binutils, glibc; only the C and C++ parts) | GPL-3.0 with the GCC Runtime Library Exception, GPL-3.0, LGPL-2.1; source code on Arm's download page |
| Python 3.12 embeddable | PSF, `ferramentas/python/LICENSE.txt` |
| capstone | BSD-3-Clause |
| pefile | MIT |
| pcrecomp | MIT, `port/third_party/pcrecomp/LICENSE` |

## The game

Need for Speed, Most Wanted, EA and the related names, logos, cars and artwork belong to Electronic Arts Inc. and their
owners. This project is not affiliated with or endorsed by them. The MIT licence does not cover the game, any file made from
its executable (`gen/`, `nfsmw.aarch64`), or the game images shown in `docs/img`.
