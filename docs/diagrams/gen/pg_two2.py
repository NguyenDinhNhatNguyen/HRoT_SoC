"""Block pages of the two-world architecture: SYSCSR, peripherals and interrupts, security architecture,
Mailbox protocol, Firewall decision, VP, FPGA testbed.

Facts: rtl/periph/SYSCSR.v, rtl/top/SoC_Top.v, docs/spec/Security_Model.md, docs/spec/Mailbox_Ascon_Protocol.md.
"""
from dlib import Page


def syscsr():
    p = Page("07 SYSCSR and Boot Guard", 1560, 820)
    p.group("SYSCSR (rtl/periph/SYSCSR.v, APB +0x0000)", 290, 40, 1000, 740, "sys")
    por = p.block("por_rst", "Power-on hoặc nút reset, đã đồng bộ", 40, 100, 200, 56, "neutral")
    wdt = p.block("WDT Reset Request", "wdt_rst_req", 40, 200, 200, 56, "per")
    be_in = p.block("AXI4-Lite Master", "bus_err, cờ ghi, resp, địa chỉ", 40, 300, 200, 70, "bus")
    apb = p.block("Lõi Secure (APB)", "APP_CTRL, SW_RESET, GUARD, BOOT_STATUS, xóa BUS_ERR", 40, 540, 200, 80, "core")
    rg = p.block("Reset Generator", "POR, WDT hoặc SW_RESET key 0x5A5A_0001. Giữ sys_rst RST_HOLD chu kỳ", 330, 90, 270, 90, "sys")
    rc = p.block("RST_CAUSE (RW1C)", "Bit POR, WDT, SW. Sống qua SW và WDT reset", 330, 220, 270, 70, "sys")
    be = p.block("Bus Error Capture", "BUS_ERR: lỗi đầu tiên, overflow, W1C. BUS_ERR_ADDR", 330, 330, 270, 80, "sys")
    bs = p.block("BOOT_STATUS (0x28)", "[7:0] mã kết quả secure boot ra chân boot_status (LED). Về 0 khi sys_rst", 330, 450, 270, 80, "sys")
    lock = p.block("LOCK (GUARD bit 0)", "Dính. Chỉ POR xóa", 700, 220, 220, 70, "sec")
    zero = p.block("Zeroization FSM", "Bộ đếm 0..1023 ghi 0 vào RAM App và IMEM. ZERO_BUSY, ZERO_DONE", 1000, 220, 250, 80, "sec")
    ar = p.block("APP_RUN", "Về 0 khi sys_rst. Firmware ghi 1 sau khi kiểm đạt", 700, 430, 190, 90, "sys")
    gate = p.block("app_rst", "sys_rst OR NOT APP_RUN OR LOCK", 1000, 430, 250, 80, "sys")
    sysrst = p.block("sys_rst của thế giới Secure", "Reset bus, ngoại vi, SHA, Mailbox", 1340, 90, 190, 60, "neutral")
    ramw = p.block("RAM App và IMEM", "Ghi 0 (zero_en, zero_addr)", 1340, 220, 190, 70, "mem")
    acore = p.block("Lõi Main, bus Normal và ngoại vi", "Bị giữ reset khi app_rst = 1", 1340, 430, 190, 80, "core")
    p.wire(por, rg, "por_rst", "n", exit=("1", "0.5"), entry=("0", "0.3"))
    p.wire(wdt, rg, "wdt_rst_req", "n", exit=("1", "0.5"), entry=("0", "0.7"))
    p.wire(rg, sysrst, "sys_rst", "n", exit=("1", "0.5"), entry=("0", "0.5"))
    p.wire(rg, rc, "Cause", "sys")
    p.wire(be_in, be, "bus_err", "bus", exit=("1", "0.5"), entry=("0", "0.5"))
    p.wire(apb, ar, "APP_CTRL ghi", "core", pts=[(795, 580)], exit=("1", "0.7"), entry=("0.5", "1"))
    p.wire(apb, bs, "BOOT_STATUS ghi", "core", pts=[(280, 580), (280, 490)], exit=("1", "0.3"), entry=("0", "0.5"))
    p.wire(apb, lock, "GUARD.LOCK ghi", "core", pts=[(650, 600), (650, 255)], exit=("1", "0.8"), entry=("0", "0.5"))
    p.wire(lock, zero, "Start", "sec")
    p.wire(zero, ramw, "Zeroization", "sec", exit=("1", "0.5"), entry=("0", "0.5"), pts=[(1300, 260), (1300, 255)])
    p.wire(ar, gate, "APP_RUN", "sys", exit=("1", "0.5"), entry=("0", "0.3"))
    p.wire(lock, gate, "LOCK", "sec", pts=[(909, 485)], exit=("0.95", "1"), entry=("0", "0.7"))
    p.wire(gate, acore, "app_rst", "sys")
    p.text("LOCK chỉ POR xóa, nên không có reset phần mềm hay WDT nào mở khóa lõi Main sau khi boot hỏng. RST_CAUSE và LOCK không bị sys_rst xóa. "
           "Không còn cổng nhả bằng phần cứng (VERIFY_GATE bỏ cùng Boot_Verifier): firmware tự quyết nhả sau khi kiểm HMAC. "
           "Thanh ghi chỉ đọc: CHIP_ID, VERSION, BOOT_STRAP.", 330, 600, 900, 120, 12)
    return p


