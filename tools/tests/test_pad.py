# SPDX-License-Identifier: GPL-3.0-or-later
# SPDX-FileCopyrightText: 2026 alternateAP30firmware contributors
"""The pages made for the player's keys (ui/pad.c, home.c, music.c) in the simulator, on a small
library of tagged files: the Home launcher and its destinations, the artists and their letters,
an artist's albums beside their songs, Start to what plays from everywhere, Select as each
page's one direct action, the way back from the play screen, and the memory after many visits."""
import shutil
import struct
import subprocess
import wave
from pathlib import Path

import pytest

ROOT = Path(__file__).resolve().parents[2]
SIM = ROOT / "build/host/ap30-sim"
TOOL = ROOT / "build/host/ap30-lib"
pytestmark = [pytest.mark.skipif(not SIM.is_file(), reason="host build not present (cmake --preset host)"),
              pytest.mark.skipif(not shutil.which("flac"), reason="the flac encoder is not installed")]

JUMP = "key A 200\n"
OPEN_MUSIC = JUMP + "key A\n"
OPEN_BT = "key RIGHT\n" * 2 + JUMP
OPEN_SETTINGS = "key RIGHT\n" * 4 + JUMP

# artist, album, year, titles in track order
LIBRARY = [("Abba", "One", 1971, ["Ring", "Waterloo"]),
           ("Bach", "Cantatas", 1950, ["Wachet auf", "Jesu", "Ich habe genug"]),
           ("Bach", "Suites", 1960, ["Air", "Badinerie"]),
           ("Zappa", "Hot", 1969, ["Peaches"])]


@pytest.fixture(scope="module")
def image(tmp_path_factory):
    d = tmp_path_factory.mktemp("padlib")
    music = d / "music"
    music.mkdir()
    data = bytes(8000 * 4)
    wav = d / "s.wav"
    wav.write_bytes(b"RIFF" + struct.pack("<I", 36 + len(data)) + b"WAVEfmt " +
                    struct.pack("<IHHIIHH", 16, 1, 2, 44100, 176400, 4, 16) + b"data" + struct.pack("<I", len(data)) + data)
    n = 0
    for artist, album, year, titles in LIBRARY:
        for k, title in enumerate(titles, 1):
            n += 1
            subprocess.run(["flac", "-s", "-f", f"--tag=ARTIST={artist}", f"--tag=ALBUM={album}", f"--tag=DATE={year}",
                            f"--tag=TITLE={title}", f"--tag=TRACKNUMBER={k}", wav, "-o", music / f"f{n:02}.flac"],
                           check=True, capture_output=True)
    img = d / "int.img"
    subprocess.run([TOOL, "mkdisk", img, "64", music], check=True, capture_output=True)
    subprocess.run([TOOL, "build", img], check=True, capture_output=True)
    return img


def sim(tmp_path, image, script, *args):
    shutil.copy(image, tmp_path / "int.img")
    (tmp_path / "s.txt").write_text(script)
    r = subprocess.run([SIM, "--no-bezel", "--int", "int.img", "--rw", *args, "s.txt"],
                       cwd=tmp_path, check=True, capture_output=True, text=True)
    return [b.splitlines() for b in r.stdout.split("\n\n")]


def pad(block):
    """A `pad` line as (page, top bar, keys, what the page shows)"""
    line = next(x for x in block if x.startswith("pad "))
    head, top, keys, rest = [p.strip() for p in line.split(" | ", 3)]
    return head.split()[1], top, keys, rest


def test_home(tmp_path, image):
    out = sim(tmp_path, image, "pad\nkey RIGHT 60\npad\nwait 125\npad\nkey A 60\npad\nkey B\npad\n")
    page, top, keys, shows = pad(out[0])
    assert page == "home" and "nothing" in top and shows == "at Music; x=36; standing"
    assert keys == "keys: A=Jump B=- SELECT=(shuffle)"
    assert pad(out[1])[3].startswith("at Games;") and pad(out[1])[3].endswith("walking")
    assert pad(out[2])[3] == "at Games; x=92; standing"
    assert pad(out[3])[3].endswith("jumping")
    assert pad(out[4])[3] == "at Games; x=92; standing"


def test_home_menu_and_back(tmp_path, image):
    out = sim(tmp_path, image, JUMP + "pad\nkey DOWN\nkey A\ntext\nkey B\npad\nkey B\npad\n"
              + "key RIGHT\n" * 5 + "wait 120\npad\n" + JUMP + "pad\nkey B\npad\nkey START\npad\n")
    assert pad(out[0])[0] == "music" and "Favourites / Shuffle all" in pad(out[0])[3]
    assert "| Favourites" in out[1]
    assert pad(out[2])[0] == "music"
    assert pad(out[3])[3] == "at Music; x=36; standing"
    assert pad(out[4])[3] == "at Settings; x=260; standing"
    assert pad(out[5])[0] == "settings"
    assert pad(out[6])[3] == "at Settings; x=260; standing"
    assert "message: Nothing is playing" in out[7][0]


