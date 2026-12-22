#!/usr/bin/env python3
"""Montador do port de Need for Speed: Most Wanted para Windows: gera a pasta pronta para o console a partir da sua
cópia do jogo. Aberto pela janela (janela.ps1); também: python montar.py "<pasta do jogo>" ["<pasta de saída>"].

Tudo fica dentro da pasta do montador: ferramentas/ (Python e compilador), port/ (o código), trabalho/ (o que se pode
apagar depois) e pronto/ (o resultado, se nenhuma outra pasta for escolhida). Rodar de novo continua de onde parou.

A janela usa dois modos, com as pastas em um arquivo JSON {"jogo": ..., "saida": ...}:
    --conferir <arquivo>   diz se as pastas servem, em uma linha JSON
    --janela <arquivo>     monta, com uma linha JSON por novidade
"""
import ctypes
import hashlib
import json
import os
import re
import shutil
import struct
import subprocess
import sys
import tempfile
import threading
import time
import traceback
from concurrent.futures import ThreadPoolExecutor, as_completed

SPEED_SHA1 = "eb0a5d2c505ca0f18dee1c33988a1de413a0c824"
NEEDED = ("GLOBAL", "CARS", "TRACKS", "SOUND")
# what goes to the console: the game's own folders and speed.exe; mods, the uninstaller and anything personal stay
COPIED = {"speed.exe", "global", "cars", "tracks", "sound", "frontend", "languages", "movies", "nis", "subtitles", "credits", "memcard"}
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

    def progress(self, text, fraction=None):
        if self.live:
            print("\r" + self.text.ljust(44, ".") + " " + text.ljust(26), end="", flush=True)

    def end(self, text=None):
        s = int(time.time() - self.started)
        took = f"{s // 60} min {s % 60} s" if s >= 60 else f"{s} s"
        text = text or f"ok ({took})"
        self.note(f"   {text}, {took}")
        print(("\r" + self.text.ljust(44, ".") if self.live else "") + " " + text.ljust(26), flush=True)


    def failed(self, text):
        print(f"\n\nNão deu certo.\n{text}\nDetalhes: {self.log.name}")

    def finished(self, place):
        print(f"\nPronto! O jogo está em\n  {place}")
        if os.path.basename(place).lower() != "ports":
            print("Copie tudo o que está dentro dela para a pasta ports (ou roms\\ports) do cartão do console.")


class WindowScreen(Screen):
    """The same news as JSON lines, for the window."""

    # where each step begins and ends in the whole bar, from the time each one takes
    PARTS = {1: (0, 1), 2: (1, 47), 3: (47, 88), 4: (88, 100)}

    def __init__(self, log):
        super().__init__(log)
        self.step = 1

    def send(self, **news):
        print(json.dumps(news), flush=True)

    def place(self, fraction):
        a, b = self.PARTS[self.step]
        return round(a + (b - a) * min(max(fraction, 0), 1), 1)

    def begin(self, number, text):
        self.step, self.started = number, time.time()
        self.note(f"== {number}/4 {text} ")
        self.send(etapa=number, total=self.place(0), texto="")

    def progress(self, text, fraction=None):
        if fraction is not None:
            self.send(etapa=self.step, total=self.place(fraction), texto=text)

    def end(self, text=None):
        self.note(f"   {text or 'ok'}, {int(time.time() - self.started)} s")
        self.send(etapa=self.step, total=self.place(1), texto=text or "ok")

    def failed(self, text):
        self.send(erro=text)

    def finished(self, place):
        self.send(pronto=place)


# what the translator says, and the part of its time gone by then (measured on a PC with 6 cores)
MARKS = (("Discovery round 2", 0.3), ("Data scan: probed", 0.38), ("Successfully disassembled", 0.43), (" functions in ", 0.76),
         ("x87 stack in locals", 0.86), (" lifted (", 0.97))


def glide(reached, seconds):
    """Between two marks the bar keeps moving, slower and slower, and never gets to the next one."""
    ahead = min([f for _, f in MARKS if f > reached] + [1.0])
    return reached + 0.95 * (ahead - reached) * (1 - 1 / (1 + seconds / 50))


def translation_fraction(line):
    """How far the translation is, from what the translator says; None when the line does not tell."""
    m = re.search(r"Disassembling function (\d+)/(\d+)", line)
    if m:
        return 0.04 + 0.24 * int(m[1]) / int(m[2])
    for text, fraction in MARKS:
        if text in line:
            return fraction
    return None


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


def is_card_root(path):
    """The top of a removable drive."""
    if os.name != "nt" or os.path.splitdrive(path)[1] not in ("", "\\", "/"):
        return False
    return ctypes.windll.kernel32.GetDriveTypeW(os.path.splitdrive(path)[0] + "\\") == 2