def peripherals():
    p = Page("08 Secure Peripherals and Interrupts", 1560, 760)
    p.group("Ngoại vi Secure (rtl/periph, khe APB 1, 4, 5, 6)", 20, 20, 1520, 720, "bus")
    uart = p.block("UART0 (+0x1000)", "8N1, lấy mẫu 16x, FIFO 8 byte. Ngắt RX_VALID hoặc TX_IDLE", 60, 100, 240, 70, "per")
    wdt = p.block("WDT (+0x4000)", "LOAD, KICK key 0x5A5A_0002, reset khi hết giờ, cờ báo trước khi COUNT <= LOAD/2", 60, 260, 240, 100, "per")
    mb = p.block("Mailbox, phía Secure (+0x6000)", "mbox_irq_s khi có từ hoặc burst đang chờ (IRQ_EN)", 60, 440, 240, 80, "per")
    plic = p.block("PLIC-lite (+0x5000)", "8 nguồn mức, chỉ số nhỏ nhất thắng. Claim, Complete. Nguồn 0 UART0, 1 WDT báo trước, 3 Mailbox, 2 và 4-7 trống", 520, 200, 280, 150, "per")
    core = p.block("Lõi Secure", "mip.MEIP (irq_ext). Không có ngắt timer (TIMER0 đã bỏ)", 1060, 100, 260, 80, "core")
    wfi = p.block("Ngủ trên WFI", "Sau khi nhả lõi Main, lõi Secure ngủ. UART0 rảnh, WDT báo trước, Mailbox đánh thức. Xung nhịp lõi dừng khi CORE_CLOCK_GATE = 1", 1060, 250, 260, 120, "sys")
    sysc = p.block("SYSCSR", "RST_CAUSE bit 1: WDT", 1060, 440, 260, 60, "sys")
    amb = p.block("Mailbox, phía Normal (0x4000_3000 trên bus Normal)", "irq_a vào irq_ext của lõi Main, cùng UART1 và GPIO1", 1060, 570, 260, 90, "per")
    ex = p.px(plic, 0) - 50 / 1.3
    p.wire(uart, plic, "Nguồn 0", "irq", pts=[(ex, p.py(uart, 0.5)), (ex, p.py(plic, 0.2))], exit=("1", "0.5"), entry=("0", "0.2"))
    p.wire(wdt, plic, "Nguồn 1", "irq", pts=[(ex, p.py(wdt, 0.5)), (ex, p.py(plic, 0.5))], exit=("1", "0.5"), entry=("0", "0.5"))
    p.wire(mb, plic, "Nguồn 3", "irq", pts=[(ex, p.py(mb, 0.5)), (ex, p.py(plic, 0.8))], exit=("1", "0.5"), entry=("0", "0.8"))
    ex2 = p.px(core, 0) - 60 / 1.3
    p.wire(plic, core, "irq_ext", "irq", pts=[(ex2, p.py(plic, 0.5)), (ex2, p.py(core, 0.5))], exit=("1", "0.5"), entry=("0", "0.5"))
    p.wire(core, wfi, "wfi_sleep", "sys", exit=("0.5", "1"), entry=("0.5", "0"), dashed=True)
    low = p.py(mb, 1) + 30 / 1.25
    p.wire(wdt, sysc, "wdt_rst_req khi hết giờ", "sys", pts=[(p.px(wdt, 1) + 30 / 1.3, p.py(wdt, 0.85)), (p.px(wdt, 1) + 30 / 1.3, p.py(plic, 1) + 40 / 1.25),
                                                            (p.px(sysc, 0) - 50 / 1.3, p.py(plic, 1) + 40 / 1.25), (p.px(sysc, 0) - 50 / 1.3, p.py(sysc, 0.5))],
           exit=("1", "0.85"), entry=("0", "0.5"))
    p.wire(mb, amb, "Từ và burst hai chiều", "mem", pts=[(p.px(mb, 0.5), p.py(amb, 0.5)), ], exit=("0.5", "1"), entry=("0", "0.5"), dashed=True)
    p.text("Thế giới Normal có UART1, GPIO1, TIMER1 và Mailbox riêng (trang 09). TIMER1 vào irq_timer của lõi Main, các nguồn còn lại OR vào irq_ext.", 380, 680, 640, 40, 11)
    return p


