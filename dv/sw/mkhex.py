"""Build boot.hex / app.hex / labels.vh for the SoC testbench with a tiny RV32I assembler.

Usage: python3 dv/sw/mkhex.py <out_dir> [--baud-div N]

The Master test firmware exercises the whole Secure world, then does a real secure boot:
read the 4 KB App image from the flash through SPI, hash it once with the CPU, compare against the golden
hashes stored in the Boot ROM, and release the App only if they match. Otherwise it locks the
App out with Boot Guard. Two golden hashes sit in the Boot ROM (read back through ROM port B):
  GOLD_BE  sha256 of the words as the CPU loads them (big-endian bytes of each word)
  GOLD_LE  sha256 of the little-endian memory image, i.e. sha256sum of the .bin
"""
import sys, os, struct, hashlib
out = sys.argv[1]
# --baud-div N: UART BAUD_DIV value (0 = 16 clocks/bit for fast sim, 26 = 115200 baud at 50 MHz on a board)
baud_div = int(sys.argv[sys.argv.index('--baud-div') + 1]) if '--baud-div' in sys.argv else 0

def r(v, n):
    return v & ((1 << n) - 1)
def I(op, rd, f3, rs1, imm):
    return r(imm,12)<<20 | rs1<<15 | f3<<12 | rd<<7 | op
def S(rs2, rs1, imm, f3=2):
    return r(imm>>5,7)<<25 | rs2<<20 | rs1<<15 | f3<<12 | r(imm,5)<<7 | 0x23
def B(f3, rs1, rs2, off):
    o = r(off, 13)
    return (o>>12&1)<<31 | (o>>5&0x3f)<<25 | rs2<<20 | rs1<<15 | f3<<12 | (o>>1&0xf)<<8 | (o>>11&1)<<7 | 0x63
def LUI(rd, imm20):
    return r(imm20,20)<<12 | rd<<7 | 0x37
def ADDI(rd, rs1, imm):
    return I(0x13, rd, 0, rs1, imm)
def ANDI(rd, rs1, imm):
    return I(0x13, rd, 7, rs1, imm)
def LW(rd, rs1, imm):
    return I(0x03, rd, 2, rs1, imm)
def SW(rs2, rs1, imm):
    return S(rs2, rs1, imm)
def JAL(rd, off):
    o = r(off, 21)
    return (o>>20&1)<<31 | (o>>1&0x3ff)<<21 | (o>>11&1)<<20 | (o>>12&0xff)<<12 | rd<<7 | 0x6f
def LI(rd, v):
    lo = v & 0xfff
    lo = lo - 0x1000 if lo & 0x800 else lo
    return [LUI(rd, (v - lo) >> 12), ADDI(rd, rd, lo)]

# App image, the rest of the 4 KB ROM is zero (the whole ROM gets hashed). It tests the Normal bus:
# RAM 0x1000_0000 with a byte write, and four accesses that must trap: IMEM and address 0 (not on this
# bus), one word past the RAM (no alias), a window past the last APB slave. It leaves 42 in RAM word 0 and
# the number of traps in word 2, or 0x7F in word 0 when a check failed
def app_program():
    p, fail = [JAL(0, 24)], []                                    # over the trap handler, to word 6
    p += [I(0x73, 31, 2, 0, 0x341), ADDI(31, 31, 4), I(0x73, 0, 1, 31, 0x341), ADDI(19, 19, 1), 0x30200073]
    p += [ADDI(31, 0, 4), I(0x73, 0, 1, 31, 0x305), ADDI(19, 0, 0), LUI(2, 0x10000)]
    p += [ADDI(1, 0, 42), SW(1, 2, 0)]
    p += LI(15, 0x11223344) + [SW(15, 2, 4), ADDI(16, 0, 0xAA), S(16, 2, 5, f3=0), LW(17, 2, 4)] + LI(18, 0x1122AA44)
    fail.append((len(p), 17, 18)); p.append(0)
    p += [LUI(3, 0x20000), LW(4, 3, 0), LW(4, 0, 0), LUI(3, 0x10001), SW(0, 3, 0), LUI(3, 0x40005), LW(4, 3, 0)]
    p += [LW(17, 2, 0)]
    fail.append((len(p), 17, 1)); p.append(0)
    p += [ADDI(18, 0, 4)]
    fail.append((len(p), 19, 18)); p.append(0)
    p += [SW(19, 2, 8)]
    # The flash through the SPI window of the App bus (0x4000_4000): read command, address 0, then the first word
    p += [LUI(6, 0x40004), ADDI(8, 0, 1), SW(8, 6, 0)]
    for byte in (0x03, 0, 0, 0):
        p += [ADDI(8, 0, byte), SW(8, 6, 4), LW(7, 6, 0x10)]
        p += [B(1, 7, 0, -4)]
    p += [SW(0, 6, 8), LW(7, 6, 0x10)]
    p += [B(1, 7, 0, -4)]
    # Word 0 of the flash is the first App word (SoC_Top_tb), or the "HRFW" magic of a signed image (SoC_Fw_tb)
    p += [LW(17, 6, 0xC), SW(0, 6, 0)] + LI(18, p[0])
    p += [B(0, 17, 18, 16)]                                       # equal: skip the second compare
    p += LI(18, 0x57465248)
    fail.append((len(p), 17, 18)); p.append(0)
    p += [ADDI(1, 0, 1), SW(1, 2, 12), JAL(0, 0)]
    bad = 4 * len(p)
    p += [ADDI(1, 0, 0x7F), SW(1, 2, 0), JAL(0, 0)]
    for idx, a, b in fail:
        p[idx] = B(1, a, b, bad - 4 * idx)
    return p + [0] * (1024 - len(p))
