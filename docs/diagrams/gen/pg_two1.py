"""Pages of the two-world architecture: overview, memory map, Secure bus, Firewall, SPI and flash, App world.

Facts come from rtl/top/SoC_Top.v, rtl/bus/Firewall.v, rtl/periph/SPI.v and docs/spec/SoC_Memory_Map.md.
"""
from dlib import Page


def overview():
    p = Page("01 System Overview", 1700, 1000)
    p.text("HRoT SoC: hai vùng Secure và Normal (rtl/top/SoC_Top.v)", 40, 6, 1000, 30, 18, True)
    p.group("Secure World", 20, 50, 700, 850, "sec")
    p.group("Normal World", 1000, 50, 680, 850, "core")
    p.group("", 750, 440, 230, 190, "mem")
    p.text("Ngoài SoC_Top", 760, 446, 120, 20, 12, True)

    score = p.block("Secure Core", "RV32I, trap, WFI (Page 04)", 50, 100, 230, 60, "core")
    srom = p.block("Secure ROM 8 KB", "Mã boot, khóa HMAC thử, Port A lấy lệnh", 50, 200, 230, 56, "mem")
    sram = p.block("Secure RAM 8 KB", "0x1000_0000", 50, 290, 230, 56, "mem")
    sha = p.block("SHA-256", "0x5000_0000, dùng cho HMAC của gói", 50, 380, 230, 56, "sha")
    sysc = p.block("SYSCSR + Boot Guard", "App reset, LOCK, BOOT_STATUS (Page 07)", 50, 580, 230, 70, "sys")
    apb = p.block("APB: UART0, WDT, PLIC-lite", "Cầu AXI sang APB (Page 08)", 50, 480, 230, 60, "per")
    sbus = p.block("Secure Bus<br>AXI4-Lite", "1 master, 9 slave (Page 03)", 370, 140, 110, 640, "bus")

    fw = p.block("Firewall", "Mở khi lõi Main còn reset (Page 05)", 770, 200, 210, 70, "sec")
    spi = p.block("SPI", "Thanh ghi 0x2002_0000 và 0x4000_4000 (Page 06)", 770, 330, 210, 70, "per")
    flash = p.block("SPI_Flash_ROM", "Flash giả: ROM 4 KB sau mô hình SPI, chứa gói đã ký", 765, 510, 200, 70, "mem")
    mb = p.block("Mailbox", "Một từ và burst 32 từ, hai phía (Page 13)", 770, 640, 210, 70, "mem")

    imem = p.block("IMEM 4 KB", "Lõi Main chỉ lấy lệnh, đọc trước", 1030, 100, 190, 70, "mem")
    aram = p.block("RAM App 4 KB", "0x1000_0000, Boot Guard xóa", 1030, 230, 190, 70, "mem")
    nbus = p.block("Normal Bus<br>AXI4-Lite", "Của lõi Main (Page 09)", 1280, 230, 100, 560, "bus")
    mcore = p.block("Main Core", "RV32I, chạy ứng dụng (Page 04)", 1430, 100, 220, 60, "core")
    aper = p.block("UART1, GPIO1, TIMER1", "Cầu APB của thế giới Normal", 1430, 330, 220, 60, "per")

    p.wire(score, sbus, "Load / Store", "core", exit=("1", "0.5"), entry=("0", "0.05"))
    for blk, cy in ((srom, 228), (sram, 318), (sha, 408), (apb, 510), (sysc, 615)):
        p.wire(sbus, blk, "", "bus", exit=("0", (cy - 140) / 640.0), entry=("1", "0.5"), width=1)
    p.wire(sbus, fw, "IMEM, RAM App, SPI", "sec", exit=("1", "0.1"), entry=("0", "0.5"))
    p.wire(fw, imem, "Ghi lệnh đã kiểm", "sec", exit=("1", "0.3"), entry=("0", "0.5"))
    p.wire(fw, aram, "Ghi dữ liệu", "sec", exit=("1", "0.7"), entry=("0", "0.5"))
    p.wire(fw, spi, "Đọc flash", "sec", exit=("0.5", "1"), entry=("0.5", "0"))
    p.wire(spi, flash, "", "n", exit=("0.5", "1"), entry=("0.5", "0"))
    p.text("4 chân: spi_sck, spi_cs_n, spi_mosi (ra), spi_miso (vào)", 760, 590, 210, 40, 11, align="center")
    p.wire(sbus, mb, "", "bus", exit=("1", "0.8"), entry=("0", "0.5"))
    p.wire(mb, nbus, "Từ và burst", "mem", exit=("1", "0.5"), entry=("0", "0.9"), dashed=True)
    p.wire(spi, nbus, "Khi lõi Main đã chạy", "bus", exit=("1", "0.5"), entry=("0", "0.3"), dashed=True)
    p.wire(imem, mcore, "Lấy lệnh", "core", exit=("1", "0.5"), entry=("0", "0.5"))
    p.wire(mcore, nbus, "Load / Store", "core", exit=("0.5", "1"), entry=("0.75", "0"))
    p.wire(aram, nbus, "", "bus", exit=("1", "0.5"), entry=("0", "0.04"), width=1)
    p.wire(nbus, aper, "", "bus", exit=("1", "0.18"), entry=("0", "0.5"), width=1)
    p.wire(sysc, mcore, "App reset: giữ, thả sau khi kiểm đạt", "sys",
           pts=[(26, 615), (26, 84), (1540, 84)], exit=("0", "0.5"), entry=("0.5", "0"))
    p.wire(sysc, aram, "Xóa RAM App khi LOCK", "sys", pts=[(165, 860), (1125, 860)], exit=("0.5", "1"), entry=("0.5", "1"))
    p.wire(apb, score, "irq_ext (PLIC-lite)", "irq", pts=[(40, 510), (40, 130)], exit=("0", "0.5"), entry=("0", "0.5"))
    p.text("Khởi động: lõi Secure đọc header gói qua SPI, đọc đúng độ dài gói, kiểm HMAC-SHA256 và phiên bản, ghi bản đã kiểm vào IMEM và RAM App qua Firewall, rồi thả lõi Main. "
           "Kiểm sai thì Boot Guard giữ lõi Main reset và xóa RAM App. Firewall chỉ mở khi lõi Main còn reset và Boot Guard không đang xóa.", 40, 915, 1600, 40, 12)
    p.text("Đỏ: đường qua Firewall. Vàng: reset. Xanh dương: bus. Nét đứt: Mailbox, SPI phía Normal. Flash nằm ngoài SoC_Top và nối bằng 4 chân SPI, hiện là mô hình SPI_Flash_ROM.", 40, 958, 1600, 24, 12)
    return p


