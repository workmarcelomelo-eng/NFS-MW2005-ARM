#!/usr/bin/env python3
"""Makes runtime/common/pt_br_texts.h from text/pt_br.txt.

    python text/make_texts.py                  writes the header
    python text/make_texts.py --check FOLDER   also checks the names and codes against the game's English texts, and that
                                               no text is longer than the longest one of the game's own languages
"""
import glob, os, re, struct, sys

HERE = os.path.dirname(os.path.abspath(__file__))
SOURCE = os.path.join(HERE, "pt_br.txt")
HEADER = os.path.join(HERE, "..", "runtime", "common", "pt_br_texts.h")


def name_hash(name):
    """The game's hash of a text's name."""
    h = 0xFFFFFFFF
    for c in name.encode("ascii"):
        h = (h * 33 + c) & 0xFFFFFFFF
    return h


def read_texts(path=SOURCE):
    texts = {}
    with open(path, encoding="utf-8") as f:
        for number, line in enumerate(f, 1):
            line = line.rstrip("\r\n")
            if not line or line.startswith("#"):
                continue
            name, tab, text = line.partition("\t")
            if not tab or not text:
                raise SystemExit(f"{path}:{number}: falta o texto")
            data = text.encode("latin-1")            # the letters the game's fonts and its text table have
            if any(0x80 <= b < 0xA0 for b in data):
                raise SystemExit(f"{path}:{number}: letra que o jogo nao mostra")
            h = int(name, 16) if name.startswith("0x") else name_hash(name)   # 0x...: a text whose name the game cut
            if h in texts:
                raise SystemExit(f"{path}:{number}: {name} repetido")
            texts[h] = (name, data)
    return texts


def header(texts):
    out = ["/* Made by text/make_texts.py from text/pt_br.txt: do not edit. Sorted by hash; Latin-1. */",
           "#pragma once", "#include <stdint.h>", "typedef struct { uint32_t hash; const char* text; } GuestText;",
           "static const GuestText kPtBrTexts[] = {"]
    for h, (name, data) in sorted(texts.items()):
        body = "".join(chr(b) if 32 <= b < 127 and b not in b'"\\?' else f"\\{b:03o}" for b in data)
        out.append(f'    {{0x{h:08X}u, "{body}"}},   /* {name} */')
    out += ["};", f"enum {{ kPtBrTextCount = {len(texts)} }};", ""]
    return "\n".join(out)


def game_texts(path):
    b = open(path, "rb").read()
    d = b[8:8 + struct.unpack_from("<I", b, 4)[0]]
    _, count, table, base = struct.unpack_from("<4I", d, 0)
    out = {}
    for i in range(count):
        h, o = struct.unpack_from("<II", d, table + 8 * i)
        out[h] = d[base + o:d.index(b"\0", base + o)]
    return out


if __name__ == "__main__":
    texts = read_texts()
    with open(HEADER, "w", encoding="ascii", newline="\n") as f:
        f.write(header(texts))
    print(len(texts), "textos")
    if "--check" in sys.argv:
        folder = os.path.join(sys.argv[sys.argv.index("--check") + 1], "LANGUAGES")
        english, longest, bad = game_texts(os.path.join(folder, "English.bin")), {}, 0
        for path in glob.glob(os.path.join(folder, "*.bin")):
            if os.path.basename(path) in ("LanguageTextures.bin", "Labels.bin", "Largest.bin"):
                continue
            for h, t in game_texts(path).items():
                longest[h] = max(longest.get(h, 0), len(t))
        codes = lambda t: re.findall(rb"%\$?[a-zA-Z]|\$[A-Z]+\$", t)
        for h, (name, data) in texts.items():
            problem = ("nao existe no jogo" if h not in english else
                       "codigos diferentes" if codes(data) != codes(english[h]) else
                       f"{len(data) - longest[h]} letras a mais" if len(data) > longest[h] + (12 if name.startswith("SUBTITLE_") else 1) else "")   # movies have room
            if problem:
                bad += 1
                print(f"{name} ({problem}): {data.decode('latin-1')}")
        print(bad, "problemas")
        sys.exit(bad > 0)