def security_arch():
    p = Page("10 Security Architecture", 1620, 880)
    p.text("Chuỗi tin cậy và các lớp bảo vệ (docs/spec/Security_Model.md, SR-01 đến SR-18)", 30, 10, 1000, 28, 16, True)
    p.group("Chuỗi tin cậy: từ boot tới khi nhả lõi Main", 20, 50, 1580, 250, "root", dashed=False)
    chain = [("Boot ROM", "Mã không sửa được, có khóa HMAC thử (SR-04)", "mem"),
             ("Firmware Secure Boot", "Chỉ chạy trên lõi Secure", "core"),
             ("Đọc gói qua SPI", "Header trước, rồi đúng độ dài gói (SR-18)", "per"),
             ("HMAC-SHA256", "Kiểm tag trên header, lệnh, dữ liệu (SR-04)", "sha"),
             ("Ngưỡng phiên bản", "Gói cũ bị từ chối (SR-06)", "sec"),
             ("Ghi bản đã kiểm", "Vào IMEM và RAM App qua Firewall (SR-12, SR-14)", "sec"),
             ("Lõi Main", "Bị giữ reset tới khi APP_RUN (SR-01)", "core")]
    ids = []
    for i, (n, d, k) in enumerate(chain):
        ids.append(p.block(n, d, 40 + i * 223, 130, 190, 100, k))
    for a, b in zip(ids, ids[1:]):
        p.wire(a, b, "", "n")
    p.group("Các lớp bảo vệ quanh chuỗi", 20, 330, 1580, 520, "zone")
    lay = [("Boot Guard LOCK", "Dính tới POR. Khóa lõi Main sau boot hỏng (SR-05)", "sec"),
           ("Zeroization", "Phần cứng xóa RAM App và IMEM khi LOCK (SR-05)", "sec"),
           ("Firewall", "Secure chỉ ghi vùng Normal khi lõi Main còn reset (SR-14)", "sec"),
           ("IMEM chỉ đọc với lõi Main", "Chỉ có cổng lấy lệnh về phía Normal (SR-13)", "mem"),
           ("Bus Normal riêng", "Lõi Main không có đường sang bus Secure (SR-09)", "core"),
           ("Giải mã không alias", "Ngoài vùng trả DECERR. Flash chỉ qua SPI (SR-10)", "bus"),
           ("BUS_ERR", "Lỗi bus đầu tiên và địa chỉ được giữ cho firmware (SR-11)", "sys"),
           ("WDT", "Reset boot bị treo. LOCK sống qua reset", "per"),
           ("Mailbox Ascon-AEAD128", "Dữ liệu qua mailbox được mã hóa và xác thực (SR-16)", "sha"),
           ("Dịch vụ Ascon chịu lưu lượng xấu", "Kiểm LEN trước khi đọc burst, burst sai bị nhả (SR-17)", "sec"),
           ("Không có JTAG", "Không có cổng debug, nên cũng không có lỗ debug (L8)", "neutral"),
           ("Giới hạn đã biết", "Chỉ HMAC, chưa chữ ký bất đối xứng (L4). Flash giả (L14)", "neutral")]
    lids = []
    for i, (n, d, k) in enumerate(lay):
        col, row = i % 4, i // 4
        lids.append(p.block(n, d, 60 + col * 385, 400 + row * 140, 340, 90, k))
    p.wire(ids[3], lids[0], "Mọi lỗi", "bad", pts=[(790, 372), (230, 372)], exit=("0.5", "1"), entry=("0.5", "0"), dashed=True)
    p.text("Mọi lần boot hỏng đều đi qua cùng hàm fail(): kick WDT, ghi lý do, đặt LOCK, chờ ZERO_DONE, ghi log, hiện mã ra LED (BOOT_STATUS).", 60, 800, 1200, 30, 11)
    return p


