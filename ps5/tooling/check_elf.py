"""Checks a finished eboot.elf against the linker's pie.elf: every byte, address and import must be where it was.
Usage: check_elf.py pie.elf eboot.elf names.txt   (names.txt gets one "id name" line per import, for loader.cpp)"""
import base64, hashlib, struct, sys

pie, out = open(sys.argv[1], "rb").read(), open(sys.argv[2], "rb").read()
problems = []

def nid(name):
    digest = hashlib.sha1(name.encode() + bytes.fromhex("518D64A635DED8C1E6B039B1C3E55230")).digest()[:8]
    return base64.b64encode(digest[::-1]).decode().rstrip("=").replace("/", "-")

def segments(d):
    off, = struct.unpack_from("<Q", d, 32); n, = struct.unpack_from("<H", d, 56)
    return [struct.unpack_from("<IIQQQQQQ", d, off + 56 * i) for i in range(n)]

def text(d, at):
    return d[at:d.index(b"\0", at)].decode()

segs = segments(out); loads = [s for s in segs if s[0] == 1]
def where(address, size=1):
    for t, f, o, v, p, fs, ms, al in loads:
        if v <= address and address + size <= v + fs: return o + address - v, f
    return None, None

for t, f, o, v, p, fs, ms, al in loads:
    if (o - v) % 0x4000: problems.append(f"block at {v:#x} sits at {o:#x} in the file, out of step with its address")

off, = struct.unpack_from("<Q", pie, 40); n, names = struct.unpack_from("<HH", pie, 60)
secs = [struct.unpack_from("<IIQQQQIIQQ", pie, off + 64 * i) for i in range(n)]
secs = {text(pie, secs[names][4] + s[0]): s for s in secs}
for name, s in secs.items():
    if not s[2] & 2 or s[1] == 8 or not s[5] or name in (".dynsym", ".gnu.hash", ".hash", ".dynstr", ".dynamic") or name.startswith(".rela"): continue
    at, _ = where(s[3], s[5])
    if at is None: problems.append(f"{name} is not in the finished file's memory")
    elif out[at:at + s[5]] != pie[s[4]:s[4] + s[5]]: problems.append(f"{name} has other bytes at its address")

rels = []
for name in (".rela.dyn", ".rela.plt"):
    if name in secs:
        s = secs[name]
        for i in range(s[5] // 24):
            at, info, add = struct.unpack_from("<QQq", pie, s[4] + 24 * i)
            st = struct.unpack_from("<I", pie, secs[".dynsym"][4] + 24 * (info >> 32))[0]
            sym = nid(text(pie, secs[".dynstr"][4] + st)) if info >> 32 else ""
            rels.append((at, info & 0xffffffff, add, sym))
            if info >> 32: open(sys.argv[3], "a").write(f"{sym} {text(pie, secs['.dynstr'][4] + st)}\n")

dyn = next(s for s in segs if s[0] == 2); tags = {}
for i in range(0, dyn[5], 16):
    k, v = struct.unpack_from("<QQ", out, dyn[2] + i); tags.setdefault(k, v)
got = []
for table, size in ((7, 8), (23, 2)):
    for i in range(tags.get(size, 0) // 24):
        at, info, add = struct.unpack_from("<QQq", out, where(tags[table])[0] + 24 * i)
        st = struct.unpack_from("<I", out, where(tags[6])[0] + 24 * (info >> 32))[0]
        got.append((at, info & 0xffffffff, add, text(out, where(tags[5])[0] + st).split("#")[0] if info >> 32 else ""))
        spot, flags = where(at, 8)
        if spot is None or not flags & 2: problems.append(f"address {at:#x} to fill in is not in writable memory")
# The converter adds the PS5's own parameters after the linker's data; only they may bring new addresses
start = next(s for s in segs if s[0] == 0x61000001)[3]; end = next(s for s in segs if s[0] == 0x6474e552); end = end[3] + end[5]
extra = [r for r in got if r not in rels]; got = [r for r in got if r in rels]
if any(r[1] != 8 or not (start <= r[0] < end and start <= r[2] < end) for r in extra): problems.append("unexpected address to fill in")
if sorted(rels) != sorted(got): problems.append("the addresses to fill in differ from the linker's")
if struct.unpack_from("<Q", pie, 24) != struct.unpack_from("<Q", out, 24): problems.append("other start address")
print("finished file:", "good" if not problems else "BAD\n  " + "\n  ".join(problems)); sys.exit(bool(problems))