def memory_map():
    p = Page("02 Memory Map", 1500, 940)
    p.text("Memory Map (docs/spec/SoC_Memory_Map.md)", 30, 10, 700, 28, 16, True)
    p.group("Secure World: Secure bus (AXI4-Lite, 1 master)", 20, 50, 560, 860, "zone")
    rows = [("0x0000_0000", "Boot ROM 8 KB", "Port A lấy lệnh, port B cho lw. Ghi: SLVERR. Từ 0x2000: DECERR", "mem", 80),
            ("0x1000_0000", "Master RAM 8 KB", ".data, .bss, stack. Từ 0x1000_2000: DECERR", "mem", 80),
            ("0x2000_0000", "IMEM 4 KB", "Secure ghi khi App còn reset. Đã nhả: SLVERR, đọc 0", "mem", 80),
            ("0x2001_0000", "Firewall: RAM App 4 KB", "Secure đọc, ghi khi App còn reset. Đã nhả hoặc đang xóa: SLVERR", "sec", 80),
            ("0x2002_0000", "Firewall: SPI 4 KB", "Thanh ghi SPI, cùng luật với Firewall RAM App", "sec", 80),
            ("0x4000_0000", "AXI to APB Bridge 64 KB", "7 khe APB 4 KB (cột giữa)", "bus", 80),
            ("0x5000_0000", "SHA-256 64 KB", "Thanh ghi 0x00-0x6C. Từ 0x100: đọc 0, ghi bỏ qua", "sha", 80),
            ("0x6000_0000", "(bỏ ngày 02/12)", "Cửa sổ ROM App đã bỏ: đọc và ghi đều DECERR. Flash chỉ đọc qua SPI", "neutral", 80),
            ("Còn lại", "Default slave", "DECERR, bus không bao giờ treo", "neutral", 70)]
    y = 90
    ids = {}
    for a, n, d, k, h in rows:
        p.text(a, 35, y + h / 2 - 22, 120, 24, 12, True)
        ids[n] = p.block(n, d, 160, y, 400, h - 14, k)
        y += h + 10
    p.group("Khe APB trong cửa sổ cầu (0x4000_0000)", 640, 50, 380, 860, "bus")
    apb = [("+0x0000", "SYSCSR", "sys"), ("+0x1000", "UART0", "per"), ("+0x2000", "Trống (GPIO0 đã bỏ): SLVERR", "neutral"),
           ("+0x3000", "Trống (TIMER0 đã bỏ): SLVERR", "neutral"), ("+0x4000", "WDT", "per"), ("+0x5000", "PLIC-lite", "per"),
           ("+0x6000", "Mailbox (Secure)", "per"), ("+0x7000 trở đi", "Ngoài slave cuối: SLVERR", "neutral")]
    ay = 100
    first = None
    for a, n, k in apb:
        b = p.block(n, a, 700, ay, 280, 52, k)
        first = first or b
        ay += 90
    p.wire(ids["AXI to APB Bridge 64 KB"], first, "Khe APB", "bus", pts=[(610, 568), (610, 126)], exit=("1", "0.5"), entry=("0", "0.5"))
    p.group("Normal World: bus của lõi Main (AXI4-Lite, riêng)", 1080, 50, 400, 860, "app")
    app = [("0x1000_0000", "RAM App 4 KB", "mem"), ("0x4000_0000", "UART1", "per"), ("0x4000_1000", "GPIO1", "per"),
           ("0x4000_2000", "TIMER1", "per"), ("0x4000_3000", "Mailbox (phía Normal)", "per"), ("0x4000_4000", "SPI (khi lõi Main đã chạy)", "per"),
           ("0x4000_5000 trở đi", "Ngoài slave cuối: SLVERR", "neutral"), ("Địa chỉ khác", "DECERR, lõi Main trap", "neutral")]
    ay = 100
    for a, n, k in app:
        p.text(a, 1095, ay + 10, 120, 24, 11, True)
        p.block(n, "", 1225, ay, 235, 44, k)
        ay += 70
    p.text("Lõi Main lấy lệnh từ IMEM qua cổng lệnh riêng. Lõi Main không có đường nào sang bus Secure, không có alias RAM.", 1095, ay + 10, 360, 70, 11)
    return p


