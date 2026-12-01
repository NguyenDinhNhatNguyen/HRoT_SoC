#!/usr/bin/env python3
"""Host test of fw/tools/rom_image.py (P-16, P-25): the signed Normal firmware image of fw/hal/fw_image.h
(header || code || HMAC tag, padded to the 4 KB App ROM) and the 8 KB Boot ROM image.
The tag is checked against Python's hmac with the key bytes typed again here, so a change of the key
in fw/secure_boot/fw_key.h (or of how rom_image.py reads it) shows up. Prints "ROM RESULT: PASS|FAIL"."""
import hashlib
import hmac
import os
import random
import struct
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
TOOL = os.path.join(HERE, "..", "..", "tools", "rom_image.py")
KEY = bytes.fromhex("0123456789ABCDEFFEDCBA98765432100F1E2D3C4B5A69788796A5B4C3D2E1F0")
MAGIC = 0x57465248
fails = 0
passes = 0


def check(cond, msg):
    global fails, passes
    if cond:
        passes += 1
    else:
        fails += 1
        print("  FAIL " + msg)


def run(*args):
    return subprocess.run([sys.executable, TOOL] + list(args), capture_output=True, text=True)


def words(path):
    with open(path) as f:
        return [int(x, 16) for x in f.read().split()]


def expected(code, version):
    code += b"\0" * (-len(code) % 4)
    hdr = struct.pack("<8I", MAGIC, 1, version, len(code), 0, 0, 0, 0)
    tag = hmac.new(KEY, hdr + code, hashlib.sha256).digest()
    image = hdr + code + tag
    return image + b"\0" * (4096 - len(image))


with tempfile.TemporaryDirectory() as d:
    p = lambda name: os.path.join(d, name)
    rng = random.Random(16)
    for n, ver in ((4, None), (510, 7), (4032, 0x10203)):
        print("[R1] pack %d bytes, version %s" % (n, ver))
        code = bytes(rng.randrange(256) for _ in range(n))
        with open(p("code.bin"), "wb") as f:
            f.write(code)
        args = ["pack", p("code.bin"), p("app.hex"), p("app.bin")] + ([str(ver)] if ver is not None else [])
        check(run(*args).returncode == 0, "pack failed")
        full = open(p("app.bin"), "rb").read()
        check(full == expected(code, 1 if ver is None else ver), "image differs from header || code || HMAC tag")
        check(words(p("app.hex")) == list(struct.unpack("<1024I", full)), "hex is not the .bin as LE words")

    print("[R2] pack-hex from a word file")
    code_words = [rng.randrange(1, 1 << 32) for _ in range(5)] + [0, 0x11]
    with open(p("raw.hex"), "w") as f:
        f.write("\n".join("%08x" % w for w in code_words + [0] * 20) + "\n")
    check(run("pack-hex", p("raw.hex"), p("img.hex"), "3").returncode == 0, "pack-hex failed")
    check(words(p("img.hex")) == list(struct.unpack("<1024I", expected(struct.pack("<7I", *code_words), 3))),
          "pack-hex image differs (code must run to the last non-zero word)")

    print("[R3] Boot ROM image")
    boot_code = [rng.randrange(1 << 32) for _ in range(300)]
    with open(p("fw.hex"), "w") as f:
        f.write("@00000000\n" + " ".join("%08X" % w for w in boot_code) + "\n")
    check(run("boot", p("fw.hex"), p("imem.hex")).returncode == 0, "boot failed")
    boot = words(p("imem.hex"))
    check(len(boot) == 2048 and boot[:300] == boot_code and not any(boot[300:]), "Boot ROM image is not code + zeros")

    print("[R4] errors")
    with open(p("big.bin"), "wb") as f:
        f.write(b"\1" * 4033)
    check(run("pack", p("big.bin"), p("x.hex"), p("x.bin")).returncode != 0, "code over 4032 bytes accepted")
    with open(p("empty.bin"), "wb") as f:
        pass
    check(run("pack", p("empty.bin"), p("x.hex"), p("x.bin")).returncode != 0, "empty code accepted")
    with open(p("long.hex"), "w") as f:
        f.write("@00000800\n00000001\n")
    check(run("boot", p("long.hex"), p("y.hex")).returncode != 0, "code past the 8 KB Boot ROM accepted")

print("\nSUMMARY ROM: PASS = %d | FAIL = %d" % (passes, fails))
print("ROM RESULT: %s" % ("FAIL" if fails else "PASS"))
sys.exit(1 if fails else 0)
