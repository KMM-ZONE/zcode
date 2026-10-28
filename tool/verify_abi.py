#!/usr/bin/env python3
"""
Checks the C ABI that lib/src/zcode_bindings.dart depends on, WITHOUT a
Dart SDK: builds the shared library from this package's own src/ (the
same sources CMake builds for Android/Linux/Windows), confirms the
expected symbols are exported, then drives it through ctypes using struct
definitions and function signatures that mirror the Dart bindings
field-for-field.

What this proves: exports exist, struct sizes/layouts match what the Dart
Structs declare, parameter order/types match the Dart typedefs, and a
full generate -> rasterize -> verify round trip works through that ABI.
What it does NOT prove: that the Dart code itself runs. It checks the
contract the Dart code relies on, not the Dart code.

Re-run after every ./sync_core.sh.

Requires: gcc, and `pip install cairosvg pillow`.
Usage (from the package root): python3 tool/verify_abi.py
"""
import ctypes as C
import io
import os
import subprocess
import sys
import tempfile

try:
    import cairosvg
    from PIL import Image
except ImportError:
    sys.exit("Requires cairosvg and Pillow: pip install cairosvg pillow")

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
SRC = os.path.join(ROOT, "src")
SOURCES = ["sha256.c", "hmac_sha256.c", "pbkdf2.c", "crc32.c", "payload.c",
           "rs_ecc.c", "render_svg.c", "detect.c", "zcode.c"]

tmp = tempfile.mkdtemp()
so = os.path.join(tmp, "libzcode.so")
subprocess.run(["gcc", "-shared", "-fPIC", "-O2", "-std=c11",
                "-I" + os.path.join(SRC, "include"), "-I" + SRC,
                *[os.path.join(SRC, f) for f in SOURCES], "-o", so, "-lm"], check=True)

failures = []
def check(name, cond):
    print(("ok:   " if cond else "FAIL: ") + name)
    if not cond:
        failures.append(name)

# --- exports: what DynamicLibrary.lookup() needs to find ---
syms = subprocess.run(["nm", "-D", so], capture_output=True, text=True).stdout
for fn in ("zcode_generate_permanent", "zcode_generate_temporary",
           "zcode_verify_image", "zcode_status_string"):
    check(f"exports {fn}", f" T {fn}" in syms)

lib = C.CDLL(so)

class Payload(C.Structure):      # mirrors ZCodePayloadNative
    _fields_ = [("type", C.c_int32), ("userIdBytes", C.c_uint8 * 64),
                ("expiry", C.c_uint32), ("hasPin", C.c_int32)]

class Geometry(C.Structure):     # mirrors ZCodeGeometryNative
    _fields_ = [("found", C.c_int32), ("centerX", C.c_float),
                ("centerY", C.c_float), ("radius", C.c_float),
                ("axisA", C.c_float), ("axisB", C.c_float), ("angle", C.c_float)]

check("sizeof(ZCodePayloadNative) == 76", C.sizeof(Payload) == 76)
check("sizeof(ZCodeGeometryNative) == 28", C.sizeof(Geometry) == 28)

lib.zcode_generate_permanent.argtypes = [C.c_char_p, C.POINTER(C.c_uint8), C.c_size_t,
                                         C.POINTER(C.c_uint8), C.POINTER(C.c_size_t)]
lib.zcode_generate_permanent.restype = C.c_int32
lib.zcode_generate_temporary.argtypes = [C.c_char_p, C.c_uint32, C.c_char_p,
                                         C.POINTER(C.c_uint8), C.c_size_t,
                                         C.POINTER(C.c_uint8), C.POINTER(C.c_size_t)]
lib.zcode_generate_temporary.restype = C.c_int32
lib.zcode_verify_image.argtypes = [C.POINTER(C.c_uint8), C.c_int32, C.c_int32,
                                   C.POINTER(C.c_uint8), C.c_size_t, C.c_uint32,
                                   C.c_char_p, C.POINTER(Payload), C.POINTER(Geometry)]
lib.zcode_verify_image.restype = C.c_int32
lib.zcode_status_string.argtypes = [C.c_int32]
lib.zcode_status_string.restype = C.c_char_p

SECRET = b"abi-check-secret"
secret = (C.c_uint8 * len(SECRET))(*SECRET)

def gen_permanent(uid):
    buf = (C.c_uint8 * (4 * 1024 * 1024))(); n = C.c_size_t(len(buf))
    assert lib.zcode_generate_permanent(uid, secret, len(SECRET), buf, C.byref(n)) == 0
    return bytes(buf[:n.value])

def gen_temporary(uid, expiry, pin):
    buf = (C.c_uint8 * (4 * 1024 * 1024))(); n = C.c_size_t(len(buf))
    assert lib.zcode_generate_temporary(uid, expiry, pin, secret, len(SECRET), buf, C.byref(n)) == 0
    return bytes(buf[:n.value])

def verify(svg, now, pin=None, size=900):
    png = cairosvg.svg2png(bytestring=svg, output_width=size, output_height=size)
    px = Image.open(io.BytesIO(png)).convert("L").tobytes()
    arr = (C.c_uint8 * len(px)).from_buffer_copy(px)
    pl, g = Payload(), Geometry()
    st = lib.zcode_verify_image(arr, size, size, secret, len(SECRET), now, pin,
                                C.byref(pl), C.byref(g))
    uid = bytes(pl.userIdBytes).split(b"\0")[0].decode()
    return lib.zcode_status_string(st).decode(), uid, pl, g

name, uid, pl, g = verify(gen_permanent(b"abi-alice"), 1700000000)
check("permanent: OK with correct userId", name == "OK" and uid == "abi-alice" and pl.type == 0)
check("permanent: geometry found; axes ~ true radius 450, near-circular, centred",
      g.found == 1 and abs(g.axisA - 450) < 10 and abs(g.axisB - 450) < 10 and abs(g.centerX - 450) < 8)

svg = gen_temporary(b"abi-bob", 2000000000, b"4821")
name, _, _, g = verify(svg, 1700000000)
check("temporary+PIN: NEEDS_PIN when none supplied", name == "NEEDS_PIN")
name, uid, pl, _ = verify(svg, 1700000000, b"4821")
check("temporary+PIN: correct PIN OK, expiry/hasPin read back correctly",
      name == "OK" and uid == "abi-bob" and pl.expiry == 2000000000 and pl.hasPin == 1)
name, *_ = verify(svg, 1700000000, b"0000")
check("temporary+PIN: wrong PIN rejected", name == "ERR_WRONG_PIN")
name, _, _, g = verify(svg, 2100000000, b"4821")
check("expired: rejected, yet geometry is still reported", name == "ERR_EXPIRED" and g.found == 1)

white = (C.c_uint8 * (300 * 300))(*([255] * (300 * 300)))
pl, g = Payload(), Geometry()
lib.zcode_verify_image(white, 300, 300, secret, len(SECRET), 1700000000, None, C.byref(pl), C.byref(g))
check("blank frame: no geometry reported", g.found == 0)

print()
print(f"{len(failures)} failure(s)")
sys.exit(1 if failures else 0)