def bus_fabric():
    p = Page("03 Secure Bus Fabric", 1500, 860)
    p.group("Secure Bus Fabric (rtl/top/SoC_Top.v, rtl/bus)", 20, 20, 1460, 820, "bus")
    cpu = p.block("Master Core", "Cổng dữ liệu (lw / sw)", 60, 150, 170, 56, "core")
    axi = p.block("AXI4-Lite Master", "FSM: IDLE, WRITE_ADDR_DATA, WRITE_RESP, READ_ADDR, READ_DATA", 310, 150, 260, 70, "bus")
    dec = p.block("Address Decoder", "8 KB: RAM, Boot ROM. 4 KB: IMEM, Firewall. 64 KB: APB, SHA. Còn lại: DECERR", 650, 150, 270, 70, "bus")
    sl = [("S0 Master RAM", "0x1000_0000, 8 KB", "mem"), ("S1 AXI to APB Bridge", "0x4000_0000, 64 KB", "bus"),
          ("S2 SHA-256", "0x5000_0000, 64 KB", "sha"), ("S3 (không dùng)", "0x6000_0000 đã bỏ: DECERR", "neutral"),
          ("S4 Boot ROM Port B", "0x0000_0000, chỉ đọc", "mem"), ("S5 IMEM", "0x2000_0000, 4 KB, tự chặn khi App chạy", "mem"),
          ("S6 Firewall: RAM App", "0x2001_0000, 4 KB", "sec"), ("S7 Firewall: SPI", "0x2002_0000, 4 KB", "sec"),
          ("S8 Default Slave", "DECERR", "neutral")]
    ids = []
    for i, (n, d, k) in enumerate(sl):
        ids.append(p.block(n, d, 1240, 50 + i * 68, 210, 52, k))
    for i in ids:
        p.wire(dec, i, "", "bus", exit=("1", "0.5"), entry=("0", "0.5"), width=1)
    p.wire(cpu, axi, "Request", "core")
    p.wire(axi, dec, "AXI4-Lite", "bus")
    ber = p.block("Bus Error Capture", "Phản hồi SLVERR hoặc DECERR", 310, 330, 260, 56, "sec")
    p.wire(axi, ber, "Response Code", "sec", exit=("0.5", "1"), entry=("0.5", "0"))
    sy = p.block("SYSCSR BUS_ERR, BUS_ERR_ADDR", "Lỗi đầu tiên, W1C", 100, 450, 220, 56, "sys")
    de = p.block("Master Core data_err", "Trap mcause 5 (load) / 7 (store)", 380, 450, 230, 56, "core")
    p.wire(ber, sy, "Capture", "sys", exit=("0.2", "1"), entry=("0.5", "0"))
    p.wire(ber, de, "Chỉ khi CPU truy cập", "core", exit=("0.8", "1"), entry=("0.5", "0"))
    p.text("Phản hồi (RDATA, BRESP, RRESP) về lại qua cùng bộ giải mã. Chỉ có một master là lõi Master, không còn arbiter hay DMA.", 650, 270, 300, 70, 11)
    dec2 = p.block("APB Decoder", "7 khe 4 KB, PSLVERR cho khe trống", 590, 560, 300, 56, "bus")
    p.wire(ids[1], dec2, "APB", "bus", pts=[(1465, 119), (1465, 588)], exit=("1", "0.5"), entry=("1", "0.5"))
    names = [("SYSCSR", "+0x0000"), ("UART0", "+0x1000"), ("(trống)", "+0x2000"), ("(trống)", "+0x3000"),
             ("WDT", "+0x4000"), ("PLIC-lite", "+0x5000"), ("Mailbox", "+0x6000")]
    for i, (n, a) in enumerate(names):
        k = "neutral" if n == "(trống)" else ("sys" if n == "SYSCSR" else "per")
        b = p.block(n, a, 70 + i * 195, 700, 160, 56, k)
        p.wire(dec2, b, "", "bus", pts=[(740, 650), (150 + i * 195, 650)], exit=("0.5", "1"), entry=("0.5", "0"))
    return p