def mailbox_flow():
    p = Page("13 Mailbox Protocol and Burst", 1560, 1060)
    p.text("Giao thức mailbox cho Ascon-AEAD128 (docs/spec/Mailbox_Ascon_Protocol.md, rtl/periph/Mailbox.v)", 40, 8, 1200, 28, 16, True)
    p.group("Lõi Main (fw/hal/mbox_proto.c, mbp_call)", 20, 50, 480, 760, "core")
    p.group("Mailbox", 560, 50, 440, 760, "mem")
    p.group("Lõi Secure (fw/secure_boot/mbox_service.c)", 1060, 50, 480, 760, "sec")
    a1 = p.step("Ghi header vào OUT: 0xC0 | CMD, SEQ, LEN<br>(đường một từ)", 50, 100, 420, 56, "core")
    a2 = p.step("Ghi n từ dữ liệu vào TXBUF (n ≤ 32), rồi ghi n vào BLEN<br>Khung dài hơn thì gửi nhiều burst", 50, 200, 420, 70, "core")
    a3 = p.step("Chờ header trả lời 0xD0 | CMD (IN_FULL)", 50, 330, 420, 50, "core")
    a4 = p.step("Đọc BLEN, đọc n từ ở RXBUF, ghi BACK để nhả burst", 50, 430, 420, 56, "core")
    a5 = p.step("Kiểm SEQ và STATUS. LEN > 288: không gửi gì, STATUS 2", 50, 540, 420, 56, "core")
    m1 = p.block("Đường một từ", "OUT, IN, STATUS bit0 IN_FULL, bit1 OUT_FULL. Header đi đường này", 590, 100, 380, 70, "mem")
    m2 = p.block("Đường burst", "TXBUF 0x80 (32 từ), RXBUF 0x100, BLEN 0x10, BACK 0x14. STATUS bit2 BIN_FULL, bit3 BOUT_FULL", 590, 220, 380, 90, "mem")
    m3 = p.block("Quy tắc", "TXBUF và BLEN bị bỏ qua khi BOUT_FULL, nên bên nhận không bị ghi đè lúc đang đọc. n ngoài 1 tới 32 bị bỏ qua", 590, 360, 380, 90, "mem")
    m4 = p.block("Ngắt", "IRQ_EN bit0: từ, bit1: burst. Lõi Secure ngủ WFI giữa các burst", 590, 500, 380, 70, "mem")
    s1 = p.step("Ngắt Mailbox (PLIC nguồn 3) đánh thức lõi khỏi WFI", 1090, 100, 420, 50, "sec")
    s2 = p.decision("Header đúng khung, LEN ≤ 288?", 1130, 190, 340, 90)
    s3 = p.step("Đọc burst (BIN_FULL), nhả bằng BACK", 1090, 330, 420, 50, "sec")
    s4 = p.step("ENCRYPT: nonce = tiền tố phiên || bộ đếm.<br>DECRYPT: kiểm tag, sai thì STATUS 1 và xóa bản rõ", 1090, 430, 420, 66, "sha")
    s5 = p.step("Ghi header trả lời vào OUT rồi dữ liệu bằng burst<br>STATUS 0 OK, 1 sai tag, 2 LEN sai, 3 CMD lạ, 4 hết giờ", 1090, 550, 420, 66, "sec")
    s6 = p.step("Burst lạc (không có header) bị nhả, khung bị bỏ", 1090, 660, 420, 56, "bad")
    p.wire(a1, a2, "", "n")
    p.wire(a2, a3, "", "n")
    p.wire(a3, a4, "", "n")
    p.wire(a4, a5, "", "n")
    p.wire(s1, s2, "", "n")
    p.wire(s2, s3, "Có", "ok")
    p.wire(s3, s4, "", "n")
    p.wire(s4, s5, "", "n")
    p.wire(s2, s6, "Không: STATUS 2", "bad", pts=[(1500, 235), (1500, 688)], exit=("1", "0.5"), entry=("1", "0.5"), dashed=True)
    p.wire(a1, m1, "header", "mem", exit=("1", "0.5"), entry=("0", "0.5"))
    p.wire(a2, m2, "burst", "mem", exit=("1", "0.5"), entry=("0", "0.5"))
    p.wire(m1, s1, "IN_FULL", "irq", exit=("1", "0.25"), entry=("0", "0.5"), dashed=True)
    p.wire(m2, s3, "BIN_FULL", "mem", exit=("1", "0.5"), entry=("0", "0.5"))
    p.wire(s5, m1, "trả lời", "mem", pts=[(1030, 583), (1030, 150)], exit=("0", "0.5"), entry=("1", "0.8"), dashed=True)
    p.text("Mỗi burst tối đa 32 từ (128 byte), một khung dài nhất 73 từ nên đi trong tối đa 3 burst. Khung giao thức không đổi so với đường một từ, burst chỉ chuyển nhiều từ một lần. "
           "Khóa Ascon, nonce và AD 'HRoT-MB1' chỉ nằm bên Secure.", 40, 840, 1480, 70, 12)
    p.text("Đo trên lõi RTL (SoC_App_tb): ENCRYPT 8 byte 9.516 chu kỳ, ENCRYPT 256 byte 64.794 chu kỳ (1,30 ms ở 50 MHz), DECRYPT 288 byte 62.366 chu kỳ.", 40, 920, 1480, 40, 12)
    return p