def test_game_block_opens_rom_folder(tmp_path, image):
    files = tmp_path / "files"
    roms = files / "ROMS"
    roms.mkdir(parents=True)
    (roms / "Demo.gb").write_bytes(b"test")
    card = tmp_path / "card.img"
    subprocess.run([TOOL, "mkdisk", card, "64", files], check=True, capture_output=True)
    out = sim(tmp_path, image, "key RIGHT\n" + JUMP + "text\nkey B\npad\n", "--card", str(card))
    assert "| Games" in out[0] and "| Demo.gb" in out[0]
    assert pad(out[1])[3] == "at Games; x=92; standing"


def test_directory_navigation_and_playback_queue(tmp_path, image):
    root = tmp_path / "card"
    parent = root / "Music" / "Folder A"
    tracks = [parent / "01 First.wav", parent / "02 Second.wav", parent / "Archive" / "Nested.wav",
              root / "Music" / "Folder Z" / "Other.wav"]
    for path in tracks:
        path.parent.mkdir(parents=True, exist_ok=True)
        with wave.open(str(path), "wb") as wav:
            wav.setparams((1, 2, 44100, 0, "NONE", "not compressed"))
            wav.writeframes(bytes(1024))
    (parent / "Test.gb").write_bytes(b"ROM")

    card = tmp_path / "card.img"
    internal = tmp_path / "indexed.img"
    shutil.copyfile(image, internal)
    subprocess.run([TOOL, "mkdisk", card, "64", root], check=True, capture_output=True)
    subprocess.run([TOOL, "build", internal, card], check=True, capture_output=True)

    enter = "key A\n"
    back = "key B\n"
    down = "key DOWN\n"
    text = "wait 300\ntext\n"
    open_directory = JUMP + "key UP\npad\n" + enter
    out = sim(tmp_path, internal, open_directory + text + down + enter + text + enter + text
              + enter + text + enter + text + enter + text + back * 2 + text
              + down + enter + text + "key RIGHT\n" + text + "key RIGHT\n" + text
              + back * 2 + down + enter + enter + text,
              "--card", str(card))
    assert "Directory; selected Directory" in pad(out[0])[3]
    assert {"| Directory", "| Internal memory", "| Card"}.issubset(out[1])
    assert {"| Card", "| Music"}.issubset(out[2])
    assert {"| Music", "| Folder A", "| Folder Z"}.issubset(out[3])
    assert "| Folder A" in out[4] and "| Archive" in out[4] and "| Test.gb" not in out[4]
    assert {"| Archive", "| Nested.wav"}.issubset(out[5])
    assert "| 1/1" in out[6] and any("Nested" in line for line in out[6])
    assert "| Folder A" in out[7]
    assert "| 1/2" in out[8] and any("01 First" in line for line in out[8])
    for block in out[9:11]:
        assert "| 2/2" in block and any("02 Second" in line for line in block)
    assert "| 1/1" in out[11] and any("Other" in line for line in out[11])


def test_directory_when_folders_is_the_default_browse_mode(tmp_path, image):
    script = OPEN_SETTINGS + "key LEFT\nkey B\n" + "key LEFT\n" * 4 + JUMP + "pad\nkey A\ntext\n"
    menu, directories, *_ = sim(tmp_path, image, script)
    assert pad(menu)[3] == "Music: Directory / Favourites / Shuffle all; selected Directory"
    assert {"| Directory", "| Internal memory"}.issubset(directories)


def test_artists_and_letters(tmp_path, image):
    out = sim(tmp_path, image, OPEN_MUSIC + "pad\nkey RIGHT\npad\nkey RIGHT\npad\nkey RIGHT\npad\nkey LEFT\npad\nkey LEFT\npad\nkey LEFT\npad\n"
              "key DOWN\nkey DOWN\nkey DOWN\npad\nkey UP\npad\nkey B\npad\nkey B\npad\n")
    page, _, keys, shows = pad(out[0])
    assert page == "artists" and keys == "keys: A=Open B=Back SELECT=(shuffle)"
    assert shows == "letter A (none before, B after); 1 of 3; [Abba] Bach / Zappa /"
    assert pad(out[1])[3].startswith("letter B (A before, Z after); 2 of 3;") and "[Bach]" in pad(out[1])[3]
    assert pad(out[2])[3].startswith("letter Z (B before, none after); 3 of 3;") and "[Zappa]" in pad(out[2])[3]
    assert pad(out[3])[3].startswith("letter Z (B before, none after); 3 of 3;")       # no letter after the last
    assert pad(out[4])[3].startswith("letter B (A before, Z after); 2 of 3;")
    assert pad(out[5])[3].startswith("letter A (none before, B after); 1 of 3;")
    assert pad(out[6])[3].startswith("letter A (none before, B after); 1 of 3;")
    assert pad(out[7])[3].startswith("letter Z (B before, none after); 3 of 3;")       # down stops at the last artist
    assert pad(out[8])[3].startswith("letter B (A before, Z after); 2 of 3;")
    assert pad(out[9])[0] == "music" and pad(out[10])[0] == "home"