def firewall():
    p = Page("05 Firewall", 1560, 820)
    p.group("Firewall: lõi Secure vào RAM App và SPI (rtl/bus/Firewall.v, SoC_Top.v)", 20, 20, 1520, 780, "sec")
    s6 = p.block("S6 cửa sổ 0x2001_0000", "AXI4_Lite_Slave_Template, cổng thanh ghi", 50, 100, 250, 70, "bus")
    s7 = p.block("S7 cửa sổ 0x2002_0000", "AXI4_Lite_Slave_Template, cổng thanh ghi", 50, 360, 250, 70, "bus")
    fw6 = p.block("Firewall (RAM App)", "open = held & ~zero_busy. ram_wen = wen & open", 450, 100, 290, 70, "sec")
    fw7 = p.block("Firewall (SPI)", "Cùng luật, zero_busy = 0", 450, 360, 290, 70, "sec")
    cond = p.block("Điều kiện mở", "held = app_rst: lõi Main đang bị giữ reset (SYSCSR). zero_busy: Boot Guard đang xóa RAM App", 450, 230, 290, 90, "sys")
    mux1 = p.block("Chủ cổng RAM App (SoC_Top)", "1 xóa của Boot Guard, 2 Firewall khi app_rst, 3 bus Normal", 880, 100, 270, 80, "bus")
    mux2 = p.block("Chủ cổng SPI (SoC_Top)", "app_rst ? Secure qua Firewall : bus Normal khe 4", 880, 360, 270, 80, "bus")
    ram = p.block("RAM App 4 KB", "Cổng thanh ghi", 1270, 100, 230, 70, "mem")
    spi = p.block("SPI", "Thanh ghi (Page 06)", 1270, 360, 230, 70, "per")
    p.wire(s6, fw6, "cổng thanh ghi", "bus")
    p.wire(s7, fw7, "cổng thanh ghi", "bus")
    p.wire(fw6, mux1, "ram_*", "sec")
    p.wire(fw7, mux2, "ram_*", "sec")
    p.wire(mux1, ram, "", "mem")
    p.wire(mux2, spi, "", "bus")
    p.wire(ram, fw6, "ram_rdata (chỉ khi open)", "mem", pts=[(1385, 60), (595, 60)], exit=("0.5", "0"), entry=("0.5", "0"), dashed=True)
    p.wire(cond, fw6, "held, zero_busy", "sys", exit=("0.5", "0"), entry=("0.5", "1"))
    p.wire(cond, fw7, "held", "sys", exit=("0.5", "1"), entry=("0.5", "0"))
    p.group("Quyết định", 50, 480, 1450, 290, "zone")
    p.text("<b>held = 0</b> (lõi Main đang chạy): werr = wen, rerr = 1. Ghi bị chặn (ram_wen = 0), mọi truy cập trả SLVERR, đọc ra 0.<br><br>"
           "<b>held = 1, zero_busy = 0</b>: mở. Địa chỉ, dữ liệu, byte strobe đi thẳng sang cổng RAM App hoặc SPI, dữ liệu đọc về nguyên vẹn.<br><br>"
           "<b>held = 1, zero_busy = 1</b>: đóng. Boot Guard đang xóa RAM App, Secure không chen vào được.", 80, 520, 1390, 130, 13)
    p.text("Chọn chủ ở cổng thanh ghi của khối đích, không mux bus nên LOCK hay reset cắt ngang cũng không kẹt giao dịch. "
           "Lõi Main không đi qua Firewall: nó chỉ dùng bus Normal và Mailbox. IMEM tự áp cùng luật (werr, rerr) bên trong IMEM.v.", 80, 680, 1390, 60, 12)
    return p


