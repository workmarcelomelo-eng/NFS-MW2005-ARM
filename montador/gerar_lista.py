#!/usr/bin/env python3
"""Tira do CMake a lista do que compilar e como, para o montador do Windows (que não tem CMake).

Uso, no Linux, depois de compilar com CMake (toolchain-aarch64.cmake):
    cmake build -DCMAKE_EXPORT_COMPILE_COMMANDS=ON
    python3 montador/gerar_lista.py build

Grava montador/compilar.json: os arquivos na ordem de ligação, as opções de cada um (caminhos relativos à raiz do port) e
as funções que o programa pede às bibliotecas que já existem no console (SDL2, EGL, GLES). Rodar de novo quando o CMake,
os arquivos de runtime/ ou as funções usadas mudarem; tests/montador_check.sh acusa quando a lista está velha.
"""
import json
import os
import re
import shlex
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)
LIBRARIES = [("libSDL2-2.0.so.0", r"SDL_"), ("libGLESv2.so.2", r"gl[A-Z]"), ("libEGL.so.1", r"egl[A-Z]")]


def relative(text):
    return text.replace(ROOT + "/", "").replace(ROOT, ".")


def make(build):
    commands = {}
    for entry in json.load(open(os.path.join(build, "compile_commands.json"))):
        args = shlex.split(entry["command"])
        source, output = args[args.index("-c") + 1], args[args.index("-o") + 1]
        drop = {args.index("-o"), args.index("-o") + 1, args.index("-c"), args.index("-c") + 1, 0}
        options = [relative(a) for i, a in enumerate(args) if i not in drop]
        compiler = "g++" if args[0].endswith("g++") else "gcc"
        # the object as the link line names it
        path = os.path.relpath(os.path.join(entry["directory"], output), build)
        commands[path] = {"source": relative(source), "compiler": compiler, "options": options}
    link = shlex.split(open(os.path.join(build, "CMakeFiles/nfsmw.aarch64.dir/link.txt")).read())
    ordered = [commands.pop(a) for a in link if a in commands]
    ordered += [c for p, c in sorted(commands.items()) if "nfsmw_common" in p]   # the static library's file
    groups, files = [], []
    for c in ordered:
        group = {"compiler": c["compiler"], "options": c["options"]}
        if group not in groups:
            groups.append(group)
        files.append([c["source"], groups.index(group)])
    symbols = subprocess.run(["aarch64-linux-gnu-nm", "-D", "--undefined-only", os.path.join(build, "nfsmw.aarch64")],
                             check=True, capture_output=True, text=True).stdout
    names = sorted({line.split()[-1] for line in symbols.splitlines()})
    libraries = {lib: [n for n in names if re.match(prefix, n)] for lib, prefix in LIBRARIES}
    options = [a for a in link[1:] if a.startswith("-") and a not in ("-o", "-lm", "-ldl", "-lpthread")]
    # Ubuntu's compiler asks the linker for this by default and Arm's does not: a workaround for a Cortex-A53 erratum
    options.append("-mfix-cortex-a53-843419")
    return {"groups": groups, "files": files, "libraries": {k: v for k, v in libraries.items() if v}, "link": options}


if __name__ == "__main__":
    target = os.path.join(HERE, "compilar.json")
    fresh = json.dumps(make(os.path.abspath(sys.argv[1])), indent=1) + "\n"
    if "--check" in sys.argv:
        old = open(target, encoding="utf-8").read().replace("\r\n", "\n") if os.path.exists(target) else ""
        sys.exit(0 if old == fresh else "montador/compilar.json is out of date: run montador/gerar_lista.py")
    with open(target, "w", encoding="utf-8", newline="\n") as f:
        f.write(fresh)
    print(target)
