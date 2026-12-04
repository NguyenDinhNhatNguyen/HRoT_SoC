"""Flowchart pages of the two-world architecture: Secure Boot, tamper and lockdown, bus errors, interrupts and WFI,
reset and power, verification.

Facts: fw/secure_boot/secure_boot.c and secure_boot.h, rtl/periph/SYSCSR.v, rtl/top/SoC_Top.v, sim/regress.sh.
"""
from dlib import Page


def stack(p, cx, y0, items, w=300, gap=34):
    """Items top to bottom around centre x: (kind, label, h, style kind). Returns ids, (y, h) list and the end y."""
    ids, pos = [], []
    y = y0
    for kind, label, h, k in items:
        if kind == "term":
            i = p.term(label, cx - (w - 60) // 2, y, w - 60, h, k)
        elif kind == "dec":
            i = p.decision(label, cx - (w + 20) // 2, y, w + 20, h)
        else:
            i = p.step(label, cx - w // 2, y, w, h, k)
        ids.append(i)
        pos.append((y, h))
        y += h + gap
    return ids, pos, y


def secure_boot_flow():
    p = Page("11 Secure Boot Flow", 1560, 1700)
    p.text("Secure Boot (fw/secure_boot/secure_boot.c, secure_boot_run)", 40, 8, 900, 28, 16, True)
    cx, w = 330, 340
    x0 = cx - w // 2
    y = 50
    ids = []

    def place(kind, label, h, k="bus"):
        nonlocal y
        if kind == "term":
            i = p.term(label, x0 + 40, y, w - 80, h, k)
        elif kind == "step":
            i = p.step(label, x0, y, w, h, k)
        else:
            i = p.decision(label, x0 - 10, y, w + 20, h)
        ids.append((i, y, h))
        y += h + 40
        return i

    s0 = place("term", "Reset (POR)", 40, "ok")
    s1 = place("step", "Lõi Secure chạy từ Boot ROM 0x0000_0000<br>SYSCSR giữ lõi Main reset (APP_RUN = 0)", 54, "core")
    s2 = place("step", "Khởi tạo UART0, bật WDT (SB_WDT_LOAD)", 40)
    d1 = place("dec", "Tự kiểm SHA-256 đạt?", 70)
    s3 = place("step", "Xóa BUS_ERR. Đọc header 32 byte (8 từ) từ flash qua SPI", 56, "per")
    d2 = place("dec", "Lỗi bus hoặc SPI không trả lời?", 74)
    d3 = place("dec", "Header đúng?<br>(magic, độ dài, tag trong 4 KB)", 84)
    s4 = place("step", "Đọc phần còn lại qua SPI: lệnh, dữ liệu, tag<br>(đúng độ dài ghi trong header)", 60, "per")
    d4 = place("dec", "Lỗi bus hoặc SPI không trả lời?", 74)
    s5 = place("step", "HMAC-SHA256 trên header, lệnh, dữ liệu bằng khóa fw_key<br>(lõi SHA-256), kick WDT", 62, "sha")
    d5 = place("dec", "Lỗi SHA-256?", 64)
    d6 = place("dec", "Tag tính được = tag trong gói?", 74)
    d7 = place("dec", "Phiên bản >= FW_IMAGE_MIN_VERSION?", 74)
    s6 = place("step", "Ghi đoạn dữ liệu vào RAM App qua Firewall<br>(phần còn lại của RAM App ghi 0)", 60, "sec")
    d8 = place("dec", "Lỗi bus khi ghi?", 64)
    s7 = place("step", "Ghi đoạn lệnh vào IMEM qua cổng của Secure<br>(phần còn lại của IMEM ghi 0)", 60, "sec")
    d9 = place("dec", "Lỗi bus khi ghi?", 64)
    s8 = place("step", "SYSCSR.APP_CTRL = 1 (APP_RUN)", 44, "sys")
    d10 = place("dec", "APP_CTRL đọc lại bằng 1?", 70)
    s9 = place("term", "Lõi Main được nhả (SB_RELEASED 0x01)", 48, "ok")
    s10 = place("step", "Vòng chính: kick WDT, ngủ WFI,<br>chuyển từ của lõi Main ra UART0, phục vụ khung Ascon", 62, "core")
    seq = [s0, s1, s2, d1, s3, d2, d3, s4, d4, s5, d5, d6, d7, s6, d8, s7, d9, s8, d10, s9, s10]
    for a, b in zip(seq, seq[1:]):
        p.wire(a, b, "", "n")
    by = {i: (yy, h) for i, yy, h in ids}
    # the yes or no that continues down the chart
    for i, lab in ((d1, "Có"), (d2, "Không"), (d3, "Có"), (d4, "Không"), (d5, "Không"), (d6, "Có"), (d7, "Có"),
                   (d8, "Không"), (d9, "Không"), (d10, "Có")):
        yy, h = by[i]
        p.text(lab, cx + 10, yy + h - 2, 50, 20, 11, True, "#2E7D32")
    codes = {d1: ("Không", "SB_SELFTEST_FAIL 0x5F"), d2: ("Có", "SB_BUS_ERROR 0xBE<br>hoặc SB_HW_ERROR 0xE0"),
             d3: ("Không", "SB_LOCKED 0xEE<br>Bad image header"), d4: ("Có", "SB_BUS_ERROR 0xBE<br>hoặc SB_HW_ERROR 0xE0"),
             d5: ("Có", "SB_HW_ERROR 0xE0"), d6: ("Không", "SB_LOCKED 0xEE<br>Tag mismatch"),
             d7: ("Không", "SB_LOCKED 0xEE<br>Version below the floor"), d8: ("Có", "SB_BUS_ERROR 0xBE"),
             d9: ("Có", "SB_BUS_ERROR 0xBE"), d10: ("Không", "SB_VERIFY_FAIL 0xBF")}
    for i, (lab, code) in codes.items():
        yy, h = by[i]
        b = p.step("fail(%s)" % code, 700, yy + h / 2 - 24, 260, 48, "bad")
        p.wire(i, b, lab, "bad", exit=("1", "0.5"), entry=("0", "0.5"))
    fx, fy, fw = 1120, 190, 420
    fh = 700
    fail = p.group("fail(code, why): mọi nhánh lỗi đều chạy chuỗi này", fx, fy, fw, fh, "sec", dashed=False, size=13)
    steps = [("1. Kick WDT", 40), ("2. Ghi lý do ra UART0", 40),
             ("3. Ghi SYSCSR.GUARD = LOCK<br>Boot Guard khóa lõi Main (dính tới POR)", 62),
             ("4. Phần cứng xóa RAM App và IMEM (1024 từ mỗi nơi)", 58),
             ("5. Chờ GUARD.ZERO_DONE (giới hạn SB_GUARD_POLL_LIMIT)", 58),
             ("6. Ghi ', App locked out', BOOT_STATUS = mã kết quả (LED), kick WDT", 64)]
    sy = fy + 60
    sids = []
    for lab, hh in steps:
        sids.append(p.step(lab, fx + 30, sy, fw - 60, hh, "sec"))
        sy += hh + 30
    for a, b in zip(sids, sids[1:]):
        p.wire(a, b, "", "sec")
    p.text("ZERO_DONE không lên: kết quả SB_HW_ERROR 0xE0, lõi Main vẫn bị giữ reset vì LOCK đã đặt", fx + 30, sy - 4, fw - 60, 50, 11, False, "#B85450")
    end_bad = p.term("Lõi Main bị khóa<br>(mã kết quả trên LED)", fx + 80, fy + fh + 50, fw - 160, 56, "bad")
    p.wire(fail, end_bad, "", "bad")
    p.text("Đường trap: mọi trap (access fault, lệnh sai) vào trap_handler, rồi secure_boot_trap(), gọi cùng fail(SB_TRAP 0xAF)", fx, fy + fh + 140, fw, 50, 11, False, "#1F2937")
    return p


def tamper_flow():
    p = Page("12 Tamper and Lockdown Flow", 1560, 1160)
    p.text("Khóa khi bị tấn công (fail() trong secure_boot.c và Boot Guard của SYSCSR)", 40, 8, 1000, 28, 16, True)
    p.group("Firmware (lõi Secure)", 20, 50, 440, 1060, "core")
    p.group("Phần cứng (SYSCSR Boot Guard)", 540, 50, 460, 700, "sys")
    fi, fp, _ = stack(p, 240, 100, [
        ("term", "fail(code, why) được gọi<br>(sai tag, lỗi bus, trap...)", 52, "bad"),
        ("step", "Kick WDT, ghi lý do ra UART0", 44, "bus"),
        ("step", "Ghi SYSCSR.GUARD = LOCK", 44, "sys"),
        ("step", "Chờ GUARD.ZERO_DONE<br>(giới hạn SB_GUARD_POLL_LIMIT)", 52, "bus"),
        ("dec", "Thấy ZERO_DONE?", 70, None),
        ("step", "Ghi ', App locked out'<br>BOOT_STATUS = mã kết quả, kick WDT", 56, "bus"),
        ("term", "Lõi Main bị khóa (mã kết quả)", 44, "bad"),
    ], 330, 40)
    for a, b in zip(fi, fi[1:]):
        p.wire(a, b, "", "n")
    hz = p.step("Kết quả SB_HW_ERROR 0xE0: lõi Main vẫn bị giữ reset,<br>vì LOCK đã đặt", 70, 780, 340, 60, "bad")
    p.wire(fi[4], hz, "Không", "bad", pts=[(45, fp[4][0] + 35), (45, 810)], exit=("0", "0.5"), entry=("0", "0.5"), dashed=True)
    p.text("Có", 250, fp[4][0] + 74, 40, 20, 11, True, "#2E7D32")
    hi, hp, _ = stack(p, 770, 100, [
        ("step", "Cờ LOCK đặt (dính), zero_busy = 1,<br>zero_cnt = 0", 60, "sec"),
        ("step", "app_rst = 1 ngay<br>(sys_rst OR NOT APP_RUN OR LOCK)", 60, "sys"),
        ("step", "FSM zeroization ghi 0 vào RAM App và IMEM,<br>zero_cnt 0 tới 1023 (một từ mỗi chu kỳ)", 66, "sec"),
        ("step", "zero_busy = 0, zero_done = 1", 48, "sec"),
    ], 330, 40)
    for a, b in zip(hi, hi[1:]):
        p.wire(a, b, "", "sec")
    p.wire(fi[2], hi[0], "GUARD ghi", "sys", exit=("1", "0.5"), entry=("0", "0.5"))
    p.wire(hi[3], fi[3], "bit ZERO_DONE", "sec", exit=("0", "0.5"), entry=("1", "0.5"), dashed=True)
    p.group("Sau khi khóa", 540, 800, 460, 290, "zone")
    a1 = p.step("Thử nhả: ghi APP_CTRL = 1", 560, 850, 420, 40, "sys")
    a2 = p.decision("LOCK = 1?", 640, 920, 260, 70)
    a3 = p.step("Lõi Main vẫn bị giữ reset. Ghi APP_CTRL không có tác dụng", 560, 1030, 420, 50, "bad")
    p.wire(a1, a2, "", "n")
    p.wire(a2, a3, "Có (luôn luôn, tới POR)", "bad")
    p.group("Reset nào xóa LOCK?", 1040, 50, 480, 360, "zone")
    p.step("Reset phần mềm (SW_RESET key 0x5A5A_0001)<br>LOCK còn nguyên, lõi Main vẫn bị giữ", 1060, 110, 440, 60, "bad")
    p.step("Reset do watchdog<br>LOCK còn nguyên, lõi Main vẫn bị giữ", 1060, 210, 440, 60, "bad")
    p.step("Power-on reset (POR)<br>LOCK bị xóa, boot chạy lại từ đầu", 1060, 310, 440, 60, "ok")
    p.group("Các test của luồng này", 1040, 440, 480, 650, "zone")
    p.text("SoC_Top_tb +TAMPER: lật 1 bit của flash. Mong đợi: lõi Main bị giữ reset, RAM đọc 0, LED 0xEE, ghi APP_CTRL sau đó không có tác dụng.", 1060, 490, 440, 70, 12)
    p.text("SoC_Fw_tb: +TAMPER (sửa lệnh), +HEADER (sửa phiên bản, giữ tag), +ROLLBACK (gói cũ ký đúng), +BADLEN (độ dài vượt flash, chỉ đọc 8 từ), "
           "+FAULT (access fault ở lần đọc SPI cuối, trap rồi khóa).", 1060, 580, 440, 100, 12)
    p.text("SoC_App_tb: +TAMPER (sửa lệnh) và +TAMPERDATA (sửa dữ liệu). SoC_Attack_tb: App bị chiếm vẫn không chạm được bên Secure.", 1060, 700, 440, 70, 12)
    return p


def bus_flow():
    p = Page("15 Bus Transaction and Error Flow", 1560, 1180)
    p.text("Giao dịch bus và luồng lỗi (AXI4_Lite_Master.v, SoC_Top.v, SYSCSR.v)", 40, 8, 1000, 28, 16, True)
    ids, pos, _ = stack(p, 400, 60, [
        ("term", "Lõi Secure chạy lw hoặc sw", 50, "core"),
        ("step", "bus_stall = 1 tới khi có phản hồi<br>(lõi Secure là master duy nhất)", 60, "bus"),
        ("step", "AXI4-Lite Master: pha địa chỉ và dữ liệu<br>IDLE, WRITE_ADDR_DATA, WRITE_RESP, READ_ADDR, READ_DATA", 64, "bus"),
        ("dec", "Giải mã địa chỉ", 70, None),
        ("step", "Slave được chọn trả lời<br>RAM, Boot ROM, IMEM, Firewall, SHA-256, cầu APB", 60, "bus"),
        ("dec", "Mã phản hồi", 70, None),
        ("step", "OKAY: dữ liệu về, bus_stall = 0,<br>pipeline chạy tiếp", 56, "ok"),
    ], 340, 40)
    (s0, s1, s2, dd, sl, rc, okb) = ids
    for a, b in zip(ids[:3], ids[1:4]):
        p.wire(a, b, "", "n")
    p.wire(dd, sl, "Trúng", "n")
    p.wire(sl, rc, "", "n")
    p.wire(rc, okb, "OKAY", "ok")
    dflt = p.step("Không trúng, hoặc ngoài vùng của bộ nhớ,<br>hoặc 0x6000_0000 (đã bỏ):<br>slave mặc định trả DECERR, đọc ra 0", 780, pos[3][0] - 5, 340, 76, "neutral")
    p.wire(dd, dflt, "Không trúng", "n", exit=("1", "0.5"), entry=("0", "0.5"))
    p.step("Nguồn SLVERR: ghi vào Boot ROM, IMEM, Firewall hoặc SPI sau khi lõi Main chạy,<br>khe APB không có slave (PSLVERR)", 1180, pos[3][0] - 5, 340, 76, "bus")
    be = p.step("Bus Error Capture: SYSCSR.BUS_ERR giữ lỗi đầu tiên<br>(VALID, WRITE, RESP, OVERFLOW) và BUS_ERR_ADDR", 330, 760, 340, 66, "sys")
    p.wire(rc, be, "SLVERR hoặc DECERR", "bad", exit=("1", "0.5"), entry=("1", "0.5"), pts=[(660, pos[5][0] + 35), (730, pos[5][0] + 35), (730, 793)])
    p.wire(dflt, be, "DECERR", "bad", pts=[(950, 793)], exit=("0.5", "1"), entry=("1", "0.5"), dashed=True)
    cpu = p.step("CPU: data_err = 1 cùng chu kỳ với resp_valid<br>Trap: mcause 5 (load) hoặc 7 (store), mtval = địa chỉ", 60, 920, 360, 70, "core")
    p.wire(be, cpu, "", "bad", exit=("0.5", "1"), entry=("0.5", "0"))
    tr = p.step("Firmware trap_handler (Secure): ghi mcause, mepc, mtval,<br>rồi fail(SB_TRAP 0xAF): LOCK lõi Main, hiện mã", 60, 1050, 360, 70, "bad")
    p.wire(cpu, tr, "", "bad")
    p.text("Bus Normal của lõi Main là bus AXI4-Lite riêng: địa chỉ lạ DECERR, khe trống SLVERR, cả hai làm lõi Main trap (mcause 5 hoặc 7). Không có đường nào sang bus Secure.", 520, 920, 520, 90, 12)
    return p


def irq_flow():
    p = Page("16 Interrupt and Trap Flow", 1560, 1240)
    p.text("Ngắt, WFI và ngoại lệ (CSR_Unit.v, crt0.S, secure_boot.c)", 40, 8, 900, 28, 16, True)
    p.group("Bất đồng bộ: ngắt", 20, 50, 520, 780, "bus")
    p.group("Đồng bộ: ngoại lệ", 580, 50, 460, 780, "core")
    ids, pos, _ = stack(p, 280, 100, [
        ("term", "Nguồn kéo đường mức lên", 44, "per"),
        ("step", "Lõi Secure: PLIC-lite (UART0, WDT báo trước, Mailbox) vào irq_ext<br>Lõi Main: TIMER1 vào irq_timer, UART1, GPIO1, Mailbox OR vào irq_ext", 80, "per"),
        ("step", "mip.MTIP (bit 7) hoặc mip.MEIP (bit 11) lên, giữ mức tới khi nguồn tự xóa", 60, "core"),
        ("dec", "mstatus.MIE = 1 và bit mie đã bật<br>và lệnh không phải load hoặc store?", 100, None),
        ("step", "Vào trap: mepc = PC, mcause = 0x8000_000B (MEI) hoặc 0x8000_0007 (MTI)<br>MEI ưu tiên. MPIE = MIE, MIE = 0, PC = mtvec", 80, "core"),
    ], 420, 40)
    (i0, i1, i2, i3, i4) = ids
    for a, b in zip(ids, ids[1:]):
        p.wire(a, b, "", "n")
    p.text("Không: ngắt chờ. Sau reset MIE = 0 và mie = 0, nên firmware không bật ngắt vẫn chạy như cũ. Load hoặc store không bao giờ bị cắt hay chạy lại.", 40, 690, 230, 110, 11)
    ex = [("lệnh không hợp lệ", "2"), ("EBREAK", "3"), ("ECALL", "11"), ("access fault khi load (data_err)", "5, mtval = địa chỉ"),
          ("access fault khi store (data_err)", "7, mtval = địa chỉ")]
    e0 = p.term("Lệnh ở tầng MEM gây ngoại lệ", 640, 100, 340, 44, "core")
    y = 180
    eb = []
    for n, c in ex:
        eb.append(p.step("%s: mcause %s" % (n, c), 640, y, 340, 40, "core"))
        y += 60
    p.wire(e0, eb[0], "", "n")
    tr = p.step("Vào trap: mepc = PC của lệnh, mcause như trên,<br>MPIE = MIE, MIE = 0, PC = mtvec", 640, y + 10, 340, 66, "core")
    p.text("Lệnh cũ hoàn tất, lệnh trẻ hơn bị xả. Lệnh load gây lỗi không ghi thanh ghi.", 640, y + 100, 340, 50, 11)
    p.step("MRET (khi handler trả về): MIE = MPIE, PC = mepc", 640, y + 170, 340, 44, "bus")
    wfi = p.step("WFI: pipeline đứng tới khi có ngắt bật trong mie.<br>Lõi Secure ngủ sau khi nhả lõi Main, xung nhịp dừng khi CORE_CLOCK_GATE = 1.<br>Mailbox, WDT báo trước hoặc UART0 rảnh đánh thức", 1090, 100, 420, 110, "sys")
    h1 = p.step("crt0.S trap_entry: lập stack mới, đọc mcause, mepc, mtval", 340, 990, 360, 56, "bus")
    h2 = p.step("gọi trap_handler(mcause, mepc, mtval)", 340, 1090, 360, 44, "bus")
    p.wire(i4, h1, "", "n", exit=("0.5", "1"), entry=("0", "0.5"))
    p.wire(tr, h1, "", "n", pts=[(p.px(tr, 1) + 40 / 1.3, p.py(h1, 0.5))], exit=("1", "0.5"), entry=("1", "0.5"))
    p.wire(h1, h2, "", "n")
    d = p.decision("Firmware nào?", 380, 1160, 280, 70)
    p.wire(h2, d, "", "n")
    m = p.step("Secure: secure_boot_trap() ghi nguyên nhân, rồi fail(SB_TRAP 0xAF)<br>LOCK lõi Main, LED 0xAF", 40, 1260, 440, 60, "bad")
    a = p.step("App demo: trap_handler yếu lặp mãi", 560, 1260, 440, 60, "neutral")
    p.wire(d, m, "Secure Boot", "bad", exit=("0", "0.5"), entry=("0.5", "0"))
    p.wire(d, a, "App", "n", exit=("1", "0.5"), entry=("0.5", "0"))
    return p


def reset_flow():
    p = Page("17 Reset and Power Flow", 1560, 900)
    p.text("Reset và nguồn (SYSCSR.v, SoC_Top.v, Clock_Gate.v)", 40, 8, 900, 28, 16, True)
    por = p.block("Power-on reset (POR)", "reset_system: nguồn hoặc nút reset", 40, 100, 240, 70, "neutral")
    wdt = p.block("Watchdog hết giờ", "WDT, wdt_rst_req", 40, 240, 240, 70, "per")
    sw = p.block("Reset phần mềm", "Ghi SW_RESET = 0x5A5A_0001", 40, 380, 240, 70, "core")
    gen = p.block("Reset Generator (SYSCSR)", "Giữ sys_rst cao RST_HOLD chu kỳ sau yêu cầu cuối", 420, 240, 280, 90, "sys")
    p.wire(por, gen, "por_rst", "n", exit=("1", "0.5"), entry=("0", "0.2"))
    p.wire(wdt, gen, "wdt_rst_req", "n")
    p.wire(sw, gen, "sw_req", "n", exit=("1", "0.5"), entry=("0", "0.8"))
    g1 = p.group("Mọi sys_rst xóa (POR, WDT, reset phần mềm)", 820, 60, 700, 250, "sec")
    p.text("Bus, ngoại vi Secure, SHA-256, SPI, Mailbox, UART0, WDT<br>APP_RUN = 0 nên app_rst = 1: lõi Main và ngoại vi, bus Normal bị giữ reset<br>BOOT_STATUS về 0", 840, 110, 660, 130, 12)
    p.group("Chỉ POR xóa", 820, 360, 700, 230, "sys")
    p.text("Boot Guard LOCK, ZERO_BUSY, ZERO_DONE: lõi Main vẫn bị khóa sau boot hỏng<br>RST_CAUSE (bit POR, WDT, SW), xóa bằng cách ghi 1", 840, 410, 660, 130, 12)
    p.wire(gen, g1, "sys_rst", "sys")
    p.text("Boot bị treo thì WDT bắt, vì WDT chạy từ trước khi đọc flash. Reset giữ LOCK, nên boot hỏng một lần không thể nhả lõi Main sau reset của watchdog.", 420, 400, 340, 120, 12)
    cg = p.group("Ngủ và xung nhịp (P-38)", 40, 620, 1480, 240, "core")
    p.text("Sau khi nhả lõi Main, lõi Secure ngủ trên WFI. Khi CORE_CLOCK_GATE = 1 (ASIC_Top), xung nhịp lõi dừng ngay qua Clock_Gate (latch và AND), pipeline được giữ như lúc bus_stall. "
           "Mailbox, cờ báo trước của WDT hoặc UART0 rảnh đánh thức, một reset cũng trả lại xung nhịp ở cạnh kế tiếp. FPGA để CORE_CLOCK_GATE = 0. "
           "Trong SoC_App_tb lõi Secure ngủ khoảng 73% thời gian sau khi nhả, WDT không reset.", 70, 680, 1420, 150, 13)
    return p


def verif_flow():
    p = Page("18 Verification Flow", 1700, 1060)
    p.text("Luồng kiểm chứng (make test, sim/regress.sh, rồi luồng FPGA)", 40, 8, 1000, 28, 16, True)
    src = p.block("Nguồn", "rtl, dv, fw, vp, script sim", 30, 300, 170, 80, "neutral")
    g = p.group("make test (QuestaSim 10.2c và SystemC, chạy trong WSL): 39 bước", 250, 50, 1050, 600, "bus")
    col = [
        ("Lõi", 280, [("11 testbench đơn vị", "core"), ("Chương trình ISA, trap, WFI", "core"), ("RISCV_Core_tb", "core"), ("Hazard", "core")]),
        ("UVM", 530, [("AXI4-Lite đầy đủ", "per"), ("Reset giữa giao dịch", "per"), ("SHA-256, SHA-256 có reset", "per"), ("APB peripherals", "per")]),
        ("Khối", 780, [("HAL SHA-256 trên máy", "sha"), ("APB peripherals (114 kiểm tra)", "per"), ("SPI_tb (1.208 kiểm tra)", "per"), ("Firewall_tb, IMEM_tb", "sec"), ("Bọc SRAM macro", "mem")]),
        ("SoC", 1030, [("Secure boot: đúng, +TAMPER, macro RAM", "sys"), ("Firmware: đúng, sửa, header, cũ, độ dài, lỗi", "sys"),
                       ("App: đúng, +TAMPER, +TAMPERDATA", "sys"), ("Tấn công, ngắt, ASIC_Top", "sys"), ("VP: 2 kịch bản", "sys")]),
    ]
    for title, x, items in col:
        p.text(title, x, 80, 200, 24, 13, True)
        yy = 115
        for n, k in items:
            p.block(n, "", x, yy, 230, 50, k)
            yy += 70
    reg = p.block("regress.sh", "Tìm dấu PASS trong từng log. ** Error, Fatal, MACRO ERROR là lỗi. Bước SKIP cũng là lỗi", 400, 560, 760, 70, "bus")
    res = p.term("PASS / FAIL từng bước<br>log trong build/logs/", 1360, 560, 250, 70, "ok")
    p.block("make cov", "Coverage của Questa: nhiều lượt, covergroup (SHA-256, APB, lõi) và code coverage", 1360, 380, 250, 110, "per")
    p.wire(src, g, "vsim, vlog, make", "n")
    p.wire(reg, res, "", "ok")
    p.group("Luồng FPGA (tách khỏi make test)", 250, 720, 1400, 290, "sys")
    p.block("DE2 và DE10-Nano", "Quartus II 13.0sp1, mỗi bước RTL", 290, 780, 300, 70, "sys")
    p.block("10 kit", "N-49: thêm DE10-Standard, DE2-115, DE0-Nano, Artix-7, KV260, Basys 3, Arty S7-50, ZedBoard", 290, 880, 300, 90, "sys")
    p.block("fpga/reports, PPA_FPGA.md", "Fit summary, Fmax, timing, utilization, công suất ước tính", 700, 830, 300, 80, "sys")
    p.text("Kiểm sau mỗi lần đổi RTL: bộ nhớ DE2 vẫn 233.472 bit, RISCV_Core:master_core có trong báo cáo map, WNS và WHS trên Vivado dương. Mô phỏng không thấy được các lỗi này: Quartus từng bỏ cả lõi vì cổng đọc thứ ba của ROM.",
           1060, 800, 560, 120, 12)
    return p


def kx_flow():
    """Page 22: Host - Main - Secure key exchange (docs/spec/Mailbox_Ascon_Protocol.md section 8)."""
    p = Page("22 Key Exchange Host Main Secure", 1560, 1060)
    p.text("Trao đổi khóa Host - Main - Secure (M9, fw/app/host_link.c, fw/secure_boot/mbox_service.c, fw/tools/kx_host.py)", 40, 8, 1500, 28, 16, True)
    p.group("Host (máy tính, UART1)", 20, 50, 440, 860, "zone")
    p.group("Lõi Main (host_link.c, không giữ khóa)", 500, 50, 520, 860, "core")
    p.group("Lõi Secure (mbox_service.c, giữ mọi khóa)", 1060, 50, 480, 860, "sec")
    h1 = p.step("Chọn Nh (16 byte ngẫu nhiên)<br>Gửi HELLO 01", 50, 110, 380, 56, "bus")
    m1 = p.step("Nhận khung A5 TYPE LEN<br>KX_START (Mailbox) chuyển Nh", 540, 110, 440, 56, "core")
    s1 = p.step("Ns = HRoTKX01 || bộ đếm<br>Ts = HMAC(psk, nhãn soc || Nh || Ns)<br>PENDING", 1090, 100, 420, 76, "sha")
    m2 = p.step("Gửi SERVER 81: Ns || Ts (48 byte)", 540, 215, 440, 50, "core")
    h2 = p.step("Kiểm Ts. Tính Ks = HMAC(psk, nhãn key || Nh || Ns)[0:16]<br>Th = HMAC(psk, nhãn hst || Nh || Ns). Gửi FINISH 02", 50, 300, 380, 76, "bus")
    m3 = p.step("KX_FINISH (Mailbox) chuyển Th", 540, 310, 440, 50, "core")
    s2 = p.step("Tính lại Th, so sánh<br>Đúng: Ks vào Secure RAM, xóa Nh và Ns, ACTIVE<br>Sai: xóa hết, STATUS 1", 1090, 290, 420, 86, "sha")
    m4 = p.step("Gửi READY 82 (hoặc ERR 8F + STATUS)", 540, 415, 440, 50, "core")
    h3 = p.step("Bản rõ 1 byte (LED), Ascon-AEAD128 khóa Ks<br>AD HRoT-SH1, nonce HRoTHN01 || bộ đếm<br>Gửi CMD 03", 50, 500, 380, 86, "bus")
    m5 = p.step("SESS_DEC chuyển nonce || bản mã || tag", 540, 510, 440, 50, "core")
    s3 = p.step("Kiểm tag rồi bộ đếm Host (cũ: STATUS 7)<br>Trả bản rõ (LED)", 1090, 500, 420, 66, "sha")
    m6 = p.step("GPIO1 = LED. Đọc công tắc<br>SESS_ENC chuyển {LED, công tắc}", 540, 620, 440, 60, "core")
    s4 = p.step("Ascon khóa Ks, AD HRoT-SS1<br>nonce HRoTSN01 || bộ đếm riêng", 1090, 620, 420, 60, "sha")
    m7 = p.step("Gửi SEALED 83: nonce || bản mã || tag", 540, 730, 440, 50, "core")
    h4 = p.step("Mở SEALED bằng Ks: thấy {LED, công tắc}", 50, 720, 380, 56, "bus")
    for a, b, k in ((h1, m1, "n"), (m1, s1, "mem"), (s1, m2, "mem"), (m2, h2, "n"), (h2, m3, "n"), (m3, s2, "mem"),
                    (s2, m4, "mem"), (m4, h3, "n"), (h3, m5, "n"), (m5, s3, "mem"), (s3, m6, "mem"), (m6, s4, "mem"),
                    (s4, m7, "mem"), (m7, h4, "n")):
        p.wire(a, b, "", k, dashed=True)
    p.text("Cả hai bên dùng chung khóa gốc psk (32 byte, khóa thử trong kx_key.h). Ts chứng minh SoC có psk, Th chứng minh Host có psk. Ks sinh mới mỗi lần bắt tay và không rời lõi Secure. Lõi Main chỉ chuyển gói.", 40, 925, 1480, 30, 12)
    p.text("Giới hạn L18: Ns là bộ đếm về 0 sau reset, nên một cặp Nh và SERVER cũ có thể bị phát lại sau reset. Phát lại gói CMD trong phiên bị chặn bằng bộ đếm nonce (STATUS 7).", 40, 965, 1480, 30, 12)
    p.text("Test: SoC_Link_tb (Host giả bằng vector của kx_host.py), mbox_host_test t_kx.", 40, 1005, 1480, 30, 12)
    return p
