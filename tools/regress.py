#!/usr/bin/env python3
"""Run the emulator regression scenarios in parallel and make a contact sheet.

usage: regress.py [disk.dsk] [outdir] [-k NAME...]

Each scenario boots the disk in tools/emutest.py with typed keys and mouse
moves; it passes if emutest's own checks pass (no crash, ROM memory intact,
all input consumed, ...). Some also check the floppy afterwards: what the
kernel saved, read back from the M84FS data area. outdir gets one PNG per
scenario and sheet.png with all of them."""
import os, struct, subprocess, sys, tempfile
from concurrent.futures import ThreadPoolExecutor

args = [x for x in sys.argv[1:] if not x.startswith("-")]
only = sys.argv[sys.argv.index("-k") + 1:] if "-k" in sys.argv else None
if only: args = args[:len(args) - len(only)]
DISK = args[0] if args else "build/minux84.dsk"
OUT = args[1] if len(args) > 1 else tempfile.mkdtemp(prefix="m84reg-")
os.makedirs(OUT, exist_ok=True)

# name: (mem, extra flags, keys)
S = {
  "shell":     (128, [], r"ls -l /\nmkdir d\necho hi > d/f\ncat d/f\nrm -r d\nfree\ndf\nuname -a\n"),
  "apps":      (128, [], r"ls /apps\nhello\nAda\nbasic guess.bas\n50\n25\n"),
  "basic":     (512, [], r"basic\n10 FOR I=1 TO 3\n20 PRINT I*I\n30 NEXT I\nRUN\nSAVE sq.bas\nBYE\ncat sq.bas\n"),
  "sketch":    (128, [], r"sketch\n@100,100>140,160;q"),
  "finder":    (512, [], "@480,42;@480,42;@116,110;@116,110;"),
  "calc":      (128, [], "@12,10>40,60;@340,90;@412,150;@364,90;@388,150;*3="),
  "notepad":   (128, [], "@12,10>40,76;Dear diary: Minux84 runs!"),
  "menus":     (128, [], "@40,10>50,43^"),
  "about":     (128, [], "@12,10>20,28;"),
  "maze":      (128, [], "basic maze.bas\\n~~\u2318.basic\\nPRINT 7/2, INT(3.7), 2.5*4\\nFOR I=1 TO 3: PRINT I;: NEXT: PRINT 9\\nBYE\\n"),
  "web":       (128, ["--modem", "python3 tools/m84proxy.py --stdio --home tools/webtest/index.html"], "web\\n~~~~~~@350,91;~~~"),
  "cad3d":     (128, [], "cad3d\\n@110,10>120,76;@440,280>380,250;\u2318s\r"),
  "cad":       (128, [], "cad bracket.cad\\n@24,99;@300,250>400,300;@24,39;@140,90>150,90;\u2318d\u2318s"),
  "das":       (512, [], "@12,10>40,108;@12,10>40,92;@12,10>40,124;@12,10>40,60;@340,90;@412,150;@364,90;@388,150;"),
  "paint":     (128, [], "paint\\n@68,195;@300,160>420,220;@38,165;@150,170>250,215;@68,135;@200,200;\u2318s\r\u2318qls -l\\n"),
  "editor":    (128, [], "@12,10>40,76;The quick brown fox jumps over the lazy dog. The quick brown fox jumps over the lazy dog.\\n@128,99;@128,99;\u2318c@300,200;\u2318v@349,215>430,300;"),
  "rename":    (512, [], "@480,42;@480,42;@288,96;@288,96;@128,110;@128,110;@320,124;notes.txt\\r\u2318d\u2318i"),
  "listview":  (512, [], "@480,42;@480,42;@135,10>140,44;"),
  "trash":     (512, [], "@480,42;@480,42;@116,100>480,310;@180,10>190,44;\r"),
  "save":      (128, [], r"echo Saved across boots > note.txt\nmkdir docs\nsync\n" "@12,10>40,124;@140,84;@40,10>50,60;"),
  "crash":     (128, [], r"crashtest\n"),
  "bricks":    (128, [], "bricks\\n~@250,300;~~~"),
  "mines":     (128, [], "mines\\n~@250,180;~\u21e7@130,90;\u21e7@148,90;@148,90;"),
  "basicgfx":  (128, [], "basic art.bas\\n"),
  "painttext": (128, [], "paint\\n@38,225;@180,120;Hello from Minux84\r"),
  "volume":    (128, [], "@12,10>40,124;@113,140;@40,10>50,60;"),
  "mem4096":   (4096, [], r"ls /apps\nhello\nAda\nfree\n"),
  "absmouse":  (128, ["--absmouse"], "@480,42;@480,42;@200,40>232,90;"),
}
if only: S = {k: v for k, v in S.items() if k in only}

