from dlib import Page


def pmod_j2():
    p = Page("19 KV260 Pmod J2", 900, 620)
    p.text("KV260 Pmod J2 (HDR 2x6, 3.3 V): connector pin, net, FPGA pin, SoC port", 40, 8, 820, 28, 16, True)
    p.text("J2 pin numbers: AMD carrier card schematic XTP682 (rev 1.0 and 2.0, sheet 17). FPGA pins: AMD XDC (Kria-PYNQ). Not measured on a board yet, "
           "use fpga/xilinx/kv260/pintest to check", 40, 38, 820, 40, 12)
    rows = [
        (1, "HDA11 / H12", "uart_tx", 2, "HDA15 / B10", "led[1]", "bus"),
        (3, "HDA12 / E10", "uart_rx", 4, "HDA16_CC / E12", "led[2]", "bus"),
        (5, "HDA13 / D10", "led_app", 6, "HDA17 / D11", "led[3]", "bus"),
        (7, "HDA14 / C11", "led[0]", 8, "HDA18 / B11", "led[4]", "bus"),
        (9, "GND", "", 10, "GND", "", "neutral"),
        (11, "PMOD_3V3", "", 12, "PMOD_3V3", "", "sys"),
    ]
    p.text("PORT", 40, 92, 130, 20, 11, True, align="center")
    p.text("NET / FPGA PIN", 180, 92, 190, 20, 11, True, align="center")
    p.text("NET / FPGA PIN", 530, 92, 190, 20, 11, True, align="center")
    p.text("PORT", 730, 92, 130, 20, 11, True, align="center")
    y = 118
    for a, an, ap, b, bn, bp, kind in rows:
        p.block(ap, "", 40, y, 130, 44, kind)
        p.block(an, "", 180, y, 190, 44, kind)
        p.block(str(a), "", 390, y, 50, 44, "sys")
        p.block(str(b), "", 440, y, 50, 44, "sys")
        p.block(bn, "", 530, y, 190, 44, kind)
        p.block(bp, "", 730, y, 130, 44, kind)
        y += 62
    p.text("Odd pins (J2.1, 3, 5...)", 180, y, 190, 20, 11, color="#555555", align="center")
    p.text("Even pins (J2.2, 4, 6...)", 530, y, 190, 20, 11, color="#555555", align="center")
    return p
