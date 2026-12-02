# fpga/

Cùng một RTL trong `rtl/`, mỗi hãng chỉ khác top bọc chân và constraints. Hai công cụ dùng thư mục `build/` riêng nên chạy song song không đụng nhau.

| Thư mục | Nội dung | Lệnh |
| --- | --- | --- |
| `intel/de2/` | `DE2_Top.v`, `constraints.sdc`, `de2_pins.tcl`, `build.tcl` — Terasic DE2 (Cyclone II EP2C35F672C6), Quartus II 13.0sp1 | `make de2` |
| `intel/de10/` | `DE10_Top.v`, `de10_pins.tcl`, `constraints.sdc`, `build.tcl`, `Data_Memory.v` (bản RAM cho Quartus dựng được block RAM trên Cyclone V) — DE10-Standard (5CSXFC6D6F31C6), DE10-Nano (5CSEBA6U23I7), Quartus II 13.0sp1. Đã gán chân, Quartus 13.0sp1 không xuất `.sof` cho hai chip này, chưa thử trên board | trong thư mục đó: `quartus_sh -t build.tcl <standard\|nano> [boot_hex] [ram_hex] [app_hex]` |
| `xilinx/artix7/` | `Xilinx_Top.v`, `constraints.xdc`, `build.tcl` — Artix-7 xc7a35t chạy thử luồng Vivado (không có board), Vivado 2025.2 | `make xilinx PART=<part>` |
| `xilinx/kv260/` | `KV260_Top.v`, `kv260_bd.tcl`, `kv260.xdc`, `build_kv260.tcl`, `firmware/` — Kria KV260 (xck26-sfvc784-2LV-c), clock từ PS, chân PMOD theo XDC của AMD, ra `kv260.bit`. Xem `xilinx/kv260/README.md` | `make kv260` |
| `xilinx/digilent/` | `S7_Top.v`, `build.tcl`, `basys3.xdc`, `arty_s7_50.xdc`, `zedboard.xdc` — Basys 3, Arty S7-50, ZedBoard, Vivado 2025.2, MMCM 100 → 50 MHz, ra `.bit` (chưa thử trên board). UART0: cổng USB-UART của board, riêng ZedBoard dùng Pmod JA1 (TX), JA2 (RX) | trong thư mục đó: `vivado -mode batch -source build.tcl -tclargs <board> <boot.hex> <zero.hex> <app.hex>` |
| `reports/` | Báo cáo đã lưu: `de2_*.txt`, `de10std_*.txt`, `de10nano_*.txt` (fit, timing, power), `artix7_*.rpt`, `kv260_*.rpt`, `basys3_*.rpt`, `arty_s7_50_*.rpt`, `zedboard_*.rpt` (utilization, timing, power) | chép tay từ `<hãng>/<kit>/build/` |

Mặc định `make de2`, `make xilinx`, `make kv260` nạp firmware thử từ `dv/sw/mkhex.py` (UART 115200 baud @ 50 MHz), còn `build.tcl` của DE10 mặc định lấy firmware thật trong `fw/build/`. Muốn nạp firmware thật cho DE2 (`APP_HEX` là gói App đã ký `fw/build/app_firmware.hex`):
`make de2 BOOT_HEX=fw/build/firmware_imem.hex RAM_HEX=fw/build/firmware_dmem.hex APP_HEX=...`.

Trên DE2, `LEDR[7:0]` là `SYSCSR.BOOT_STATUS`, GPIO1 của thế giới App là `LEDG[8:1]` và `SW[13:8]`, `LEDG0` sáng khi App được nhả. UART1 chưa có chân (DE2 chỉ có một cổng RS-232). Trên Artix-7 (không có board), công tắc nối vào đầu vào GPIO1, UART1 và đầu ra GPIO1 không nối chân. Trên DE10, `LED[4:0]` là 5 bit thấp của `BOOT_STATUS`, `LED[6:5]` là 2 bit thấp của GPIO1, `LED[7]` sáng khi App được nhả, công tắc nối vào đầu vào GPIO1, UART1 không có chân. Trên KV260 chỉ có 8 chân Pmod, nên UART0 và 5 LED dùng chân đó, GPIO1 và UART1 không nối.

Số đo mới nhất (02/12/2026, N-49, commit `e995287`, sau Firewall, SPI, bộ đệm mailbox, bỏ cửa sổ ROM App và đưa flash ra ngoài `SoC_Top`): DE2 13.508 LE, Fmax 53,64 MHz. DE10-Standard 6.186 ALM, 61,10 MHz. DE10-Nano 6.180 ALM, 55,79 MHz. Artix-7 100T WNS +2,514 ns, KV260 +4,935 ns, Basys 3, Arty S7-50, ZedBoard +1,097, +2,273, +2,580 ns. DE2-115 53,66 MHz, DE0-Nano 56,58 MHz (chỉ PPA), DE1 không vừa. Tất cả đạt timing 50 MHz, chưa thử trên board. Mỗi top FPGA có thêm một `SPI_Flash_ROM` làm flash giả, chưa nối flash thật. Bảng đầy đủ, kèm công suất ước tính, ở `docs/project/PPA_FPGA.md`. DE2-115 và DE0-Nano chỉ đo PPA bằng luồng DE2 đổi mã chip, DE1 không vừa. Bảng đầy đủ, kèm công suất ước tính, ở `docs/project/PPA_FPGA.md`, lịch sử các lần đo ở `docs/project/FPGA_Results.md`. Sơ đồ testbed: `docs/diagrams/png/21_fpga_testbed.png`.

`de2_pins.tcl` đã được đối chiếu ngày 25/10/2026 (N-18): 52/52 chân khớp bảng chân trong DE2 User Manual v1.3. Terasic đã có bản manual 1.6, nên xem lại bảng chân trong bản đó trước khi nạp board.

Mỗi hãng một thư mục, bên trong mỗi kit một thư mục con. Thêm kit mới: tạo `<hãng>/<kit>/` với top bọc chân, file ràng buộc và `build.tcl` (lấy `$root` là `../../..`), rồi thêm một target vào `Makefile`.
