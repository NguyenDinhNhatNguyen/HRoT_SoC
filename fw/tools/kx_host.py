#!/usr/bin/env python3
"""kx_host.py -- the Host side of the key exchange with the SoC (M9)

The Host and the Secure core share the root key kx_psk (fw/secure_boot/kx_key.h). The Host sends a random Nh,
the SoC answers Ns || Ts, the Host checks Ts, sends Th, and both sides then hold the session key Ks.
All values, labels and framing are in docs/spec/Mailbox_Ascon_Protocol.md (section "Trao doi khoa").

  kx_host.py selftest             Ascon and HMAC checks, one full handshake against the model of the SoC
  kx_host.py vectors              C and SystemVerilog constants of a fixed handshake (for the tests)
  kx_host.py run PORT [led]       talk to a board: wait for "Link ready", handshake, send one LED command
                                  (needs pyserial, not tried on a board)

UART1 frame: 0xA5, TYPE, LEN, payload. Requests HELLO 01, FINISH 02, CMD 03. A response is the request TYPE
or 0x80. ERR 8F carries one STATUS byte.
"""
import hashlib
import hmac
import os
import re
import sys

KEY_FILE = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "secure_boot", "kx_key.h")

SYNC = 0xA5
T_HELLO, T_FINISH, T_CMD = 0x01, 0x02, 0x03
T_SERVER, T_READY, T_SEALED, T_ERR = 0x81, 0x82, 0x83, 0x8F

LABEL_KEY = b"HRoT-KX1 key"
LABEL_SOC = b"HRoT-KX1 soc"
LABEL_HST = b"HRoT-KX1 hst"
NS_PREFIX = b"HRoTKX01"
SESS_PREFIX = b"HRoTSN01"      # SoC to Host
HOST_PREFIX = b"HRoTHN01"      # Host to SoC
SESS_AD = b"HRoT-SS1"          # SoC to Host
HOST_AD = b"HRoT-SH1"          # Host to SoC


def read_psk():
    with open(KEY_FILE) as f:
        text = f.read()
    m = re.search(r"kx_psk\s*\[[^\]]*\]\s*=\s*\{([^}]*)\}", text)
    if not m:
        sys.exit("%s: no kx_psk initializer" % KEY_FILE)
    key = bytes(int(t, 16) for t in re.findall(r"0x([0-9A-Fa-f]{2})u", m.group(1)))
    if len(key) != 32:
        sys.exit("%s: kx_psk has %d bytes, expected 32" % (KEY_FILE, len(key)))
    return key


# ---- Ascon-AEAD128 (NIST SP 800-232), written from the specification, state words little-endian ----
M64 = (1 << 64) - 1


def ror(x, n):
    return ((x >> n) | (x << (64 - n))) & M64


def permute(s, rounds):
    for c in (0xF0, 0xE1, 0xD2, 0xC3, 0xB4, 0xA5, 0x96, 0x87, 0x78, 0x69, 0x5A, 0x4B)[12 - rounds:]:
        s[2] ^= c
        s[0] ^= s[4]
        s[4] ^= s[3]
        s[2] ^= s[1]
        t = [(~s[i] & M64) & s[(i + 1) % 5] for i in range(5)]
        for i in range(5):
            s[i] ^= t[(i + 1) % 5]
        s[1] ^= s[0]
        s[0] ^= s[4]
        s[3] ^= s[2]
        s[2] = ~s[2] & M64
        s[0] ^= ror(s[0], 19) ^ ror(s[0], 28)
        s[1] ^= ror(s[1], 61) ^ ror(s[1], 39)
        s[2] ^= ror(s[2], 1) ^ ror(s[2], 6)
        s[3] ^= ror(s[3], 10) ^ ror(s[3], 17)
        s[4] ^= ror(s[4], 7) ^ ror(s[4], 41)


def le(b):
    return int.from_bytes(b, "little")


