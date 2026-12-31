"""Exercise the packaged Z80 binary through ZealOS keyboard and file drivers."""
from pathlib import Path
import os
import shutil
import subprocess
import tempfile
import struct

ROOT = Path(__file__).resolve().parents[1]
ROM = Path(os.environ.get("ZSE_ROM", Path.home() / ".zeal8bit/roms/default.img")).resolve()
EMU = os.environ.get("ZSE_EMULATOR", "zeal-headless")
READY = "until _poll 100000000"


def session(files, events, args=""):
    with tempfile.TemporaryDirectory() as td:
        work = Path(td)
        shutil.copyfile(ROM, work / "rom.img")
        shutil.copyfile(ROOT / "bin/zse.bin", work / "zse.bin")
        # Disposable ZealFS volume with one startup script in block 2.
        image = bytearray(32768)
        image[:8] = bytes.fromhex("5a0210007d000007")
        image[224:256] = bytes.fromhex("806175746f657865632e7a730000000000020024000000202610060200170600")
        image[512:548] = b"set PATH=H:/bin,A:/\nexec H:/test.zs\n"
        (work / "eeprom.img").write_bytes(image)
        if "m.bin" in files:
            # The console has no mouse command. Redirect only the device name
            # in this disposable app copy to five-byte ZealOS mouse reports.
            app = work / "zse.bin"
            data = app.read_bytes()
            assert data.count(b"#MOUS") == 1
            app.write_bytes(data.replace(b"#MOUS", b"m.bin"))
        (work / "test.zs").write_text("cd H:/\n./zse.bin " + args + "\n")
        for name, data in files.items():
            (work / name).write_bytes(data)
        commands = ["run 8000000", READY]
        for event in events:
            if isinstance(event, tuple):
                name, *values = event
                commands.append("expect mem _" + name + " " + " ".join(map(str, values)))
            elif event.startswith(":"):
                commands.append(event[1:])
            else:
                for key in event.split():
                    for op in ("press", "release"):
                        commands.extend([op + " " + key, "run 350000", READY])
        commands.append("quit")
        p = subprocess.run([EMU, "--isolated", "--rom", "rom.img", "--eeprom", "eeprom.img",
                            "--hostfs", ".", "--map", str(ROOT / "bin/zse.map"), "--strict",
                            "--console"], cwd=work, text=True, input="\n".join(commands) + "\n",
                           capture_output=True, timeout=45)
        if p.returncode:
            raise AssertionError((p.stdout + p.stderr)[-1100:] + "\n" + str(events))
        return {f.name: f.read_bytes() for f in work.glob("*") if f.suffix in
                (".zts", ".ztp", ".bts", ".btp", ".ppm")}


def shifted(key):
    return [":press SHIFT", ":run 350000", key, ":release SHIFT", ":run 350000", ":" + READY]


def check_menus():
    events = [":frame 1000000 before.ppm", "F10", ":frame 1000000 menu.ppm",
              "DOWN", ":frame 1000000 moved.ppm",
              "RIGHT RIGHT RIGHT RIGHT RIGHT ESC", ("mode", 0),
              ":frame 1000000 restored.ppm", "F10 LEFT ENTER", ("mode", 4), "ESC",
              ":frame 1000000 help-restored.ppm"]
    for files, setup, args in (
        ({}, [], ""),
        ({"a.zts": bytes(range(256)), "a.ztp": bytes(512)}, ["ENTER G"], "a.zts"),
    ):
        out = session(files, setup + events, args)
        assert out["before.ppm"] == out["restored.ppm"]
        assert out["before.ppm"] == out["help-restored.ppm"]
        before = out["menu.ppm"][-320*240*3:]
        after = out["moved.ppm"][-320*240*3:]
        rows = [y for y in range(240) if before[y*960:(y+1)*960] != after[y*960:(y+1)*960]]
        assert rows and min(rows) >= 32 and max(rows) < 56

    # #MOUS reports open File, release, then select Open by clicking its row.
    packets = [(1, 28-160, 4-100), (0, 0, 0), (1, 0, 22)]
    reports = b"".join(struct.pack("<Bhh", *packet) for packet in packets)
    session({"m.bin": reports}, [":" + READY, ("mode", 1), ":" + READY,
                                 ":" + READY, ("mode", 6)])

    # The single divider pixel below the menu labels belongs to the tabs.
    # A click there must switch to Edit even while File is already open.
    packets = [(1, 35-160, 5-100), (0, 0, 0), (1, 85-35, 11-5), (0, 0, 0)]
    reports = b"".join(struct.pack("<Bhh", *packet) for packet in packets)
    out = session({"m.bin": reports}, [":" + READY, ("mode", 1), ":" + READY,
                  ":" + READY, ("mode", 1), ":" + READY, ":" + READY,
                  ":frame 1000000 edit.ppm"])
    plain = session({}, [":frame 1000000 plain.ppm"])["plain.ppm"][-320*240*3:]
    edit = out["edit.ppm"][-320*240*3:]
    for y in range(240):
        start = y * 960
        assert edit[start:start+71*3] == plain[start:start+71*3]
    assert edit != plain