def test_albums_beside_songs(tmp_path, image):
    to_bach = OPEN_MUSIC + "key DOWN\nkey A\n"
    out = sim(tmp_path, image, to_bach + "pad\nkey RIGHT\nkey RIGHT\nkey RIGHT\npad\nkey LEFT\npad\nkey DOWN\npad\nkey DOWN\nkey RIGHT\npad\n"
              "key A\nwait 600\ntext\nkey B\nwait 200\npad\nkey SELECT\nwait 600\ntext\nkey B\nkey UP\npad\nkey B\nkey B\nkey B\npad\n")
    page, _, keys, shows = pad(out[0])
    assert page == "albums" and keys == "keys: A=(play) B=Back SELECT=Whole album"
    assert shows == "Bach; album 1 of 2; song 1 of 3; albums: [Cantatas] Suites / ; songs: [1 Wachet auf] 2 Jesu / 3 Ich habe genug /"
    assert "song 3 of 3" in pad(out[1])[3] and "[3 Ich habe genug]" in pad(out[1])[3]   # right stops at the last song
    assert "song 2 of 3" in pad(out[2])[3]
    assert "album 2 of 2; song 1 of 2" in pad(out[3])[3] and "[Suites]" in pad(out[3])[3] and "[1 Air]" in pad(out[3])[3]
    assert "album 2 of 2; song 2 of 2" in pad(out[4])[3]        # down stops at the last album
    assert "| Badinerie" in out[5] and "| 2/2" in out[5]         # A: that song, the album as the queue
    assert pad(out[6])[0] == "albums" and "song 2 of 2" in pad(out[6])[3]       # B on the play screen: back here, as it was
    assert pad(out[6])[1].startswith("top: > Badinerie")        # ... and the top bar says what plays
    assert "| Air" in out[7] and "| 1/2" in out[7]               # Select: the whole album from its first song
    assert "album 1 of 2; song 1 of 3" in pad(out[8])[3]
    assert pad(out[9])[0] == "home"


def test_start_goes_to_what_plays(tmp_path, image):
    play = OPEN_MUSIC + "key A\nkey A\nwait 600\nkey B\n"             # Abba's first song plays; back on its albums page
    out = sim(tmp_path, image, play + "key START\nwait 300\ntext\nkey START\nwait 300\ntext\nkey B\npad\n"     # from a page, and not again there
              "key B\nkey B\nkey B\nkey START\nwait 300\ntext\nkey B\npad\n"                                           # from Home
              + OPEN_BT + "key START\nwait 300\ntext\nkey B\nwait 200\ntext\nkey B\npad\n")               # from a list: back to the list
    assert "| Now playing" in out[0] and "| Ring" in out[0]
    assert "| Now playing" in out[1]                            # Start on the play screen does nothing
    assert pad(out[2])[0] == "albums"
    assert "| Now playing" in out[3]
    assert pad(out[4])[0] == "home"
    assert "| Now playing" in out[5]
    assert "| Bluetooth" in out[6] and "| Now playing" not in out[6]
    assert pad(out[7])[0] == "home"


def test_select_shuffles(tmp_path, image):
    out = sim(tmp_path, image, "key SELECT\nwait 600\ntext\nkey B\npad\n" + OPEN_MUSIC + "key DOWN\nkey SELECT\nwait 600\ntext\n")
    assert "| Now playing" in out[0] and any(x.endswith("/8") for x in out[0])  # Home: every song in the queue
    assert pad(out[1])[0] == "home" and pad(out[1])[1].startswith("top: > ")
    assert "| Now playing" in out[2] and any(x.endswith("/5") for x in out[2]) and "| Bach" in out[2]  # an artist's songs