def ascon_run(key, nonce, ad, data, decrypt):
    """Returns (output, tag). For decrypt, data is the ciphertext"""
    k0, k1 = le(key[:8]), le(key[8:])
    s = [0x00001000808C0001, k0, k1, le(nonce[:8]), le(nonce[8:])]
    permute(s, 12)
    s[3] ^= k0
    s[4] ^= k1
    if ad:
        a = ad + b"\x01" + b"\x00" * (-(len(ad) + 1) % 16)
        for i in range(0, len(a), 16):
            s[0] ^= le(a[i:i + 8])
            s[1] ^= le(a[i + 8:i + 16])
            permute(s, 8)
    s[4] ^= 1 << 63
    out = b""
    n = len(data)
    full = n - n % 16
    for i in range(0, full, 16):
        b0, b1 = le(data[i:i + 8]), le(data[i + 8:i + 16])
        o0, o1 = b0 ^ s[0], b1 ^ s[1]
        out += o0.to_bytes(8, "little") + o1.to_bytes(8, "little")
        s[0], s[1] = (b0, b1) if decrypt else (o0, o1)
        permute(s, 8)
    rest = data[full:]
    ks = s[0].to_bytes(8, "little") + s[1].to_bytes(8, "little")
    o = bytes(x ^ y for x, y in zip(rest, ks))
    out += o
    # Both directions: the state keeps the ciphertext bytes it covered, the rest of the keystream, and the
    # padding bit 0x01 right after the data
    ct_rest = rest if decrypt else o
    st = bytearray(ct_rest + ks[len(rest):])
    st[len(rest)] ^= 0x01
    s[0], s[1] = le(bytes(st[:8])), le(bytes(st[8:]))
    s[2] ^= k0
    s[3] ^= k1
    permute(s, 12)
    tag = ((s[3] ^ k0).to_bytes(8, "little") + (s[4] ^ k1).to_bytes(8, "little"))
    return out, tag


def ascon_encrypt(key, nonce, ad, pt):
    ct, tag = ascon_run(key, nonce, ad, pt, False)
    return ct + tag


def ascon_decrypt(key, nonce, ad, ct_tag):
    if len(ct_tag) < 16:
        return None
    ct, tag = ct_tag[:-16], ct_tag[-16:]
    pt, tag2 = ascon_run(key, nonce, ad, ct, True)
    return pt if hmac.compare_digest(tag, tag2) else None


# ---- key exchange ----
def mac(psk, label, nh, ns):
    return hmac.new(psk, label + nh + ns, hashlib.sha256).digest()


class Host:
    def __init__(self, psk, nh):
        self.psk, self.nh, self.ks, self.count = psk, nh, None, 0

    def hello(self):
        return frame(T_HELLO, self.nh)

    def server(self, payload):
        """Check Ns || Ts, keep Ns. False when Ts is wrong"""
        if len(payload) != 48:
            return False
        ns, ts = payload[:16], payload[16:]
        if not hmac.compare_digest(ts, mac(self.psk, LABEL_SOC, self.nh, ns)):
            return False
        self.ns = ns
        return True

    def finish(self):
        self.ks = mac(self.psk, LABEL_KEY, self.nh, self.ns)[:16]
        self.count = 0
        return frame(T_FINISH, mac(self.psk, LABEL_HST, self.nh, self.ns))

    def seal(self, pt):
        """nonce || ciphertext || tag for the CMD frame"""
        nonce = HOST_PREFIX + self.count.to_bytes(8, "little")
        self.count += 1
        return nonce + ascon_encrypt(self.ks, nonce, HOST_AD, pt)

    def open(self, blob):
        return ascon_decrypt(self.ks, blob[:16], SESS_AD, blob[16:])


def frame(typ, payload=b""):
    return bytes([SYNC, typ, len(payload)]) + payload