def spi_flash():
    p = Page("06 SPI and Flash", 1560, 820)
    p.group("SPI controller (rtl/periph/SPI.v) và flash (rtl/mem/SPI_Flash_ROM.v)", 20, 20, 1520, 780, "bus")
    own1 = p.block("Lõi Secure", "0x2002_0000 qua Firewall, khi lõi Main còn reset", 50, 110, 260, 70, "core")
    own2 = p.block("Lõi Main", "0x4000_4000, bus Normal khe 4, sau khi được nhả", 50, 260, 260, 70, "core")
    regs = p.block("Thanh ghi", "CTRL 0x00 (bit0 CS), TXDATA 0x04, TXWORD 0x08, RXDATA 0x0C, STATUS 0x10 (bit0 BUSY), CLKDIV 0x14 (reset 5)", 400, 160, 330, 120, "per")
    eng = p.block("Bộ dịch", "Mode 0, MSB trước. 1 byte (TXDATA) hoặc 4 byte (TXWORD, byte 0 ở bit 7:0). Nửa chu kỳ SCK = CLKDIV + 1 chu kỳ clk", 400, 360, 330, 120, "per")
    pins = p.block("4 chân SPI của SoC_Top", "spi_sck, spi_cs_n, spi_mosi (ra), spi_miso (vào)", 830, 260, 260, 100, "neutral")
    flash = p.block("SPI_Flash_ROM (ngoài SoC_Top)", "SPI_Flash_Model + ROM 4 KB chứa gói đã ký. Chỉ lệnh 0x03, địa chỉ 24 bit, byte ra liên tục, địa chỉ tự tăng. /CS cao thì reset", 1190, 240, 310, 140, "mem")
    p.wire(own1, regs, "Đọc, ghi thanh ghi", "core", exit=("1", "0.5"), entry=("0", "0.25"))
    p.wire(own2, regs, "", "core", exit=("1", "0.5"), entry=("0", "0.75"))
    p.wire(regs, eng, "Lệnh dịch", "bus")
    p.wire(eng, pins, "SCK, /CS, MOSI", "n", exit=("1", "0.5"), entry=("0", "0.75"))
    p.wire(pins, flash, "", "n", exit=("1", "0.5"), entry=("0", "0.5"))
    p.wire(flash, pins, "MISO", "n", pts=[(1345, 430), (960, 430)], exit=("0.5", "1"), entry=("0.5", "1"), dashed=True)
    fwb = p.block("fw/hal/spi.c: spi_flash_read", "CS thấp, lệnh 0x03, 3 byte địa chỉ, rồi TXWORD từng từ và đọc RXDATA, CS cao. Có giới hạn chờ BUSY", 400, 560, 330, 90, "core")
    p.wire(fwb, regs, "", "core", pts=[(375, 605), (375, 220)], exit=("0", "0.5"), entry=("0", "0.5"), dashed=True)
    p.text("Giới hạn CLKDIV từ 5 trở lên: mô hình flash trên chip trả lời chậm 3 chu kỳ clk sau mỗi cạnh SCK và MISO qua hai tầng đồng bộ, nên nửa chu kỳ SCK phải từ 6 chu kỳ clk (SCK khoảng 4 MHz ở 50 MHz). "
           "Flash thật chịu được nhanh hơn. Đọc 4 KB mất khoảng 10 ms. Hiện flash là mô hình, chưa nối flash thật trên board.", 830, 470, 660, 110, 12)
    p.text("Datasheet W25Q32FV Rev J mục 8.2.6: DI lấy mẫu ở cạnh lên của CLK, DO đổi ở cạnh xuống, mode 0 và 3.", 830, 600, 660, 40, 11)
    return p


