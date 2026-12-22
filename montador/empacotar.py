#!/usr/bin/env python3
"""Monta a pasta (e o zip) que o jogador baixa. Roda no Windows, com o que já foi baixado:

    python montador/empacotar.py <destino> --gcc <zip do GCC da Arm> --python <zip embutido do Python>
           --pcrecomp <checkout com os patches> --wheel <capstone.whl> --wheel <pefile.whl> [--zip]

Nada do jogo entra: só arquivos registrados no git, o tradutor pcrecomp e as ferramentas (versões e SHA-256 em
montador/README.md).
"""
import argparse
import os
import re
import shutil
import subprocess
import sys
import zipfile

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)
NAME = "COMPILE-SEU-NFS-MW"
PORT = ("LICENSE", "THIRD_PARTY_NOTICES.md", "config", "lift", "montador", "package", "runtime")
TRIPLE = "aarch64-none-linux-gnu"
# of the compiler: only what C and C++ need (the whole is 1 GB)
GCC_KEEP = re.compile("|".join([
    rf"bin/{TRIPLE}-(gcc|g\+\+|strip)\.exe$", rf"{TRIPLE}/bin/(as|ld|ld\.bfd|strip)\.exe$",
    r"bin/[^/]*\.dll$",
    rf"libexec/gcc/{TRIPLE}/[^/]+/(cc1|cc1plus|collect2|lto-wrapper)\.exe$", rf"libexec/gcc/{TRIPLE}/[^/]+/liblto_plugin\.dll$",
    rf"lib/gcc/{TRIPLE}/[^/]+/(include|include-fixed)/", rf"lib/gcc/{TRIPLE}/[^/]+/(crt[^/]*\.o|libgcc[^/]*\.a)$",
    rf"{TRIPLE}/include/", rf"{TRIPLE}/lib64/(libstdc\+\+\.so[.\d]*|libgcc_s\.so[.\d]*)$",
    rf"{TRIPLE}/libc/usr/include/", rf"{TRIPLE}/libc/lib/", rf"{TRIPLE}/libc/lib64/(libc|libm|ld-linux-aarch64|libdl|libpthread)[^/]*$",
    rf"{TRIPLE}/libc/usr/lib64/(crt[1in]\.o|Scrt1\.o|libc\.so|libc_nonshared\.a|libm\.so|libdl\.a|libpthread\.a)$",
    r"[^/]*manifest\.txt$", r"share/doc/[^/]*/readme\.txt$",
]))


def copy(source, target):
    os.makedirs(os.path.dirname(target), exist_ok=True)
    shutil.copyfile(source, target)


def text_copy(source, target):
    """Scripts of the console need LF, whatever the checkout has."""
    with open(source, "rb") as f:
        data = f.read()
    if b"\0" not in data and not source.endswith((".bat", ".ps1")):
        data = data.replace(b"\r\n", b"\n")
    os.makedirs(os.path.dirname(target), exist_ok=True)
    with open(target, "wb") as f:
        f.write(data)


def tracked(repository, *names):
    out = subprocess.run(["git", "-C", repository, "ls-files", "-z", "--", *names], check=True, capture_output=True).stdout
    return [n for n in out.decode().split("\0") if n]


def make_program(target):
    """The little program with the icon that opens the window, with the C# compiler every Windows has."""
    csc = os.path.join(os.environ["SystemRoot"], r"Microsoft.NET\Framework64\v4.0.30319\csc.exe")
    subprocess.run([csc, "/nologo", "/target:winexe", "/optimize+", "/platform:anycpu", "/reference:System.Windows.Forms.dll",
                    "/win32icon:" + os.path.join(HERE, "icone.ico"), "/out:" + os.path.abspath(target), os.path.join(HERE, "abrir.cs")],
                   check=True)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("target")
    for name in ("gcc", "python", "pcrecomp"):
        ap.add_argument("--" + name, required=True)
    ap.add_argument("--wheel", action="append", default=[])
    ap.add_argument("--zip", action="store_true")
    a = ap.parse_args()
    top = os.path.join(a.target, NAME)
    if os.path.exists(top):
        sys.exit(f"{top} already exists")
    for n in tracked(ROOT, *PORT):
        if "/tests/" not in n:
            text_copy(os.path.join(ROOT, n), os.path.join(top, "port", n))
    for n in tracked(a.pcrecomp, "LICENSE", "tools/cpp", "tools/disasm", "tools/lift", "tools/pe", "tools/__init__.py"):
        text_copy(os.path.join(a.pcrecomp, n), os.path.join(top, "port/third_party/pcrecomp", n))
    make_program(os.path.join(top, "COMPILE SEU NFS MW.exe"))
    copy(os.path.join(HERE, "LEIA-ME.txt"), os.path.join(top, "LEIA-ME.txt"))
    seen = set()
    with zipfile.ZipFile(a.gcc) as z:
        for info in z.infolist():
            path = info.filename.split("/", 1)[-1]
            # kernel headers whose names differ only in case cannot live together on Windows, and nothing here uses them
            if info.is_dir() or not GCC_KEEP.match(path) or "/include/linux/netfilter" in path:
                continue
            if path.lower() in seen:
                sys.exit(f"two files with one name on Windows: {path}")
            seen.add(path.lower())
            target = os.path.join(top, "ferramentas/gcc", path)
            os.makedirs(os.path.dirname(target), exist_ok=True)
            with z.open(info) as source, open(target, "wb") as out:
                shutil.copyfileobj(source, out)
    python = os.path.join(top, "ferramentas/python")
    with zipfile.ZipFile(a.python) as z:
        z.extractall(python)
    for wheel in a.wheel:
        with zipfile.ZipFile(wheel) as z:
            z.extractall(os.path.join(python, "pacotes"))
    for name in os.listdir(python):       # the embedded Python looks only where this file says
        if name.endswith("._pth"):
            tools = "..\\..\\port\\third_party\\pcrecomp\\tools\\"
            lines = [name[:-5] + ".zip", ".", "pacotes", "..\\..\\port\\lift"] + [tools + t for t in ("lift", "disasm", "pe", "cpp")]
            with open(os.path.join(python, name), "w", newline="\r\n") as f:
                f.write("\n".join(lines) + "\n")
    size = sum(os.path.getsize(os.path.join(d, f)) for d, _, fs in os.walk(top) for f in fs)
    print(f"{top}: {size / 1e6:.0f} MB")
    if a.zip:
        out = shutil.make_archive(top, "zip", a.target, NAME)
        print(f"{out}: {os.path.getsize(out) / 1e6:.0f} MB")


if __name__ == "__main__":
    main()