APP = app_program()

GOLD_AT   = 0x7C0                         # byte offset of the golden hashes in the Boot ROM data window
GOLD_BE   = GOLD_AT
GOLD_LE   = GOLD_AT + 0x20
digest_be = hashlib.sha256(b''.join(struct.pack('>I', w) for w in APP)).digest()
digest_le = hashlib.sha256(b''.join(struct.pack('<I', w) for w in APP)).digest()

prog, labels, fix = [], {}, []
def emit(*ws):
    for w in ws: prog.append(w)
def here():
    return 4 * len(prog)
def br(kind, f3, rs1, rs2, label):
    fix.append((len(prog), kind, f3, rs1, rs2, label))
    prog.append(0)
uniq = [0]
def new_label(base):
    uniq[0] += 1
    name = "%s%d" % (base, uniq[0])
    labels[name] = here()
    return name

def poll_bit(base_reg, off, mask):
    """spin until (mem[base_reg + off] & mask) != 0, using x21"""
    name = new_label('poll')
    emit(LW(21, base_reg, off), ANDI(21, 21, mask))
    br('b', 0, 21, 0, name)

def check_hash(gold_off, fail_label):
    """compare the 8 SHA-256 result words (x1 = SHA base) with the golden hash in the Boot ROM"""
    for i in range(8):
        emit(LW(4, 1, 0x50 + 4 * i), LW(5, 0, gold_off + 4 * i))
        br('b', 1, 4, 5, fail_label)

# Trap handler (P-24): SoC_Top routes a CPU bus error to data_err, and this program makes bus errors on purpose.
# The handler resumes after the faulting instruction and counts the faults in x19 (x31 is its scratch)
emit(JAL(0, 24))                                                 # over the handler, to word 6
emit(I(0x73, 31, 2, 0, 0x341), ADDI(31, 31, 4), I(0x73, 0, 1, 31, 0x341), ADDI(19, 19, 1), 0x30200073)   # csrr mepc, +4, csrw mepc, count, mret
emit(ADDI(31, 0, 4), I(0x73, 0, 1, 31, 0x305), ADDI(19, 0, 0))   # mtvec = 4, no fault yet

# RAM 0x1000_0000
emit(LUI(10, 0x10000), ADDI(11, 0, 0x55), SW(11, 10, 0), LW(12, 10, 0))
br('b', 1, 12, 11, 'fail')
# SB over AXI must change only byte 1 of the word (checks WSTRB all the way to RAM)
emit(*LI(15, 0x11223344), SW(15, 10, 4), ADDI(16, 0, 0xAA), S(16, 10, 5, f3=0), LW(17, 10, 4), *LI(18, 0x1122AA44))
br('b', 1, 17, 18, 'fail')
# SHA-256("abc")
emit(LUI(1, 0x50000), *LI(2, 0x61626380), SW(2, 1, 0))
for i in range(1, 15):
    emit(SW(0, 1, 4 * i))