def app_world():
    p = Page("09 App World", 1560, 780)
    p.group("Normal World của lõi Main (bus AXI4-Lite riêng, không có đường sang bus Secure)", 20, 20, 1520, 740, "app")
    imem = p.block("IMEM 4 KB", "Cổng lệnh riêng, đọc trước lệnh kế. Chỉ lấy lệnh, Secure ghi qua Firewall khi lõi Main còn reset", 60, 100, 250, 90, "mem")
    core = p.block("Main Core", "RISCV_Core, cùng RTL với lõi Secure. Reset bởi app_rst", 60, 300, 250, 90, "core")
    dec = p.block("Normal Bus", "AXI4-Lite, 1 master. Địa chỉ lạ: DECERR, khe trống: SLVERR, cả hai làm lõi trap", 420, 300, 250, 100, "bus")
    ram = p.block("RAM App 4 KB", "0x1000_0000. Secure ghi trước khi nhả (Firewall), Boot Guard xóa", 420, 560, 250, 90, "mem")
    u1 = p.block("UART1 (+0x0000)", "Cùng bố cục UART0", 800, 90, 220, 52, "per")
    g1 = p.block("GPIO1 (+0x1000)", "8 vào, 8 ra", 800, 165, 220, 52, "per")
    t1 = p.block("TIMER1 (+0x2000)", "Cùng bố cục TIMER0", 800, 240, 220, 52, "per")
    m1 = p.block("Mailbox (+0x3000)", "Phía Normal, một từ và burst", 800, 315, 220, 52, "per")
    s1 = p.block("SPI (+0x4000)", "Dùng khi lõi Main đã chạy", 800, 390, 220, 52, "per")
    orr = p.block("irq_ext = OR", "UART1, GPIO1, Mailbox", 1160, 200, 200, 70, "bus")
    sysc = p.block("SYSCSR (Secure)", "app_rst (giữ) và xóa RAM App", 60, 560, 250, 70, "sys")
    smb = p.block("Mailbox, phía Secure", "Khe APB 6 của bus Secure", 800, 560, 220, 52, "per")
    p.wire(imem, core, "Lấy lệnh", "core", pts=[(235, 245)], exit=("0.75", "1"), entry=("0.75", "0"))
    p.wire(core, dec, "Load / Store", "core")
    for b in (u1, g1, t1, m1, s1):
        p.wire(dec, b, "", "bus", exit=("1", "0.5"), entry=("0", "0.5"), width=1)
    p.wire(dec, ram, "0x1000_0000", "mem", exit=("0.5", "1"), entry=("0.5", "0"))
    p.wire(u1, orr, "", "irq", exit=("1", "0.5"), entry=("0", "0.2"))
    p.wire(g1, orr, "", "irq", exit=("1", "0.5"), entry=("0", "0.5"))
    p.wire(m1, orr, "irq_a", "irq", pts=[(1070, 341), (1070, 255)], exit=("1", "0.5"), entry=("0", "0.8"))
    p.wire(orr, core, "irq_ext", "irq", pts=[(1260, 60), (40, 60), (40, 345)], exit=("0.5", "0"), entry=("0", "0.5"))
    p.wire(t1, core, "irq_timer", "irq", pts=[(1090, 266), (1090, 80), (30, 80), (30, 370)], exit=("1", "0.5"), entry=("0", "0.8"))
    p.wire(sysc, core, "app_rst (giữ)", "sys", exit=("0.5", "0"), entry=("0.5", "1"))
    p.wire(sysc, ram, "Xóa RAM", "sys", exit=("1", "0.5"), entry=("0", "0.5"))
    p.wire(smb, m1, "Từ và burst hai chiều", "mem", exit=("0.5", "0"), entry=("0.5", "1"))
    p.text("Ngoại vi của thế giới Normal và bus được reset bởi app_rst, Mailbox bởi sys_rst. Sau khi lõi Main được nhả, lõi Secure không còn vào được IMEM, RAM App và SPI (Firewall trả SLVERR).",
           700, 660, 800, 70, 11)
    return p
