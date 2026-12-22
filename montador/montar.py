#!/usr/bin/env python3
"""Montador do port de Need for Speed: Most Wanted para Windows: gera a pasta pronta para o console a partir da sua
cópia do jogo. Aberto por Montar.bat; também: python montar.py "<pasta do jogo>".

Tudo fica dentro da pasta do montador: ferramentas/ (Python e compilador), port/ (o código), trabalho/ (o que se pode
apagar depois) e pronto/ (o resultado). Rodar de novo continua de onde parou.
"""
import ctypes
import hashlib
import json
import os
import shutil
import struct
import subprocess
import sys
import threading
import time
import traceback
from concurrent.futures import ThreadPoolExecutor, as_completed

SPEED_SHA1 = "eb0a5d2c505ca0f18dee1c33988a1de413a0c824"
NEEDED = ("GLOBAL", "CARS", "TRACKS", "SOUND")
# what the game folder holds and the console does not need (names in lower case)
SKIP = {"uninstall", "uninstall.exe", "support", "change_language.exe", "documents", "port", "ferramentas", "trabalho", "pronto"}
MB, GB = 1 << 20, 1 << 30
LOW_PRIORITY = 0x4000 if os.name == "nt" else 0      # BELOW_NORMAL: the PC stays usable
NO_WINDOW = 0x08000000 if os.name == "nt" else 0


class Stop(Exception):
    """A problem to tell the player in plain words."""


class Screen:
    """The four steps on the screen, and everything else in montador.log."""

    def __init__(self, log):
        self.log, self.started, self.text = log, time.time(), ""
        self.live = sys.stdout.isatty()

    def note(self, text):
        self.log.write(text.rstrip("\n") + "\n")
        self.log.flush()

    def begin(self, number, text):
        self.text, self.started = f"== {number}/4 {text} ", time.time()
        self.note(self.text)
        print(self.text.ljust(44, "."), end="", flush=True)

    def progress(self, text):
        if self.live:
            print("\r" + self.text.ljust(44, ".") + " " + text.ljust(26), end="", flush=True)

    def end(self, text=None):
        s = int(time.time() - self.started)
        took = f"{s // 60} min {s % 60} s" if s >= 60 else f"{s} s"
        text = text or f"ok ({took})"
        self.note(f"   {text}, {took}")
        print(("\r" + self.text.ljust(44, ".") if self.live else "") + " " + text.ljust(26), flush=True)


def find(folder, name):
    """The entry with that name in any case, or None."""
    for entry in os.listdir(folder):
        if entry.lower() == name.lower():
            return os.path.join(folder, entry)
    return None


def game_folder(argument):
    path = (argument or "").strip().strip('"').strip()
    if not path:
        raise Stop("Nenhuma pasta foi informada.")
    path = os.path.abspath(path)
    if os.path.isfile(path):
        path = os.path.dirname(path)
    if not os.path.isdir(path):
        raise Stop(f"A pasta não existe: {path}")
    return path


def check_game(folder):
    """The path of speed.exe, once the folder has what the port needs and the executable is the supported one."""
    exe = find(folder, "speed.exe")
    missing = ([] if exe else ["speed.exe"]) + [n for n in NEEDED if not find(folder, n)]
    if missing:
        raise Stop(f"Faltam arquivos do jogo em {folder}: {', '.join(missing)}.\n"
                   "Use a pasta onde o jogo está instalado, a que tem o speed.exe.")
    with open(exe, "rb") as f:
        sha1 = hashlib.sha1(f.read()).hexdigest()
    if sha1 != SPEED_SHA1:
        raise Stop("Este speed.exe é de outra versão do jogo e não serve para o port.\n"
                   f"Precisa ser a versão 1.3 com SHA-1 {SPEED_SHA1}.\nO seu tem SHA-1 {sha1}.")
    return exe


def digest(root, names):
    """A fingerprint of the files under root/names."""
    h = hashlib.sha1()
    for name in names:
        top = os.path.join(root, name)
        found = [top] if os.path.isfile(top) else [os.path.join(d, f) for d, _, fs in os.walk(top) for f in fs
                                                  if "__pycache__" not in d]
        for path in sorted(found):
            h.update(os.path.relpath(path, root).replace("\\", "/").encode())
            with open(path, "rb") as f:
                h.update(f.read())
    return h.hexdigest()


def stamp_matches(path, value):
    try:
        with open(path, encoding="utf-8") as f:
            return f.read() == value
    except OSError:
        return False


def write_stamp(path, value):
    with open(path, "w", encoding="utf-8") as f:
        f.write(value)