def test_usb_disk_and_loader_are_the_last_settings(tmp_path, image):
    r = sim(tmp_path, image, OPEN_SETTINGS + "key UP\npad\nkey UP\npad\nkey A\npad\nkey DOWN\nkey A\n")
    assert "Diagnostics=Keys, pins / Version=" in pad(r[0])[3] and "Equaliser" not in pad(r[0])[3]
    assert "USB disk=Music, games / [Loader mode=USB]" in pad(r[0])[3]
    assert "[USB disk=Music, games] Loader mode=USB" in pad(r[1])[3]
    assert pad(r[1])[2] == "keys: A=Connect B=Back SELECT=-"
    assert any("Not in this build" in line for line in r[2])   # the simulator cannot enter USB Disk
    assert any("loader asked" in line for block in r for line in block)


def test_settings_page(tmp_path, image):
    out = sim(tmp_path, image, OPEN_SETTINGS + "pad\nkey RIGHT\npad\nkey LEFT\nkey LEFT\npad\nkey RIGHT\nkey RIGHT\nkey SELECT\npad\n"
              "key RIGHT\nkey DOWN\nkey A\nkey DOWN\nkey LEFT\npad\nkey UP\nkey UP\nkey UP\npad\nkey B\npad\n" + "key LEFT\n" * 4 + OPEN_MUSIC + "text\nkey B\npad\nkey B\npad\n")
    page, _, keys, shows = pad(out[0])
    assert page == "settings" and keys == "keys: A=- B=Back SELECT=As it was"
    assert shows.startswith("[Browse music by=Artists] Play order=In order / Screen off after=30 s / Game picture=Fit /")
    assert "[Browse music by=Albums]" in pad(out[1])[3]
    assert "[Browse music by=Folders]" in pad(out[2])[3]        # left from the first: round to the last
    assert "[Browse music by=Artists]" in pad(out[3])[3]        # Select: as it was when the page was opened
    assert "Browse music by=Albums / " in pad(out[4])[3] and "Play order=Shuffle / " in pad(out[4])[3]   # A changes too
    assert "[Screen off after=15 s]" in pad(out[4])[3]          # the times in the order of their length
    assert "[Loader mode=" in pad(out[5])[3] and pad(out[5])[2] == "keys: A=Restart B=Back SELECT=-"  # up from the first: the last
    assert pad(out[6])[0] == "home" and "at Settings" in pad(out[6])[3]
    assert "| Cantatas" in out[7] and "| Suites" in out[7]      # Music now opens the list of all albums
    assert pad(out[8])[0] == "music" and pad(out[9])[0] == "home"


def test_memory_given_back(tmp_path, image):
    trip = OPEN_MUSIC + "key DOWN\nkey A\nkey DOWN\nkey RIGHT\nkey B\nkey B\nkey B\n"
    out = sim(tmp_path, image, trip * 2 + "wait 2000\nmem\n" + trip * 20 + "wait 2000\nmem\n")       # (the first visits fill LVGL's small caches)
    assert out[0] == out[1] and out[0][0].startswith("mem free")


def test_theme_switching_and_persistence(tmp_path, image):
    select_theme = OPEN_SETTINGS + "key DOWN\n" * 4
    result = sim(tmp_path, image, select_theme + "pad\nshot night.ppm\nkey RIGHT\npad\nshot brick.ppm\n"
                 "key A\npad\nshot workshop.ppm\nkey SELECT\npad\nkey LEFT\npad\nwait 1500\n")
    for block, name in zip(result, ("Night signs", "Brick board", "Workshop", "Night signs", "Workshop")):
        assert f"[Theme={name}]" in pad(block)[3]
        assert pad(block)[2] == "keys: A=Change B=Back SELECT=Undo"
    shots = {(tmp_path / f"{name}.ppm").read_bytes() for name in ("night", "brick", "workshop")}
    assert len(shots) == 3

    restarted = subprocess.run([SIM, "--no-bezel", "--int", "int.img", "--rw"], cwd=tmp_path,
                               input=select_theme + "pad\n", check=True, capture_output=True, text=True)
    assert "[Theme=Workshop]" in restarted.stdout


def test_start_steps_the_order_on_the_play_screen(tmp_path, image):
    # there Start is free (it brings one there from everywhere else): the order played, as its picture says
    out = sim(tmp_path, image, OPEN_MUSIC + "key A\nkey A\nwait 600\nkey START\nwait 200\ntext\nkey START\nwait 200\ntext\n"
              "key START\nkey START\nwait 200\ntext\nkey B\nkey B\nkey B\nkey B\n" + OPEN_SETTINGS + "pad\n")
    assert "| Shuffle" in out[0] and "| Now playing" in out[0]
    assert "| Repeat" in out[1]
    assert "| In order" in out[2]                # four presses: round again
    assert "Play order=In order" in out[3][0]   # Settings shows the same setting