# ---- a model of the SoC side, for the selftest and the vectors ----
class SocModel:
    def __init__(self, psk, epoch=0):
        """epoch: boot epoch of the firmware (mbox_service_boot), 0 on the first boot after power-up"""
        self.psk, self.kx_count, self.sess, self.rx_next, self.epoch = psk, 0, 0, 0, epoch
        self.nh = self.ns = self.ks = None

    def start(self, nh):
        """Ns || Ts, or None once the Ns counter of this epoch is used up (STATUS 8, like the firmware)"""
        self.ks = self.nh = self.ns = None
        if self.kx_count == 0xFFFFFFFF:
            return None
        self.nh = nh
        self.ns = NS_PREFIX + self.kx_count.to_bytes(4, "little") + self.epoch.to_bytes(4, "little")
        self.kx_count += 1
        return self.ns + mac(self.psk, LABEL_SOC, nh, self.ns)

    def fin(self, th):
        if self.nh is None or not hmac.compare_digest(th, mac(self.psk, LABEL_HST, self.nh, self.ns)):
            self.nh = self.ns = self.ks = None
            return False
        self.ks = mac(self.psk, LABEL_KEY, self.nh, self.ns)[:16]
        self.sess = 0
        self.rx_next = 0
        return True

    def seal(self, pt):
        """nonce || ciphertext || tag, or None once the session counter is used up: the session ends (STATUS 8)"""
        if self.sess == 0xFFFFFFFF:
            self.ks = None
            return None
        nonce = SESS_PREFIX + self.sess.to_bytes(8, "little")
        self.sess += 1
        return nonce + ascon_encrypt(self.ks, nonce, SESS_AD, pt)

    def open(self, blob):
        """The SoC side of a Host frame: prefix and counter are checked after the tag, like the firmware. The
        counter is 32 bits with the upper half 0, and 0xFFFFFFFF is refused so the next one never wraps to 0"""
        pt = ascon_decrypt(self.ks, blob[:16], HOST_AD, blob[16:])
        n = int.from_bytes(blob[8:12], "little")
        if pt is None or blob[:8] != HOST_PREFIX or any(blob[12:16]) or n < self.rx_next or n == 0xFFFFFFFF:
            return None
        self.rx_next = n + 1
        return pt


NH_FIXED = bytes(0x30 + i for i in range(16))     # fixed Nh of the test vectors


def vectors():
    psk = read_psk()
    h, soc = Host(psk, NH_FIXED), SocModel(psk)
    srv = soc.start(h.nh)
    assert h.server(srv)
    fin = h.finish()
    assert soc.fin(fin[3:])
    cmd_pt = bytes([0x5A])
    cmd = h.seal(cmd_pt)                          # Host to SoC: set LEDs to 0x5A
    assert soc.open(cmd) == cmd_pt
    # what the board answers to that CMD: the record { LEDs, switches } with the switches at 0xA5, SoC nonce 0
    sealed = soc.seal(bytes([0x5A, 0xA5]))
    assert h.open(sealed) == bytes([0x5A, 0xA5])
    return {"nh": NH_FIXED, "ns": srv[:16], "ts": srv[16:], "th": fin[3:], "ks": h.ks, "cmd_pt": cmd_pt,
            "cmd": cmd, "sealed": sealed}


def c_array(name, b):
    return "static const uint8_t %s[%d] = {%s};" % (name, len(b), ", ".join("0x%02X" % x for x in b))


def print_vectors(fmt):
    v = vectors()
    if fmt == "c":
        for k in ("nh", "ns", "ts", "th", "ks", "cmd"):
            print(c_array("kx_vec_" + k, v[k]))
    else:
        for k in ("nh", "ns", "ts", "th", "cmd", "sealed"):
            print("localparam [%d:0] KXV_%s = %d'h%s;" % (8 * len(v[k]) - 1, k.upper(), 8 * len(v[k]), v[k].hex()))