def firewall_flow():
    p = Page("14 Firewall Decision and Port Owner", 1560, 1000)
    p.text("Quyết định của Firewall và chủ của cổng (rtl/bus/Firewall.v, SoC_Top.v)", 40, 8, 1000, 28, 16, True)
    p.group("Mỗi truy cập của lõi Secure vào cửa sổ 0x2001_0000 hoặc 0x2002_0000", 20, 50, 760, 760, "sec")
    t0 = p.term("Lõi Secure đọc hoặc ghi cửa sổ", 230, 100, 320, 44, "core")
    d1 = p.decision("held = app_rst?<br>(lõi Main còn bị giữ reset)", 180, 200, 420, 100)
    d2 = p.decision("zero_busy?<br>(Boot Guard đang xóa RAM App)", 180, 380, 420, 100)
    ok = p.step("Mở: ram_wen = reg_wen, địa chỉ, dữ liệu, strobe đi thẳng.<br>Đọc trả ram_rdata", 210, 570, 360, 70, "ok")
    no = p.step("Đóng: ram_wen = 0, ghi trả SLVERR (werr), đọc trả SLVERR (rerr)<br>và reg_rdata = 0", 810, 290, 440, 70, "bad")
    p.wire(t0, d1, "", "n")
    p.wire(d1, d2, "Có", "n")
    p.wire(d2, ok, "Không", "ok")
    p.wire(d1, no, "Không (lõi Main đã chạy)", "bad", exit=("1", "0.5"), entry=("0", "0.5"))
    p.wire(d2, no, "Có", "bad", pts=[(790, 430), (790, 340)], exit=("1", "0.5"), entry=("0", "0.8"))
    p.text("Chọn ở cổng thanh ghi của khối đích, không phải trên bus, nên không có giao dịch nào bị cắt giữa chừng khi LOCK hoặc reset xảy ra.", 40, 690, 720, 50, 12)
    p.text("IMEM áp luật tương tự bên trong IMEM.v (werr, rerr). SPI dùng Firewall với zero_busy = 0.", 40, 750, 720, 40, 12)
    p.group("Chủ của cổng thanh ghi RAM App (SoC_Top.v), thứ tự ưu tiên", 820, 450, 700, 360, "bus")
    o1 = p.decision("aram_zero = zero_en & ~reset_system?", 860, 500, 300, 80)
    o2 = p.decision("app_rst?", 1260, 500, 200, 80)
    r1 = p.step("Chủ: Boot Guard<br>ghi 0, địa chỉ do bộ đếm", 860, 640, 300, 56, "sec")
    r2 = p.step("Chủ: Firewall<br>(lõi Secure ghi trước khi nhả)", 1220, 640, 280, 56, "sec")
    r3 = p.step("Chủ: bus Normal (lõi Main chạy)", 1220, 730, 280, 50, "core")
    p.wire(o1, r1, "Có", "sec")
    p.wire(o1, o2, "Không", "n")
    p.wire(o2, r2, "Có", "sec")
    p.wire(o2, r3, "Không", "core", pts=[(1520, 540), (1520, 755)], exit=("1", "0.5"), entry=("1", "0.5"))
    p.text("Cổng SPI: chủ = app_rst ? Secure qua Firewall : bus Normal khe 4.", 860, 730, 340, 50, 11)
    return p