emit(ADDI(2, 0, 0x18), SW(2, 1, 60), ADDI(2, 0, 3), SW(2, 1, 0x40))
labels['poll'] = here()
emit(LW(3, 1, 0x44), ANDI(3, 3, 1))
br('b', 0, 3, 0, 'poll')
emit(LW(4, 1, 0x50), *LI(5, 0xba7816bf))
br('b', 1, 4, 5, 'fail')
emit(LW(4, 1, 0x6C), *LI(5, 0xf20015ad))
br('b', 1, 4, 5, 'fail')
# The App ROM window is gone (M7): a write to 0x6000_0004 gets DECERR like any address that maps to nothing
emit(LUI(9, 0x60000), SW(0, 9, 4))
# SYSCSR.BUS_ERR must have caught it: valid, write, DECERR (0xF) at 0x6000_0004. Then clear it
emit(LUI(20, 0x40000), LW(21, 20, 0x18), ADDI(22, 0, 0xF))
br('b', 1, 21, 22, 'fail')
emit(LW(21, 20, 0x1C), *LI(22, 0x60000004))
br('b', 1, 21, 22, 'fail')
emit(ADDI(22, 0, 1), SW(22, 20, 0x18), LW(21, 20, 0x18))
br('b', 1, 21, 0, 'fail')
# 0x7000_0000 maps to nothing: DECERR, the bus doesn't hang, reads return 0
emit(LUI(14, 0x70000), LW(13, 14, 0), SW(13, 14, 0))
br('b', 1, 13, 0, 'fail')
# BUS_ERR keeps the read DECERR (0xD) and flags the write after it as overflow (0x10). Then clear it
emit(LW(21, 20, 0x18), ADDI(22, 0, 0x1D))
br('b', 1, 21, 22, 'fail')
emit(LW(21, 20, 0x1C), LUI(22, 0x70000))
br('b', 1, 21, 22, 'fail')
emit(ADDI(22, 0, 1), SW(22, 20, 0x18))
# The memories do not alias: one word past each of them is DECERR and reads 0, not word 0 again
# (Boot ROM 16 KB, Master RAM 8 KB). The old App ROM window reads 0 as well
for hi in (0x60001, 0x00004, 0x10002):
    emit(LUI(14, hi), LW(13, 14, 0))
    br('b', 1, 13, 0, 'fail')
emit(ADDI(22, 0, 1), SW(22, 20, 0x18))
# The upper half of the 8 KB Master RAM is real memory: writing 0x1000_1100 leaves 0x1000_0100 alone
emit(LUI(14, 0x10000), SW(0, 14, 0x100), LUI(13, 0x10001), ADDI(15, 0, 0x55), SW(15, 13, 0x100), LW(8, 13, 0x100))
br('b', 1, 8, 15, 'fail')
emit(LW(8, 14, 0x100))
br('b', 1, 8, 0, 'fail')
# The old App ROM window reads 0 (DECERR), not the App image
emit(LUI(9, 0x60000), LW(8, 9, 4))
br('b', 1, 8, 0, 'fail')
emit(ADDI(22, 0, 1), SW(22, 20, 0x18))
# APB through the bridge: SYSCSR CHIP_ID, UART0 sends "OK", BOOT_STATUS lights the LEDs, one UART byte back -> LEDs
emit(LUI(20, 0x40000), LW(21, 20, 4), *LI(22, 0x48524F54))
br('b', 1, 21, 22, 'fail')
emit(LUI(23, 0x40001), ADDI(31, 0, baud_div), SW(31, 23, 0xC))   # BAUD_DIV (0 by default for sim)
emit(ADDI(24, 0, ord('O')), SW(24, 23, 0), ADDI(24, 0, ord('K')), SW(24, 23, 0))
emit(LUI(25, 0x40000), ADDI(26, 0, 0xA5), SW(26, 25, 0x28))       # LED = 0xA5 tells the tb to send a byte on RX
labels['rxwait'] = here()
emit(LW(27, 23, 8), ANDI(27, 27, 4))
br('b', 0, 27, 0, 'rxwait')
emit(LW(28, 23, 4), ANDI(28, 28, 0xFF), SW(28, 25, 0x28), LW(21, 25, 0x28))   # LED = the byte received
br('b', 1, 21, 28, 'fail')
emit(LUI(29, 0x40009), LW(30, 29, 0))                           # window past the last APB slave -> SLVERR, no hang
emit(LUI(29, 0x40007), LW(30, 29, 0))                           # empty APB slot 7 -> SLVERR as well
emit(LUI(29, 0x40002), LW(30, 29, 0), LUI(29, 0x40003), LW(30, 29, 0))   # removed GPIO0 and TIMER0 -> SLVERR
# Eleven bus errors so far: ROM window write and read, 0x7000_0000 read and write, three reads past a memory,
# these four APB reads
emit(ADDI(22, 0, 11))
br('b', 1, 19, 22, 'fail')

