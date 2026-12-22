"""The Windows builder (montador/montar.py): what it refuses, what it copies, and going on from where it stopped."""
import hashlib
import io
import json
import os
import sys

import pytest

sys.path.insert(0, os.path.join(os.path.dirname(__file__), "..", "montador"))
import montar  # noqa: E402


@pytest.fixture
def game(tmp_path, monkeypatch):
    folder = tmp_path / "Jogo é meu"
    for name in ("Global", "CARS/BMW", "TRACKS", "SOUND", "Uninstall"):
        (folder / name).mkdir(parents=True)
    (folder / "SPEED.EXE").write_bytes(b"exe")
    (folder / "CARS/BMW/GEOMETRY.BIN").write_bytes(b"car")
    (folder / "Uninstall/x.txt").write_bytes(b"x")
    (folder / "fotos").mkdir()
    (folder / "fotos/minha.jpg").write_bytes(b"x")
    (folder / "dinput8.dll").write_bytes(b"mod")
    monkeypatch.setattr(montar, "SPEED_SHA1", hashlib.sha1(b"exe").hexdigest())
    return folder


@pytest.fixture
def builder(tmp_path, monkeypatch):
    root = tmp_path / "montador"
    (root / "port/package").mkdir(parents=True)
    for name in ("NFSMW.sh", "nfsmw.cfg", "check_gamedata.sh"):
        (root / "port/package" / name).write_bytes(name.encode())
    monkeypatch.chdir(tmp_path)
    b = montar.Builder(str(root), montar.Screen(io.StringIO()))
    (root / "trabalho/nfsmw.aarch64").write_bytes(b"program")
    return b


def test_accepts_names_in_any_case(game):
    assert os.path.basename(montar.check_game(str(game))) == "SPEED.EXE"


def test_refuses_another_version(game):
    (game / "SPEED.EXE").write_bytes(b"other")
    with pytest.raises(montar.Stop, match="outra versão"):
        montar.check_game(str(game))


def test_says_what_is_missing(game):
    (game / "TRACKS").rmdir()
    with pytest.raises(montar.Stop, match="TRACKS"):
        montar.check_game(str(game))


def test_folder_may_be_quoted_or_the_exe_itself(game):
    assert montar.game_folder(f'"{game}"') == str(game)
    assert montar.game_folder(str(game / "SPEED.EXE")) == str(game)
    with pytest.raises(montar.Stop):
        montar.game_folder("  ")


def test_ready_folder(game, builder):
    builder.assemble(str(game))
    names = sorted(os.path.relpath(os.path.join(d, f), "pronto").replace("\\", "/") for d, _, fs in os.walk("pronto") for f in fs)
    assert names == ["NFSMW.sh", "nfsmw/check_gamedata.sh", "nfsmw/gamedata/CARS/BMW/GEOMETRY.BIN", "nfsmw/gamedata/SPEED.EXE",
                     "nfsmw/nfsmw.aarch64", "nfsmw/nfsmw.cfg"]


def test_second_time_copies_only_what_changed(game, builder, monkeypatch):
    builder.assemble(str(game))
    copied = []
    real = montar.shutil.copy2
    monkeypatch.setattr(montar.shutil, "copy2", lambda s, d: (copied.append(os.path.basename(s)), real(s, d)))
    (game / "CARS/BMW/GEOMETRY.BIN").write_bytes(b"another car")
    builder.assemble(str(game))
    assert copied == ["GEOMETRY.BIN"]


def test_no_space_is_said_before_copying(game, builder, monkeypatch):
    monkeypatch.setattr(montar.shutil, "disk_usage", lambda p: type("U", (), {"free": 1000})())
    with pytest.raises(montar.Stop, match="espaço"):
        builder.assemble(str(game))
    assert not os.path.exists("pronto/nfsmw/gamedata/SPEED.EXE")


def test_jobs_follow_memory_and_processors():
    assert montar.jobs_for(12, 32 * montar.GB) == 11
    assert montar.jobs_for(12, 4 * montar.GB) == 4
    assert montar.jobs_for(1, 500 * montar.MB) == 1


def test_wrong_program_is_refused(tmp_path):
    (tmp_path / "p").write_bytes(b"MZ" + bytes(100))
    with pytest.raises(montar.Stop):
        montar.check_binary(str(tmp_path / "p"))


