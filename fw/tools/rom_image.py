#!/usr/bin/env python3
"""ROM images for the build (P-16, P-25, P-35). Called by fw/CMakeLists.txt after linking.

    rom_image.py pack <code.bin> <app_firmware.hex> <app_firmware.bin> [version]
        Build the Normal firmware image of fw/hal/fw_image.h and write it into the 4 KB App ROM, which
        stands in for the flash until the SPI controller exists (N-44):
            header (32 B) || code || tag (32 B), then zero words up to 4 KB
        tag = HMAC-SHA256(key, header || code), key from fw/secure_boot/fw_key.h (test key).
        The code is padded to a multiple of 4 bytes. data_len is 0: the Secure core cannot write the
        Normal RAM before the Firewall (N-42), so the firmware refuses a data section for now.
        Writes a $readmemh word file (1024 lines) and the same 4 KB as a .bin. version defaults to 1.

    rom_image.py pack-hex <code.hex> <app_image.hex> [version]
        Same image from a $readmemh word file of code (dv/sw/mkhex.py app.hex): the words up to the
        last non-zero one are the code. Used by the testbenches and the VP.

    rom_image.py boot <firmware_code.hex> <firmware_imem.hex>
        Pad the Secure Boot code to the whole 8 KB Boot ROM (2048 words) so every ROM word is defined.
        Fails if the code does not fit.
"""
import hashlib
import hmac
import os
import re
import struct
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
KEY_FILE = os.path.join(HERE, "..", "secure_boot", "fw_key.h")

APP_ROM_BYTES = 4096                # App ROM, the image store for now
BOOT_WORDS = 2048                   # Boot ROM, 8 KB since 01/12 (N-51)

# fw/hal/fw_image.h
MAGIC = 0x57465248                  # "HRFW" in memory order
FORMAT = 1
HDR_SIZE = 32
TAG_SIZE = 32
CODE_MAX = 4096


def read_hex(path, size):
    """$readmemh word file: one 32-bit word per token, '@' address markers and // comments allowed"""
    words = [0] * size
    addr = 0
    with open(path) as f:
        for line in f:
            for tok in line.split("//")[0].split():
                if tok.startswith("@"):
                    addr = int(tok[1:], 16)
                    continue
                if addr >= size:
                    sys.exit("%s: word %d is outside the %d-word ROM" % (path, addr, size))
                words[addr] = int(tok, 16)
                addr += 1
    return words


def write_hex(path, words):
    with open(path, "w") as f:
        for w in words:
            f.write("%08x\n" % w)


def read_key():
    with open(KEY_FILE) as f:
        text = f.read()
    m = re.search(r"fw_key\s*\[[^\]]*\]\s*=\s*\{([^}]*)\}", text)
    if not m:
        sys.exit("%s: no fw_key initializer" % KEY_FILE)
    key = bytes(int(t, 16) for t in re.findall(r"0x([0-9A-Fa-f]{2})u", m.group(1)))
    if len(key) != 32:
        sys.exit("%s: fw_key has %d bytes, expected 32" % (KEY_FILE, len(key)))
    return key


def make_image(code, version):
    """header || code || tag, padded to the App ROM. Returns the 4 KB bytes and the tag"""
    code += b"\0" * (-len(code) % 4)
    if not code or len(code) > CODE_MAX:
        sys.exit("code is %d bytes, expected 1..%d" % (len(code), CODE_MAX))
    if len(code) + HDR_SIZE + TAG_SIZE > APP_ROM_BYTES:
        sys.exit("image is %d bytes, the App ROM holds %d" % (len(code) + HDR_SIZE + TAG_SIZE, APP_ROM_BYTES))
    hdr = struct.pack("<8I", MAGIC, FORMAT, version, len(code), 0, 0, 0, 0)
    tag = hmac.new(read_key(), hdr + code, hashlib.sha256).digest()
    image = hdr + code + tag
    return image + b"\0" * (APP_ROM_BYTES - len(image)), tag


def pack(bin_in, hex_out, bin_out, version):
    with open(bin_in, "rb") as f:
        code = f.read()
    image, tag = make_image(code, version)
    with open(bin_out, "wb") as f:
        f.write(image)
    write_hex(hex_out, struct.unpack("<%dI" % (APP_ROM_BYTES // 4), image))
    print("App image: %d bytes of code, version %d, tag %s" % (len(code), version, tag.hex()))


def pack_hex(hex_in, hex_out, version):
    words = read_hex(hex_in, APP_ROM_BYTES // 4)
    n = len(words)
    while n > 0 and words[n - 1] == 0:
        n -= 1
    image, _ = make_image(struct.pack("<%dI" % n, *words[:n]), version)
    write_hex(hex_out, struct.unpack("<%dI" % (APP_ROM_BYTES // 4), image))
    print("App image: %d code words, version %d" % (n, version))


def boot(code_hex, boot_hex):
    write_hex(boot_hex, read_hex(code_hex, BOOT_WORDS))
    print("Boot ROM image: %s, %d words" % (os.path.basename(boot_hex), BOOT_WORDS))


def main():
    a = sys.argv
    if len(a) in (5, 6) and a[1] == "pack":
        pack(a[2], a[3], a[4], int(a[5], 0) if len(a) == 6 else 1)
    elif len(a) in (4, 5) and a[1] == "pack-hex":
        pack_hex(a[2], a[3], int(a[4], 0) if len(a) == 5 else 1)
    elif len(a) == 4 and a[1] == "boot":
        boot(a[2], a[3])
    else:
        sys.exit(__doc__)


if __name__ == "__main__":
    main()