def vp_arch():
    p = Page("20 VP Architecture", 1700, 960)
    p.text("Virtual Platform (SystemC 2.3.x, TLM-2.0 loosely timed), chỉ thế giới Secure (vp/src/)", 40, 8, 1200, 28, 16, True)
    p.group("Initiator", 30, 50, 380, 300, "core")
    fw = p.block("Firmware Secure Boot", "fw/secure_boot/secure_boot.c build với -DHAL_HOST_MODEL, fw/hal chạy trên máy", 60, 100, 320, 90, "core")
    hook = p.block("hal_host_* hooks", "Mỗi lần HAL đọc hoặc ghi thanh ghi thành một giao dịch TLM (main.cpp)", 60, 240, 320, 70, "sys")
    p.wire(fw, hook, "Gọi HAL", "core")
    bus = p.block("VP_Bus", "1 initiator, 8 target, giải mã địa chỉ như SoC_Top. Địa chỉ lạ: DECERR (TLM_ADDRESS_ERROR)", 500, 160, 260, 140, "bus")
    p.wire(hook, bus, "TLM b_transport", "bus", exit=("1", "0.5"), entry=("0", "0.5"))
    p.group("Target (VP_Peripherals.h và các mô hình)", 860, 50, 800, 640, "bus")
    items = [
        ("Boot ROM 0x0000_0000", "Chỉ đọc, 8 KB, chứa mã và khóa HMAC thử", "mem"),
        ("SYSCSR 0x4000_0000", "Có Boot Guard, BOOT_STATUS", "sys"),
        ("UART0 0x4000_1000", "In ra console và giữ log", "per"),
        ("WDT 0x4000_4000", "Đếm, không reset", "per"),
        ("SHA-256 0x5000_0000", "SHA256_VP_Wrapper.h, 66 chu kỳ mỗi block như RTL", "sha"),
        ("IMEM 0x2000_0000", "4 KB, firmware Secure ghi trước khi nhả", "mem"),
        ("RAM App 0x2001_0000", "4 KB, lõi Secure thấy qua Firewall", "mem"),
        ("SPI 0x2002_0000", "SPI_VP, ảnh flash là một mảng byte 4 KB (không còn cửa sổ ROM App)", "per"),
    ]
    yy = 90
    for n, d, k in items:
        t = p.block(n, d, 900, yy, 720, 54, k)
        p.wire(bus, t, "", "bus", exit=("1", "0.5"), entry=("0", "0.5"), width=1)
        yy += 70
    p.group("Chưa mô hình hóa", 30, 720, 1630, 80, "zone")
    p.text("GPIO, PLIC-lite, Mailbox, bus và ngoại vi của thế giới Normal, ngắt, reset do WDT, burst của Mailbox", 50, 750, 1590, 40, 12)
    p.group("Chạy: make vp (sim/run_vp.sh), 2 kịch bản, mỗi kịch bản phải in VP RESULT: PASS", 30, 830, 1630, 110, "sys")
    p.text("Gói đã ký đúng và gói bị sửa 1 bit (--tamper), cùng chạy firmware Secure Boot thật. Gói đúng: kết quả 0x01, lõi Main được nhả. "
           "Gói bị sửa: kết quả 0xEE, Boot Guard khóa lõi Main. Kịch bản C++ với golden hash đã bỏ ngày 02/12.", 50, 870, 1590, 60, 13)
    return p