# ---- SPI helpers: the flash is reachable only through the SPI window 0x2002_0000 (M7), rb = register holding its base ----
def spi_wait_idle(rb=9):
    name = new_label('spi')
    emit(LW(21, rb, 0x10), ANDI(21, 21, 1))
    br('b', 1, 21, 0, name)
def spi_open(rb):
    """/CS low, flash read 03h at address 0 (uses x8)"""
    emit(ADDI(8, 0, 1), SW(8, rb, 0))
    for byte in (0x03, 0, 0, 0):
        emit(ADDI(8, 0, byte), SW(8, rb, 4))
        spi_wait_idle(rb)
def spi_next_word(rb, dst):
    """four bytes in, little-endian word in dst (uses x21)"""
    emit(SW(0, rb, 8))
    spi_wait_idle(rb)
    emit(LW(dst, rb, 0xC))

# ---- IMEM 0x2000_0000: the App Core fetches from it. The Master fills it while the App is held ----
emit(LUI(11, 0x20020))
spi_open(11)
emit(LUI(9, 0x20000), ADDI(8, 0, 1024))
labels['cp'] = here()
spi_next_word(11, 6)
emit(SW(6, 9, 0), ADDI(9, 9, 4), ADDI(8, 8, -1))
br('b', 1, 8, 0, 'cp')
emit(SW(0, 11, 0))                                              # /CS high
# Full words only: a byte write gets SLVERR and leaves the word alone. 0x2000_1000 is DECERR, not word 0
emit(LUI(9, 0x20000), S(0, 9, 4, f3=0), LW(8, 9, 4), *LI(5, APP[1]))
br('b', 1, 8, 5, 'fail')
emit(LUI(14, 0x20001), ADDI(13, 0, 0), LW(13, 14, 0))
br('b', 1, 13, 0, 'fail')
emit(ADDI(22, 0, 13))
br('b', 1, 19, 22, 'fail')
emit(ADDI(22, 0, 1), SW(22, 20, 0x18))

# ---- Firewall 0x2001_0000: the App RAM, open to the Secure core while the App Core is held ----
emit(LUI(9, 0x20010), *LI(15, 0x11223344), SW(15, 9, 0x200), ADDI(16, 0, 0xAA), S(16, 9, 0x201, f3=0))
emit(LW(17, 9, 0x200), *LI(18, 0x1122AA44))
br('b', 1, 17, 18, 'fail')
emit(LUI(14, 0x20011), ADDI(13, 0, 0), LW(13, 14, 0))           # one word past the window: DECERR
br('b', 1, 13, 0, 'fail')
emit(ADDI(22, 0, 14))
br('b', 1, 19, 22, 'fail')
emit(ADDI(22, 0, 1), SW(22, 20, 0x18))

# ---- SPI 0x2002_0000: the Secure core reads the flash (the App ROM behind a serial front-end) while the App is held ----
emit(LUI(9, 0x20020))
spi_open(9)                                                     # /CS low, read, address 0
for k in (0, 1, 2):
    spi_next_word(9, 21)                                        # four bytes in
    if k > 0:                                                   # word 0 is the one the tamper run changes
        emit(*LI(18, APP[k]))                                   # the same word of the image
        br('b', 1, 21, 18, 'fail')
emit(SW(0, 9, 0))                                               # /CS high