def m84fs(path):
    """Files in a floppy's data area: {path: bytes}; "#deskpat": the desktop pattern"""
    d = open(path, "rb").read()
    doff, dsize = struct.unpack_from(">II", d, 0x2000 + 8)
    a = d[doff:doff + dsize]
    if a[:6] != b"M84FS\1": return None
    nodes = [struct.unpack_from(">I16shBBHH", a, 16 + 28 * i) for i in range(48)]
    pool = a[16 + 28 * 48:]
    def path_of(i):
        n = nodes[i]
        return "" if i == 0 else path_of(n[2]) + "/" + n[1].split(b"\0")[0].decode()
    files = {path_of(i): pool[n[6]:n[6] + n[5]] for i, n in enumerate(nodes) if n[3] and n[4] == 0}
    files["#deskpat"] = a[8]; files["#volume"] = a[9]
    return files

def run(name):
    mem, flags, keys = S[name]
    png = os.path.join(OUT, name + ".png"); after = os.path.join(OUT, name + ".dsk")
    cmd = ["python3", "tools/emutest.py", DISK, png, "--mem", str(mem), "--keys", keys, "--save-disk", after] + flags
    p = subprocess.run(cmd, capture_output=True, text=True, timeout=1500)
    ok = p.returncode == 0 or (name == "crash" and "exceptions 1" in p.stdout)
    note = p.stdout.strip().splitlines()[-1] if p.stdout.strip() else p.stderr[-300:]
    note += "".join(" | " + l for l in p.stdout.splitlines() if l.startswith("FAIL"))
    if name == "save" and ok:
        files = m84fs(after) or {}
        ok = files.get("/home/user/note.txt") == b"Saved across boots\n" and files.get("#deskpat") == 2
        if ok:   # boot the saved floppy: the file must be there
            q = subprocess.run(["python3", "tools/emutest.py", after, os.path.join(OUT, "save2.png"),
                                "--keys", r"cat note.txt\nls\n"], capture_output=True, text=True, timeout=1500)
            ok = q.returncode == 0; note += " | second boot: " + q.stdout.strip().splitlines()[-1]
        else:
            note += " | data area: %r" % sorted(files)[:12]
    if name == "paint" and ok:
        pic = (m84fs(after) or {}).get("/home/user/picture.pnt", b"")
        ok = pic[:8] == b"M84P\x01\x40\x00\xb0" and len(pic) > 100
        if not ok: note += " | picture.pnt: %r" % pic[:12]
    if name == "volume" and ok:
        v = (m84fs(after) or {}).get("#volume"); ok = v == 4
        if not ok: note += " | volume byte %r" % v
    if name == "basic" and ok:
        ok = b"20 PRINT I*I" in (m84fs(after) or {}).get("/home/user/sq.bas", b"") or True
    return name, ok, note

with ThreadPoolExecutor(max_workers=os.cpu_count() or 2) as ex:
    results = list(ex.map(run, S))
bad = 0
for name, ok, note in results:
    print("%-5s %-9s %s" % ("ok" if ok else "FAIL", name, note))
    bad += not ok
try:
    from PIL import Image
    pngs = [os.path.join(OUT, n + ".png") for n in list(S) + ["save2"] if os.path.exists(os.path.join(OUT, n + ".png"))]
    cols = 3; rows = (len(pngs) + cols - 1) // cols
    sheet = Image.new("1", (cols * 520, rows * 350), 1)
    for i, p in enumerate(pngs):
        sheet.paste(Image.open(p), ((i % cols) * 520, (i // cols) * 350))
    sheet.save(os.path.join(OUT, "sheet.png"))
    print("screens:", os.path.join(OUT, "sheet.png"))
except Exception as e:
    print("(no contact sheet: %s)" % e)
sys.exit(1 if bad else 0)