def test_card_root_goes_to_its_ports_folder(tmp_path):
    (tmp_path / "rom/ports").mkdir(parents=True)
    (tmp_path / "a/ROMS/Ports").mkdir(parents=True)
    assert montar.destination(str(tmp_path / "rom")) == str(tmp_path / "rom/ports")
    assert montar.destination(str(tmp_path / "a")) == str(tmp_path / "a/ROMS/Ports")
    assert montar.destination(str(tmp_path / "a/ROMS/Ports")) == str(tmp_path / "a/ROMS/Ports")


def test_any_other_folder_is_used_as_it_is(tmp_path):
    assert montar.destination(str(tmp_path / "nova pasta")) == str(tmp_path / "nova pasta")


def test_card_without_ports_is_refused(tmp_path, monkeypatch):
    monkeypatch.setattr(montar, "is_card_root", lambda p: True)
    with pytest.raises(montar.Stop, match="ports"):
        montar.destination(str(tmp_path))


def test_output_inside_the_game_is_refused(game):
    with pytest.raises(montar.Stop, match="dentro da pasta do jogo"):
        montar.check_output(str(game), str(game / "CARS"))


def test_output_that_cannot_be_written_is_refused(game, tmp_path):
    (tmp_path / "arquivo").write_bytes(b"x")
    with pytest.raises(montar.Stop, match="gravar"):
        montar.check_output(str(game), str(tmp_path / "arquivo"))


def test_check_leaves_nothing_behind(game, tmp_path):
    montar.check_output(str(game), str(tmp_path / "nova/pasta"))
    assert not (tmp_path / "nova").exists()


def test_update_keeps_settings_and_save_of_the_card(game, builder, tmp_path):
    builder.ready = str(tmp_path / "cartao")
    builder.assemble(str(game))
    (tmp_path / "cartao/nfsmw/nfsmw.cfg").write_bytes(b"mine")
    save = tmp_path / "cartao/nfsmw/gamedata/Documents/save"
    save.parent.mkdir()
    save.write_bytes(b"career")
    builder.assemble(str(game))
    assert (tmp_path / "cartao/nfsmw/nfsmw.cfg").read_bytes() == b"mine"
    assert save.read_bytes() == b"career"


def test_translation_progress_only_grows():
    lines = ["[*] speed.analysis.exe", "[*] Disassembling function 1000/26028...", "[*] Disassembling function 26000/26028...",
             "[*] Discovery round 2: 6287 new", "[*] 40082 functions in 174s", "[*] x87 stack in locals: 1/2", "[*] 40082 lifted (50s)"]
    seen = [f for f in map(montar.translation_fraction, lines) if f is not None]
    assert len(seen) == 6 and seen == sorted(seen) and 0 < seen[0] and seen[-1] < 1


def test_window_lines(capsys):
    screen = montar.WindowScreen(io.StringIO())
    screen.begin(3, "Compilando")
    screen.progress("50 de 100", 0.5)
    screen.end()
    out = [json.loads(line) for line in capsys.readouterr().out.splitlines()]
    assert [o["etapa"] for o in out] == [3, 3, 3]
    assert out[0]["total"] < out[1]["total"] < out[2]["total"] <= 100
    assert out[1]["texto"] == "50 de 100"


def test_window_check(game, tmp_path, capsys):
    request = tmp_path / "pedido.json"
    request.write_text(json.dumps({"jogo": str(game), "saida": str(tmp_path / "sai")}), encoding="utf-8-sig")
    assert montar.main(["--conferir", str(request)]) == 0
    answer = json.loads(capsys.readouterr().out)
    assert answer["jogo_ok"] and answer["saida_ok"] and answer["destino"] == str(tmp_path / "sai")
    request.write_text(json.dumps({"jogo": str(tmp_path), "saida": ""}), encoding="utf-8")
    assert montar.main(["--conferir", str(request)]) == 0
    answer = json.loads(capsys.readouterr().out)
    assert not answer["jogo_ok"] and "speed.exe" in answer["jogo"] and not answer["saida_ok"]


def test_bar_moves_between_marks_without_passing_the_next():
    seen = [montar.glide(0.43, seconds) for seconds in (0, 10, 60, 600, 100000)]
    assert seen[0] == 0.43 and seen == sorted(seen) and seen[2] > 0.55 and seen[-1] < 0.76