# ---- Secure boot: hash the whole 4 KB flash image and compare it with the golden hash in the Boot ROM ----
# 1) The CPU reads the image through SPI and copies 64 blocks of 16 words into the SHA-256 block registers
emit(LUI(11, 0x20020))
spi_open(11)
emit(LUI(1, 0x50000), ADDI(3, 0, 64), ADDI(7, 0, 3))                    # x7 = CTRL: START | INIT, then START only
labels['blk'] = here()
emit(ADDI(8, 0, 16), ADDI(9, 1, 0))
labels['wd'] = here()
spi_next_word(11, 6)
emit(SW(6, 9, 0), ADDI(9, 9, 4), ADDI(8, 8, -1))
br('b', 1, 8, 0, 'wd')
emit(SW(7, 1, 0x40), ADDI(7, 0, 1))
poll_bit(1, 0x44, 1)
emit(ADDI(3, 3, -1))
br('b', 1, 3, 0, 'blk')
emit(SW(0, 11, 0))                                                      # /CS high
# padding block for a 4096-byte message: 0x80, zeros, bit length 0x8000
emit(LUI(4, 0x80000), SW(4, 1, 0))
for i in range(1, 15):
    emit(SW(0, 1, 4 * i))
emit(LUI(4, 0x8), SW(4, 1, 60), SW(7, 1, 0x40))
poll_bit(1, 0x44, 1)
check_hash(GOLD_BE, 'tamper')

# Good image: Boot Guard must still be open
emit(LUI(24, 0x40000), LW(21, 24, 0x20))
br('b', 1, 21, 0, 'fail')
# Release the App Core, APP_CTRL must read back 1
emit(LUI(6, 0x40000), ADDI(7, 0, 1), SW(7, 6, 0), LW(21, 6, 0))
br('b', 1, 21, 7, 'fail')
# The App runs now: the Secure side can neither read nor write the IMEM (SLVERR, reads return 0)
emit(LUI(9, 0x20000), ADDI(8, 0, 0), LW(8, 9, 0), SW(0, 9, 0), ADDI(22, 0, 16))
br('b', 1, 19, 22, 'fail')
br('b', 1, 8, 0, 'fail')
# and the Firewall is closed: no read, no write of the App RAM, and the SPI window is closed too
emit(LUI(9, 0x20010), ADDI(10, 0, 0), LW(10, 9, 0x200), SW(0, 9, 0x200), ADDI(22, 0, 18))
br('b', 1, 19, 22, 'fail')
br('b', 1, 10, 0, 'fail')
emit(LUI(9, 0x20020), ADDI(10, 0, 0), LW(10, 9, 0xC), SW(0, 9, 0), ADDI(22, 0, 20))
br('b', 1, 19, 22, 'fail')
br('b', 1, 10, 0, 'fail')
labels['pass'] = here()
emit(JAL(0, 0))

# Tampered image: lock the App out for good and clear its RAM, then try to release it anyway (must not work)
labels['tamper'] = here()
emit(LUI(24, 0x40000), ADDI(22, 0, 1), SW(22, 24, 0x20))
poll_bit(24, 0x20, 4)                                            # GUARD.ZERO_DONE
emit(LUI(6, 0x40000), ADDI(7, 0, 1), SW(7, 6, 0))
emit(LUI(25, 0x40000), ADDI(26, 0, 0xEE), SW(26, 25, 0x28))         # LED = 0xEE
emit(JAL(0, 0))

# Any other check failed: LED = 0xFF and stop
labels['fail'] = here()
emit(LUI(25, 0x40000), ADDI(26, 0, 0xFF), SW(26, 25, 0x28))
emit(JAL(0, 0))
for idx, kind, f3, rs1, rs2, label in fix:
    prog[idx] = B(f3, rs1, rs2, labels[label] - 4 * idx)

assert 4 * len(prog) <= GOLD_AT, "code overlaps the golden hashes in the Boot ROM"
rom = prog + [0] * (GOLD_AT // 4 - len(prog)) + list(struct.unpack('>8I', digest_be)) + list(struct.unpack('>8I', digest_le))

def dump(name, ws):
    with open(os.path.join(out, name), 'w') as f:
        f.write("\n".join("%08x" % w for w in ws) + "\n")
dump("boot.hex", rom)
dump("app.hex", APP)
with open(os.path.join(out, "labels.vh"), "w") as f:
    f.write("localparam PASS_PC = 32'h%08x, FAIL_PC = 32'h%08x;\n" % (labels['pass'], labels['fail']))
print(len(prog), "words; pass@%x fail@%x tamper@%x" % (labels['pass'], labels['fail'], labels['tamper']))