def destination(path):
    """Where the game goes for the folder the player chose: the ports folder, when that is a card or its roms folder."""
    path = os.path.abspath(path)
    for names in (("roms", "ports"), ("ports",)):
        place = path
        for name in names:
            place = place and os.path.isdir(place) and find(place, name)
        if place and os.path.isdir(place):
            return place
    if is_card_root(path):
        raise Stop("Não achei a pasta ports neste cartão. Se ele tem mais de uma unidade no Windows, escolha a que guarda os jogos.")
    return path


def inside(path, folder):
    path, folder = (os.path.normcase(os.path.realpath(p)) for p in (path, folder))
    return path == folder or path.startswith(folder.rstrip("\\/") + os.sep)


def game_files(game):
    """[(path, size)] of what goes to the console, the path from the game's folder."""
    found = []
    for entry in sorted(os.listdir(game)):
        if entry.lower() not in COPIED:
            continue
        top = os.path.join(game, entry)
        paths = [top] if os.path.isfile(top) else [os.path.join(d, f) for d, _, fs in os.walk(top) for f in fs]
        found += [(os.path.relpath(p, game), os.path.getsize(p)) for p in paths]
    return found


def check_output(game, chosen):
    """The folder to write to, once it is known to take the game."""
    if not (chosen or "").strip():
        raise Stop("Escolha onde salvar.")
    place = destination(chosen.strip().strip('"'))
    if inside(place, game):
        raise Stop("A saída não pode ficar dentro da pasta do jogo.")
    base = place
    while not os.path.exists(base) and os.path.dirname(base) != base:
        base = os.path.dirname(base)
    try:
        with tempfile.TemporaryFile(dir=base):
            pass
    except OSError as problem:
        raise Stop(f"Não consigo gravar em {place}. O cartão está travado, cheio ou foi removido?") from problem
    data = os.path.join(place, "nfsmw", "gamedata")
    need = sum(size for name, size in game_files(game) if not same_file(os.path.join(game, name), os.path.join(data, name)))
    free = shutil.disk_usage(base).free
    if need + 200 * MB > free:
        raise Stop(f"Falta espaço em {place}: são precisos {(need + 200 * MB) / GB:.1f} GB livres e há {free / GB:.1f} GB.")
    return place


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
    def __init__(self, root, screen, compiler=None, output=None):
        # Relative paths from here on: the compiler never sees the accents or spaces of the player's folder names.
        output = output and os.path.abspath(output)
        os.chdir(root)
        self.root, self.screen, self.log = root, screen, screen.log
        self.compiler = compiler or "ferramentas/gcc/bin/aarch64-none-linux-gnu-"
        self.work, self.ready = "trabalho", output or "pronto"
        os.makedirs(self.work, exist_ok=True)

    def tool(self, name):
        path = self.compiler + name + (".exe" if os.name == "nt" else "")
        return os.path.normpath(path) if "/" in path else path

    def run(self, args, env=None, news=None):
        """Runs a step of the translation with its output in the log; a failure stops the builder."""
        self.screen.note("> " + " ".join(args))
        with subprocess.Popen(args, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, stdin=subprocess.DEVNULL, env=env,
                              encoding="utf-8", errors="replace", creationflags=LOW_PRIORITY | NO_WINDOW) as r:
            for line in r.stdout:
                self.screen.note(line)
                if news:
                    news(line)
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
        done, reached = threading.Event(), [0.0, time.time()]

        def news(line):
            fraction = translation_fraction(line) or 0
            if fraction > reached[0]:
                reached[:] = [fraction, time.time()]

        def clock():
            while not done.wait(1):
                fraction = glide(reached[0], time.time() - reached[1])
                self.screen.progress(f"{int(100 * fraction)}%", fraction)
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
            self.run(python + [lift + "/run_lift.py", "catalog", analysis, w + "/seeds_all.json", w + "/catalog.json"], env, news)
            shutil.rmtree("port/gen", ignore_errors=True)
            self.run(python + [lift + "/run_lift.py", "lift", analysis, w + "/catalog.json", "port/gen"], env, news)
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
                self.screen.progress(f"{finished} de {len(files)}", finished / (len(files) + 2))
        for item in failed:          # one at a time: a lack of memory or an antivirus may have been the cause
            error = self.compile_one(plan, item)
            if error:
                self.screen.note(f"falhou de novo: {item[0]}\n{error}")
                raise Stop(f"O arquivo {item[0]} não compilou.")
        self.screen.progress("juntando tudo", len(files) / (len(files) + 2))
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
        copies = [(os.path.join(game, name), os.path.join(data, name), size) for name, size in game_files(game)]
        pending = [c for c in copies if not same_file(c[0], c[1])]
        size = sum(c[2] for c in pending)
        free = shutil.disk_usage(self.ready).free
        if size + 200 * MB > free:
            raise Stop(f"Falta espaço no disco: são precisos {(size + 200 * MB) / GB:.1f} GB livres e há {free / GB:.1f} GB.")
        done = 0
        for source, target_file, _ in pending:
            os.makedirs(os.path.dirname(target_file), exist_ok=True)
            shutil.copy2(source, target_file + ".parte")
            os.replace(target_file + ".parte", target_file)
            done += os.path.getsize(target_file)
            self.screen.progress(f"{done / GB:.1f} de {size / GB:.1f} GB", done / max(size, 1))
        for name in os.listdir("port/package"):
            place = self.ready if name == "NFSMW.sh" else target
            if name == "nfsmw.cfg" and os.path.exists(os.path.join(place, name)):
                continue          # the player's own settings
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