def check_tiles():
    session({}, [("allocated", 1), *shifted("DELETE"), ("mode", 9), "ESC SPACE INSERT",
                 ("count", 2, 0), ("tile", 1, 0), ("pixels", 0), ("allocated", 1),
                 "U", ("count", 1, 0), ("pixels", 1), "J", ("pixels", 0),
                 "SPACE D", ("count", 3, 0), ("tile", 2, 0), ("pixels", 1)])
    session({}, ["F10 RIGHT RIGHT RIGHT ENTER", ("count", 2, 0), ("tile", 1, 0)])
    # Click the plus button after the initial thumbnail.
    session({"m.bin": struct.pack("<Bhh", 1, 49-160, 180-100)},
            [":" + READY, ("count", 2, 0), ("tile", 1, 0)])
    for size, palette in [(128, bytes(32)), (256, bytes(512))]:
        per_bank = 16384 // size
        for banks in (1, 2, 3):
            total = banks * per_bank
            raw = b"".join(bytes([i % 251 + 1]) * size for i in range(total))
            files = {"a.zts": raw, "a.ztp": palette}
            out = session(files, ["ENTER", ("allocated", banks), "INSERT", ("mode", 8),
                                  "N", ("dirty", 0), "INSERT Y", ("tile", 1, 0),
                                  ("allocated", banks+1), ("pixels", 0),
                                  "U", ("allocated", banks), ("dirty", 0),
                                  "J", ("allocated", banks+1), "F2", ("dirty", 0)], "a.zts")
            assert out == {**files, "a.zts": raw[:size]+bytes(size)+raw[size:]}
        raw = bytes([17])*size + bytes([34])*size + bytes([51])*size
        files = {"a.zts": raw, "a.ztp": palette}
        out = session(files, ["ENTER", *shifted("RIGHT"), ("mode", 8), "Y",
                              ("tile", 1, 0), "U J", ("tile", 1, 0),
                              *shifted("LEFT"), "Y", ("tile", 0, 0),
                              "PAGE_DOWN", *shifted("DELETE"), "Y", ("count", 2, 0),
                              "U", ("count", 3, 0), ("tile", 1, 0),
                              "J F2", ("dirty", 0)], "a.zts")
        assert out == {**files, "a.zts": raw[:size]+raw[2*size:]}
        full = {"a.zts": bytes(65536), "a.ztp": palette}
        session(full, ["ENTER END INSERT", ("mode", 9), ("dirty", 0), ("allocated", 4),
                       "ESC D", ("mode", 9), ("count", 0, 256 // size)], "a.zts")


def check():
    check_menus()
    check_tiles()
    # A failed Open must not retain the automatically derived palette path.
    session({"x.ztp": bytes(32), "r.zts": bytes(256), "r.ztp": bytes(512)},
            ["O X PERIOD Z T S ENTER", ("mode", 6), ("pal", 0),
             "DELETE R PERIOD Z T S ENTER", ("mode", 7), ("bits", 8)])
    out = session({}, ["L", ":frame 1000000 line.ppm", "SPACE F1 ESC",
                       ":frame 1000000 line-restored.ppm"])
    assert out["line.ppm"] == out["line-restored.ppm"]
    session({}, ["SPACE U", ("dirty", 0), "J", ("dirty", 1), "U RIGHT SPACE J", ("pixels", 0, 1)])
    short = bytes(range(22))
    raw = bytes(range(128)) * 3
    files = {"art.zts": raw, "custom.ztp": short}
    assert session(files, [("mode", 7), "ENTER", ("depth", 4), ("count", 3, 0),
                           "F2", ("dirty", 0)], "art.zts custom.ztp") == files
    out = session(files, ["ENTER SPACE RIGHT SPACE", ("pixels", 1, 1),
                          "U", ("pixels", 1, 0), "J PAGE_DOWN F2", ("dirty", 0)],
                  "art.zts custom.ztp")
    assert out == {**files, "art.zts": b"\x11" + raw[1:]}
    full = bytes(range(256)) * 256
    files = {"max.zts": full, "max.ztp": bytes(range(256)) * 2}
    for depth, keys in [(4, "LEFT ENTER"), (8, "ENTER")]:
        out = session(files, [keys, ("depth", depth), ("count", 0, 8 // depth),
                              "END", ("tile", 255, 8 // depth - 1), "F2", ("dirty", 0)], "max.zts")
        assert out == files
    out = session(files, ["ENTER END SPACE F2", ("dirty", 0)], "max.zts")
    assert out["max.zts"] == full[:-256] + b"\x01" + full[-255:]
    session({}, ["N UP ENTER", ("count", 2, 0), "F SPACE", ("pixels", *([1] * 256)),
                 "C PAGE_DOWN V DELETE U", ("pixels", 1), "J", ("pixels", 0),
                 "F3 LEFT ENTER", ("tile", 0, 0), "F4 LEFT ENTER", ("rgb", 0, 0, 255, 247),
                 "U", ("rgb", 0, 0, 255, 255), "F5", ("mode", 3), "ESC", ("mode", 0)])
    session({}, ["L SPACE RIGHT RIGHT SPACE", ("pixels", 1, 1, 1, 0),
                 "X", ("pixels", 0), "X T", ("pixels", *([0] * 15), 1),
                 "DELETE R SPACE DOWN DOWN RIGHT RIGHT SPACE", ("pixels", 0, 0, 1, 1, 1)])
    session({"bad.zts": bytes(129)}, [("mode", 9), "ESC", ("count", 1, 0)], "bad.zts")
    session({"bad.zts": raw, "bad.ztp": bytes(3)}, ["ENTER", ("mode", 9)], "bad.zts")
    guard = {"art.zts": raw, "art.bts": b"keep"}
    assert session(guard, ["ENTER SPACE F2", ("dirty", 1), ("mode", 9)], "art.zts") == guard
    out = session({}, ["SPACE F2 Z PERIOD Z T S ENTER", ("dirty", 0), ("mode", 0)])
    assert out["z.zts"] == b"\x10" + bytes(127) and len(out["z.ztp"]) == 32
    session({}, ["SPACE Q", ("mode", 8), "ESC", ("dirty", 1), "Q",
                 ":press Y", ":until _end_video 2000000", ":run 5000000"])
    packets = [(1, -134, -86), (1, 30, 0), (0, 0, 0), (2, 0, 0),
               (0, 500, 500), (0, -500, -500)]
    reports = b"".join(struct.pack("<Bhh", *packet) for packet in packets)
    session({"m.bin": reports}, [":" + READY, ("pixels", 1), ":" + READY,
                                 ("pixels", 1, 1, 1, 1), ":" + READY, ":" + READY,
                                 ("pixels", 1, 1, 1, 0), ":" + READY, ":" + READY,
                                 ":" + READY, "U", ("pixels", 1, 1, 1, 1), "U", ("pixels", 0, 0, 0, 0)])
    # Cursor clipping and background restoration at all four edges.
    frame = ":frame 1000000 screen.ppm"
    plain = session({}, [frame])["screen.ppm"]
    moves = [(500, 500), (-500, 0), (0, -500), (500, 0)]
    reports = b"".join(struct.pack("<Bhh", 0, x, y) for x, y in moves)
    moved = session({"m.bin": reports}, [":" + READY] * 5 + [frame])["screen.ppm"]
    assert moved == plain
    # The four bitmap pages cover a 320x200 area inside the 320x240 signal.
    pixels = plain[-320*240*3:]
    def pixel(x, y):
        i = (320 * (y + 20) + x) * 3
        return pixels[i:i+3]
    assert pixel(0, -1) == pixel(319, 200)
    for y in (15, 55, 105, 155):
        assert pixel(55, y) != pixel(65, y)
    print("ZSE binary checks passed")


if __name__ == "__main__":
    check()