def fpga_testbed():
    p = Page("21 FPGA Testbed", 1700, 1100)
    p.text("FPGA testbed: một RTL (rtl/), mỗi kit một top bọc", 40, 8, 1100, 28, 16, True)
    p.group("Chung cho mọi kit", 650, 260, 360, 380, "core")
    soc = p.block("SoC_Top", "Tham số BOOT_HEX, RAM_HEX nạp bộ nhớ Secure. 4 chân SPI ra ngoài", 680, 310, 300, 90, "core")
    fl = p.block("SPI_Flash_ROM", "Flash giả trong top bọc, APP_HEX nạp gói App đã ký (fw/build/app_firmware.hex hoặc firmware thử mkhex.py)", 680, 430, 300, 100, "mem")
    uart = p.block("UART0 115200 8N1", "Giả định xung nhịp 50 MHz", 680, 560, 300, 50, "per")
    p.wire(soc, fl, "spi_sck, cs_n, mosi, miso", "n")
    p.group("Intel (Quartus II 13.0sp1)", 30, 50, 580, 560, "sys")
    p.block("DE2 (make de2)", "EP2C35, top DE2_Top, 52 chân từ de2_pins.tcl, constraints.sdc 20 ns", 60, 100, 520, 70, "sys")
    p.block("DE10-Standard, DE10-Nano", "Cyclone V, top DE10_Top, de10_pins.tcl, Data_Memory.v riêng cho block RAM. Không xuất được .sof", 60, 190, 520, 80, "sys")
    p.block("DE2-115, DE0-Nano", "Chỉ đo PPA bằng luồng DE2 đổi mã chip, chưa gán chân, chưa có file nạp", 60, 290, 520, 70, "sys")
    p.block("LED và công tắc", "LED = BOOT_STATUS (LEDR hoặc LED[4:0]), GPIO1 trên LEDG hoặc LED[6:5], LEDG0 hoặc LED[7] sáng khi lõi Main được nhả", 60, 390, 520, 80, "neutral")
    p.block("UART", "DE2: cổng RS-232 qua cáp USB-serial. DE10: UART0 theo file chân", 60, 490, 520, 60, "neutral")
    p.group("Xilinx (Vivado 2025.2)", 1060, 50, 610, 560, "sys")
    p.block("KV260 (make kv260)", "PS cấp pl_clk0 50 MHz, top KV260_Top, Pmod J2 (trang 19), ra .bit", 1090, 100, 550, 70, "sys")
    p.block("Artix-7 100T (make xilinx)", "Xilinx_Top, không có board, dừng sau place and route", 1090, 190, 550, 60, "sys")
    p.block("Basys 3, Arty S7-50, ZedBoard", "Top S7_Top (bọc DE10_Top), MMCM 100 xuống 50 MHz, đã gán chân, ra .bit", 1090, 270, 550, 70, "sys")
    p.block("Đầu ra", "UART0: log boot. LED: BOOT_STATUS 0x01 khi đạt, 0xEE khi gói bị sửa", 1090, 360, 550, 70, "neutral")
    p.text("Chưa thử kit nào trên board. KV260 chỉ có 8 chân Pmod nên 5 LED, mã kết quả 8 bit vẫn in ra UART.", 1090, 450, 550, 50, 12)
    p.group("Nạp và kiểm", 30, 660, 1640, 330, "zone")
    p.block("DE2", "Quartus Programmer, USB-Blaster, file .sof. Nhấn KEY0, đọc UART và LED", 60, 710, 500, 80, "sys")
    p.block("KV260", "make_on_pc.ps1 tạo .bit.bin và .dtbo, install_on_board.sh, xmutil loadapp kv260-hrot", 600, 710, 500, 80, "sys")
    p.block("Kết quả mong đợi", "UART: HRoT secure boot, App tag, App version, App released. Gói bị sửa: Tag mismatch, App locked out, LED 0xEE", 1140, 710, 500, 80, "neutral")
    p.text("Kiểm sau mỗi lần đổi RTL: bộ nhớ DE2 vẫn 233.472 bit và RISCV_Core:master_core có trong báo cáo map. WNS và WHS trên Vivado dương. Công suất trong báo cáo là ước tính, không phải số đo. "
           "Số liệu của 10 kit ở docs/project/PPA_FPGA.md.", 60, 830, 1560, 80, 12)
    return p