def selftest():
    # Ascon: the NIST SP 800-232 style empty and short inputs must at least round trip and detect changes
    key, nonce = bytes(range(16)), bytes(range(16, 32))
    for n in (0, 1, 7, 8, 15, 16, 17, 31, 32, 33, 100):
        pt = bytes((i * 7 + 3) & 0xFF for i in range(n))
        blob = ascon_encrypt(key, nonce, b"ad", pt)
        assert ascon_decrypt(key, nonce, b"ad", blob) == pt, n
        bad = bytearray(blob)
        bad[-1] ^= 1
        assert ascon_decrypt(key, nonce, b"ad", bytes(bad)) is None
        assert ascon_decrypt(key, nonce, b"AD", blob) is None
    psk = read_psk()
    h, soc = Host(psk, os.urandom(16)), SocModel(psk)
    assert h.server(soc.start(h.nh))
    fin = h.finish()
    assert soc.fin(fin[3:]) and soc.ks == h.ks
    assert soc.open(h.seal(b"\x81")) == b"\x81"
    assert h.open(soc.seal(b"AB")) == b"AB"
    h2, soc2 = Host(psk, os.urandom(16)), SocModel(psk)
    assert h2.server(soc2.start(h2.nh))
    h2.ns = b"\x00" * 16
    assert not soc2.fin(h2.finish()[3:])
    # a reset with the power on: the recorded exchange of epoch 0 sent again to epoch 1 gets another Ns, its Th fails
    h3 = Host(psk, NH_FIXED)
    srv0 = SocModel(psk).start(h3.nh)
    assert h3.server(srv0)
    th0 = h3.finish()[3:]
    soc3 = SocModel(psk, epoch=1)
    srv1 = soc3.start(NH_FIXED)
    assert srv1[:16] != srv0[:16] and srv1[12:16] == b"\x01\x00\x00\x00" and srv1[16:] != srv0[16:]
    assert not soc3.fin(th0)
    # the low half of a counter stops at 0xFFFFFFFF instead of carrying into the epoch half
    soc4 = SocModel(psk, epoch=2)
    soc4.kx_count = 0xFFFFFFFE
    h4 = Host(psk, os.urandom(16))
    srv4 = soc4.start(h4.nh)
    assert srv4[8:16] == b"\xfe\xff\xff\xff\x02\x00\x00\x00" and h4.server(srv4)
    assert soc4.fin(h4.finish()[3:])
    soc4.sess = 0xFFFFFFFE
    assert h4.open(soc4.seal(b"Z")) == b"Z"
    assert soc4.seal(b"Z") is None and soc4.ks is None
    assert soc4.start(h4.nh) is None
    print("kx_host selftest: PASS")


def read_exact(ser, n):
    b = b""
    while len(b) < n:
        c = ser.read(n - len(b))
        if not c:
            sys.exit("timeout while reading from the board")
        b += c
    return b


def read_frame(ser):
    while read_exact(ser, 1)[0] != SYNC:
        pass
    typ, ln = read_exact(ser, 2)
    return typ, read_exact(ser, ln)


def run(port, led):
    import serial     # pyserial, imported here so selftest and vectors work without it
    ser = serial.Serial(port, 115200, timeout=3)
    buf = b""
    while not buf.endswith(b"Link ready\n"):
        c = ser.read(1)
        if not c:
            sys.exit("no 'Link ready' from the board")
        buf += c
    h = Host(read_psk(), os.urandom(16))
    ser.write(h.hello())
    typ, p = read_frame(ser)
    if typ != T_SERVER or not h.server(p):
        sys.exit("SERVER frame missing or Ts wrong (type %02X)" % typ)
    ser.write(h.finish())
    typ, p = read_frame(ser)
    if typ != T_READY:
        sys.exit("no READY, got type %02X %s" % (typ, p.hex()))
    ser.write(frame(T_CMD, h.seal(bytes([led]))))
    typ, p = read_frame(ser)
    if typ != T_SEALED:
        sys.exit("no SEALED, got type %02X %s" % (typ, p.hex()))
    rec = h.open(p)
    if rec is None or len(rec) != 2:
        sys.exit("SEALED record does not open")
    print("session open, LEDs 0x%02X, switches 0x%02X" % (rec[0], rec[1]))


if __name__ == "__main__":
    a = sys.argv[1:]
    if a[:1] == ["selftest"]:
        selftest()
    elif a[:1] == ["vectors"]:
        print_vectors(a[1] if len(a) > 1 else "c")
    elif a[:1] == ["run"] and len(a) >= 2:
        run(a[1], int(a[2], 0) if len(a) > 2 else 0x5A)
    else:
        sys.exit(__doc__)