def free_memory():
    if os.name != "nt":
        return os.sysconf("SC_AVPHYS_PAGES") * os.sysconf("SC_PAGE_SIZE")

    class Status(ctypes.Structure):
        _fields_ = [("length", ctypes.c_ulong), ("load", ctypes.c_ulong)] + [
            (n, ctypes.c_ulonglong) for n in ("total", "free", "page_total", "page_free", "v_total", "v_free", "v_ext")]
    status = Status(length=ctypes.sizeof(Status))
    ctypes.windll.kernel32.GlobalMemoryStatusEx(ctypes.byref(status))
    return status.free


def jobs_for(processors, memory):
    """Compilers at a time: one of the game's files takes up to 900 MB; one processor stays for the person."""
    return max(1, min(processors - 1, int(memory // (1000 * MB)), 12))


def clean_environment(extra):
    env = {k: v for k, v in os.environ.items() if not k.upper().startswith("PYTHON") and k.upper() not in (
        "CPATH", "C_INCLUDE_PATH", "CPLUS_INCLUDE_PATH", "LIBRARY_PATH", "GCC_EXEC_PREFIX", "COMPILER_PATH")}
    env.update(extra)
    return env


class Builder:
    def __init__(self, root, screen, compiler=None):
        # Relative paths from here on: the compiler never sees the accents or spaces of the player's folder names.
        os.chdir(root)
        self.root, self.screen, self.log = root, screen, screen.log
        self.compiler = compiler or "ferramentas/gcc/bin/aarch64-none-linux-gnu-"
        self.work, self.ready = "trabalho", "pronto"
        os.makedirs(self.work, exist_ok=True)

    def tool(self, name):
        path = self.compiler + name + (".exe" if os.name == "nt" else "")
        return os.path.normpath(path) if "/" in path else path

    def run(self, args, env=None):
        """Runs a step of the translation with its output in the log; a failure stops the builder."""
        self.screen.note("> " + " ".join(args))
        r = subprocess.run(args, stdout=self.log, stderr=subprocess.STDOUT, stdin=subprocess.DEVNULL, env=env,
                           creationflags=LOW_PRIORITY | NO_WINDOW)
        if r.returncode:
            raise Stop(f"O comando falhou (código {r.returncode}): {os.path.basename(args[1] if len(args) > 1 else args[0])}")

    # --- 2/4 ---------------------------------------------------------------------------------------------
    def translate(self, exe):
        key = SPEED_SHA1 + digest("port", ["lift", "config", "third_party/pcrecomp/tools"])
        stamp = self.work + "/traduzido.txt"
        if stamp_matches(stamp, key) and os.path.isdir("port/gen"):
            return self.screen.end("já estava feito")
        for old in (stamp, self.work + "/compilado.txt"):
            if os.path.exists(old):
                os.remove(old)
        w, tools, lift = self.work, "port/third_party/pcrecomp/tools", "port/lift"
        analysis = w + "/speed.analysis.exe"
        env = clean_environment({"PCRECOMP": os.path.abspath("port/third_party/pcrecomp"), "MW_EXE_SHA1": SPEED_SHA1,
                                 "PYTHONUTF8": "1", "PYTHONDONTWRITEBYTECODE": "1"})
        python = [sys.executable, "-u"]
        done = threading.Event()

        def clock():
            while not done.wait(1):
                s = int(time.time() - self.screen.started)
                self.screen.progress(f"{s // 60}:{s % 60:02d}")
        ticker = threading.Thread(target=clock, daemon=True)
        ticker.start()
        try:
            self.run(python + [lift + "/normalize_exe.py", exe, analysis], env)
            seeds = []
            for script, out in (("vtable_scan.py", "vtable_seeds.json"), ("rtti.py", "rtti_seeds.json")):
                self.run(python + [f"{tools}/cpp/{script}", analysis, "--seeds", f"{w}/{out}"], env)
                with open(f"{w}/{out}", encoding="utf-8") as f:
                    seeds += json.load(f)
            with open(w + "/seeds_all.json", "w", encoding="utf-8") as f:
                json.dump(seeds, f)
            self.run(python + [lift + "/run_lift.py", "catalog", analysis, w + "/seeds_all.json", w + "/catalog.json"], env)
            shutil.rmtree("port/gen", ignore_errors=True)
            self.run(python + [lift + "/run_lift.py", "lift", analysis, w + "/catalog.json", "port/gen"], env)
        finally:
            done.set()
            ticker.join()
        with open("port/gen/lift_stats.json", encoding="utf-8") as f:
            stats = json.load(f)
        if stats["lift_failures"] or stats["functions"] < 20000:
            raise Stop(f"A tradução saiu incompleta ({stats['functions']} funções, {stats['lift_failures']} falhas).")
        write_stamp(stamp, key)
        self.screen.end()

    # --- 3/4 ---------------------------------------------------------------------------------------------
    def compile_one(self, plan, item):
        source, group = item
        target = self.object_of(source)
        if os.path.exists(target):
            return None
        g = plan["groups"][group]
        fresh = target + ".parte"
        tool = self.tool(g["compiler"])
        # The program by its full path, but named as seen from port/: gcc looks for its own parts beside that name.
        args = [os.path.join("..", tool)] + g["options"] + ["-c", source, "-o", "../" + fresh]
        r = subprocess.run(args, cwd="port", capture_output=True, stdin=subprocess.DEVNULL, env=self.compiler_environment("../"),
                           creationflags=LOW_PRIORITY | NO_WINDOW,
                           executable=os.path.abspath(tool))
        if r.returncode or not os.path.exists(fresh):
            return r.stderr.decode("utf-8", "replace") or f"código {r.returncode}"
        os.replace(fresh, target)
        return None

    def compiler_environment(self, up=""):
        """Temporary files inside the builder's folder: the system's own may be on a full disk or have accents in its name."""
        os.makedirs(self.work + "/tmp", exist_ok=True)
        folder = os.path.normpath(up + self.work + "/tmp")
        return clean_environment({"LC_ALL": "C", "TMP": folder, "TEMP": folder, "TMPDIR": folder})

    def object_of(self, source):
        return f"{self.work}/obj/{source.replace('/', '_')}.o"

    def compile(self):
        with open("port/montador/compilar.json", encoding="utf-8") as f:
            plan = json.load(f)
        key = digest("port", ["runtime", "montador/compilar.json", "gen/lift_stats.json"])
        # lift_stats.json holds the seconds the translation took: another translation, another key
        stamp, objects, output = self.work + "/compilado.txt", self.work + "/obj", self.work + "/nfsmw.aarch64"
        if not stamp_matches(stamp, key):
            shutil.rmtree(objects, ignore_errors=True)
            if os.path.exists(output):
                os.remove(output)
            os.makedirs(objects, exist_ok=True)
            write_stamp(stamp, key)
        if os.path.exists(output):
            return self.screen.end("já estava feito")
        files, failed, finished = plan["files"], [], 0
        jobs = jobs_for(os.cpu_count() or 1, free_memory())
        self.screen.note(f"{len(files)} arquivos, {jobs} por vez")
        with ThreadPoolExecutor(jobs) as pool:
            waiting = {pool.submit(self.compile_one, plan, item): item for item in files}
            for future in as_completed(waiting):
                error = future.result()
                if error:
                    failed.append(waiting[future])
                    self.screen.note(f"falhou: {waiting[future][0]}\n{error}")
                finished += 1
                self.screen.progress(f"{finished} de {len(files)}")
        for item in failed:          # one at a time: a lack of memory or an antivirus may have been the cause
            error = self.compile_one(plan, item)
            if error:
                self.screen.note(f"falhou de novo: {item[0]}\n{error}")
                raise Stop(f"O arquivo {item[0]} não compilou.")
        self.screen.progress("juntando tudo")
        self.link(plan, output)
        self.screen.end()

    def link(self, plan, output):
        env = self.compiler_environment()
        # The console has SDL2 and GLES. To link, the names of their functions are enough: an empty library with each.
        libraries = []
        for name, functions in plan["libraries"].items():
            source = f"{self.work}/{name.split('.')[0]}.c"
            with open(source, "w", encoding="ascii", newline="\n") as f:
                f.write("".join(f"void {fn}(void) {{}}\n" for fn in functions))
            library = f"{self.work}/{name.split('.')[0]}.so"
            self.run([self.tool("gcc"), "-shared", "-nostdlib", "-fPIC", "-w", "-fno-builtin", f"-Wl,-soname,{name}", source, "-o", library], env)
            libraries.append(library)
        response = self.work + "/objetos.txt"
        with open(response, "w", encoding="ascii", newline="\n") as f:
            f.write("\n".join(self.object_of(source) for source, _ in plan["files"]))
        raw = self.work + "/nfsmw.inteiro"
        self.run([self.tool("g++")] + plan["link"] + ["@" + response] + libraries + ["-lm", "-ldl", "-lpthread", "-o", raw], env)
        self.run([self.tool("strip"), "-o", output + ".parte", raw], env)
        check_binary(output + ".parte")
        os.replace(output + ".parte", output)
        os.remove(raw)
        shutil.rmtree(self.work + "/tmp", ignore_errors=True)

    # --- 4/4 ---------------------------------------------------------------------------------------------
    def assemble(self, game):
        target = self.ready + "/nfsmw"
        data = target + "/gamedata"
        os.makedirs(data, exist_ok=True)
        copies = []
        for entry in sorted(os.listdir(game)):
            source = os.path.join(game, entry)
            if entry.lower() in SKIP or os.path.abspath(source) == os.path.abspath(self.root):
                continue
            if os.path.isfile(source):
                copies.append((source, os.path.join(data, entry)))
            for folder, _, names in os.walk(source):
                copies += [(os.path.join(folder, n), os.path.join(data, os.path.relpath(os.path.join(folder, n), game))) for n in names]
        pending = [(s, d) for s, d in copies if not same_file(s, d)]
        size = sum(os.path.getsize(s) for s, _ in pending)
        free = shutil.disk_usage(self.ready).free
        if size + 200 * MB > free:
            raise Stop(f"Falta espaço no disco: são precisos {(size + 200 * MB) / GB:.1f} GB livres e há {free / GB:.1f} GB.")
        done = 0
        for source, destination in pending:
            os.makedirs(os.path.dirname(destination), exist_ok=True)
            shutil.copy2(source, destination + ".parte")
            os.replace(destination + ".parte", destination)
            done += os.path.getsize(destination)
            self.screen.progress(f"{100 * done // max(size, 1)}%")
        for name in os.listdir("port/package"):
            place = self.ready if name == "NFSMW.sh" else target
            shutil.copyfile(os.path.join("port/package", name), os.path.join(place, name))
        shutil.copyfile(self.work + "/nfsmw.aarch64", target + "/nfsmw.aarch64")
        self.screen.end()


def same_file(a, b):
    try:
        x, y = os.stat(a), os.stat(b)
    except OSError:
        return False
    return x.st_size == y.st_size and abs(x.st_mtime - y.st_mtime) <= 2


def check_binary(path):
    """An ARM64 Linux program at a fixed address, of the size the game's code has (tests/link_check.sh)."""
    with open(path, "rb") as f:
        head = f.read(64)
    kind, machine = struct.unpack_from("<HH", head, 16)
    if head[:5] != b"\x7fELF\x02" or machine != 183 or kind != 2 or os.path.getsize(path) < 20 * MB:
        raise Stop("O programa gerado não está como deveria (formato ou tamanho).")


def build(root, argument):
    log = open(os.path.join(root, "montador.log"), "a", encoding="utf-8", errors="replace")
    screen = Screen(log)
    screen.note(f"\n===== {time.strftime('%d/%m/%Y %H:%M:%S')} Python {sys.version.split()[0]}, {os.cpu_count()} processadores, "
                f"{free_memory() / GB:.1f} GB de memória livre")
    try:
        game = game_folder(argument)
        screen.note(f"jogo: {game}")
        screen.begin(1, "Conferindo o jogo")
        exe = check_game(game)
        free = shutil.disk_usage(root).free
        if free < 1.5 * GB and not os.path.exists(os.path.join(root, "trabalho", "nfsmw.aarch64")):
            raise Stop(f"Falta espaço no disco do montador: são precisos 1,5 GB para trabalhar e há {free / GB:.1f} GB.")
        builder = Builder(root, screen)
        screen.end("ok")
        screen.begin(2, "Traduzindo o jogo")
        builder.translate(exe)
        screen.begin(3, "Compilando")
        builder.compile()
        screen.begin(4, "Montando a pasta")
        builder.assemble(game)
    except Stop as problem:
        screen.note(f"PAROU: {problem}")
        print(f"\n\nNão deu certo.\n{problem}\nDetalhes: {os.path.join(root, 'montador.log')}")
        return 1
    except KeyboardInterrupt:
        print("\n\nInterrompido. Rode de novo para continuar de onde parou.")
        return 1
    except Exception as problem:  # noqa: BLE001 - whatever it is, the player gets a line and the log the rest
        screen.note(traceback.format_exc())
        print(f"\n\nNão deu certo: {problem}\nDetalhes: {os.path.join(root, 'montador.log')}")
        return 1
    print(f"\nPronto! Copie tudo o que está dentro de\n  {os.path.join(root, 'pronto')}\npara a pasta roms\\ports do cartão do console.")
    return 0


def main():
    if hasattr(sys.stdout, "reconfigure"):
        sys.stdout.reconfigure(encoding="utf-8", errors="replace")
    root = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))   # port/montador/montar.py
    print("Montador do Need for Speed: Most Wanted para o console\n")
    argument = " ".join(sys.argv[1:])
    if not argument:
        print("Arraste a pasta do jogo para esta janela (ou cole o caminho) e aperte Enter:")
        try:
            argument = input("> ")
        except EOFError:
            argument = ""
        print()
    return build(root, argument)


if __name__ == "__main__":
    sys.exit(main())
