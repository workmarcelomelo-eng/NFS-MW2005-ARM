"""The Windows builder (montador/montar.py): what it refuses, what it copies, and going on from where it stopped."""
import hashlib
import io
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