def keep_awake(on):
    """The PC does not go to sleep in the middle; the screen may turn off."""
    if os.name == "nt":
        ctypes.windll.kernel32.SetThreadExecutionState(0x80000001 if on else 0x80000000)


def build(root, argument, output=None, screen_type=Screen):
    log = open(os.path.join(root, "montador.log"), "a", encoding="utf-8", errors="replace")
    screen = screen_type(log)
    screen.note(f"\n===== {time.strftime('%d/%m/%Y %H:%M:%S')} Python {sys.version.split()[0]}, {os.cpu_count()} processadores, "
                f"{free_memory() / GB:.1f} GB de memória livre")
    keep_awake(True)
    try:
        game = game_folder(argument)
        screen.note(f"jogo: {game}")
        screen.begin(1, "Conferindo o jogo")
        exe = check_game(game)
        place = check_output(game, output or os.path.join(root, "pronto"))
        screen.note(f"saída: {place}")
        free = shutil.disk_usage(root).free
        if free < 1.5 * GB and not os.path.exists(os.path.join(root, "trabalho", "nfsmw.aarch64")):
            raise Stop(f"Falta espaço no disco deste programa: são precisos 1,5 GB para trabalhar e há {free / GB:.1f} GB.")
        builder = Builder(root, screen, output=place)
        screen.end("ok")
        screen.begin(2, "Traduzindo o jogo")
        builder.translate(exe)
        screen.begin(3, "Compilando")
        builder.compile()
        screen.begin(4, "Montando a pasta")
        builder.assemble(game)
    except Stop as problem:
        screen.note(f"PAROU: {problem}")
        screen.failed(str(problem))
        return 1
    except KeyboardInterrupt:
        print("\n\nInterrompido. Rode de novo para continuar de onde parou.")
        return 1
    except Exception as problem:  # noqa: BLE001 - whatever it is, the player gets a line and the log the rest
        screen.note(traceback.format_exc())
        screen.failed(str(problem) or type(problem).__name__)
        return 1
    finally:
        keep_awake(False)
    screen.finished(place)
    return 0


def check(request):
    """What the window shows under each folder, before anything is done."""
    answer = {"jogo_ok": False, "jogo": "", "saida_ok": False, "saida": "", "destino": ""}
    game = None
    try:
        game = game_folder(request.get("jogo"))
        check_game(game)
        answer["jogo_ok"], answer["jogo"] = True, "Jogo encontrado, versão certa."
    except (Stop, OSError) as problem:
        answer["jogo"] = str(problem)
    try:
        if answer["jogo_ok"]:
            answer["destino"] = check_output(game, request.get("saida"))
            answer["saida_ok"] = True
        elif (request.get("saida") or "").strip():
            answer["destino"] = destination(request["saida"])
    except (Stop, OSError) as problem:
        answer["saida"] = str(problem)
    print(json.dumps(answer), flush=True)
    return 0


def main(arguments=None):
    arguments = sys.argv[1:] if arguments is None else arguments
    root = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))   # port/montador/montar.py
    if len(arguments) == 2 and arguments[0] in ("--conferir", "--janela"):
        with open(arguments[1], encoding="utf-8-sig") as f:
            request = json.load(f)
        if arguments[0] == "--conferir":
            return check(request)
        return build(root, request.get("jogo"), request.get("saida"), WindowScreen)
    if hasattr(sys.stdout, "reconfigure"):
        sys.stdout.reconfigure(encoding="utf-8", errors="replace")
    print("COMPILE SEU NFS MW\n")
    game, output = (list(arguments) + ["", ""])[:2]
    if not game:
        print("Arraste a pasta do jogo para esta janela (ou cole o caminho) e aperte Enter:")
        try:
            game = input("> ")
        except EOFError:
            game = ""
        print()
    return build(root, game, output)


if __name__ == "__main__":
    sys.exit(main())
