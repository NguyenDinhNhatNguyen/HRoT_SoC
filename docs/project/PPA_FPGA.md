# Báo cáo PPA FPGA (N-30)

> Đo ngày 07/11/2026 (Nguyên) trên cùng một RTL, `VERIFY_GATE = 1`, firmware thử của `dv/sw/mkhex.py`, clock 50 MHz. Lịch sử các lần đo và đường găng ở `FPGA_Results.md`. Báo cáo gốc ở `fpga/reports/`.

## Tóm tắt

| | DE2 (Cyclone II) | Artix-7 (kit thử) | Kria KV260 | DE10-Standard (Cyclone V) | DE10-Nano (Cyclone V) |
| --- | --- | --- | --- | --- | --- |
| Thiết bị | `EP2C35F672C6` | `xc7a35tcpg236-1` | `xck26-sfvc784-2LV-c` | `5CSXFC6D6F31C6` | `5CSEBA6U23I7` |
| Công cụ | Quartus II 13.0sp1 | Vivado 2025.2 | Vivado 2025.2 | Quartus II 13.0sp1 | Quartus II 13.0sp1 |
| Clock | 50 MHz | 50 MHz | 50,000 MHz (PL0 từ IOPLL của PS) | 50 MHz | 50 MHz |
| Tốc độ | Fmax 54,07 MHz, slack setup +1,505 ns (tính từ Fmax) | WNS +3,228 ns, Fmax ước tính 59,6 MHz | WNS +5,517 ns, Fmax ước tính 69,0 MHz | Fmax 62,74 MHz, slack setup +2,531 ns | Fmax 58,76 MHz, slack setup +1,838 ns |
| Hold | +0,391 ns (đo 27/10) | WHS +0,018 ns | WHS +0,011 ns | +0,216 ns | +0,265 ns |
| Logic | 10.982 LE (33%) | 6.137 LUT (29,50%) | 6.045 LUT (5,16%) | 4.643 ALM (11%) | 4.674 ALM (11%) |
| Thanh ghi | 4.925 (15%) | 4.401 FF (10,58%) | 4.365 FF (1,86%) | 5.148 | 5.190 |
| Bộ nhớ | 135.168 bit M4K (28%) | 2,5 tile BRAM (5%) | 2,5 tile BRAM (1,74%) | 135.360 bit block RAM (2%) | 135.360 bit block RAM (2%) |
| DSP hoặc nhân nhúng | 0 / 70 nhân 9 bit | 0 | 0 | 0 / 112 DSP | 0 / 112 DSP |
| Chân dùng | 52 | 25 | 8 (Pmod) | 25, chưa gán | 25, chưa gán |
| Công suất tổng (ước tính) | 271,18 mW | 0,118 W | 2,542 W (có PS) | 473,40 mW | 474,09 mW |

Fmax ước tính của Vivado = 1000 / (20 − WNS) MHz, Vivado không in Fmax trực tiếp. Slack DE2 = 20 ns − 1000 / Fmax.

DE10 đo ngày 25/11/2026. Hai bản dùng `fpga/intel/de10/Data_Memory.v` thay cho `rtl/mem/Data_Memory.v`, vì Quartus 13.0sp1 dựng bản chung bằng flip-flop trên Cyclone V nên thiết kế không vừa chip. Bản thay đã so với bản gốc ở mức khối (10.180 lần đọc, 0 sai khác), chưa mô phỏng cả SoC. Timing model của chip là Preliminary, chân chưa gán, mã chip chưa đối chiếu với board. Fmax và slack lấy ở model Slow chậm nhất (Standard 85 °C, Nano 100 °C). Logic đếm bằng ALM nên không so trực tiếp với LE của DE2.

## Build kiểm ngày 01/12/2026

Sau khi gỡ Boot_Verifier, Secure DMA và nâng Secure ROM, RAM lên 8 KB (commit `5375ec7`). Chỉ đo tài nguyên và timing ở 50 MHz, chưa đo lại công suất. Các bảng khác trong file này vẫn là số của thiết kế cũ.

| Kit | Thiết bị | Logic | Thanh ghi | Bộ nhớ | Tốc độ | Hold |
| --- | --- | --- | --- | --- | --- | --- |
| DE2 | `EP2C35F672C6` | 10.016 LE (30%) | 4.630 | 200.704 bit | Fmax 53,46 MHz, slack setup +1,296 ns | +0,391 ns |
| Artix-7 | `xc7a100tcsg324-1` | 5.379 LUT | 4.102 FF | 3,5 tile BRAM | WNS +2,702 ns | +0,037 ns |
| KV260 | `xck26-sfvc784-2LV-c` | 5.302 LUT | 4.065 FF | 3,5 tile BRAM | WNS +6,184 ns | +0,011 ns |
| DE10-Standard | `5CSXFC6D6F31C6` | 4.319 ALM | 4.821 | 200.896 bit | Fmax 59,08 MHz, slack setup +2,871 ns | +0,206 ns |
| DE10-Nano | `5CSEBA6U23I7` | 4.344 ALM | 4.815 | 200.896 bit | Fmax 53,76 MHz, slack setup +1,399 ns | +0,220 ns |

Artix-7 lần này dùng chip khác với bảng trên (35T) nên không so trực tiếp. Hai bản DE10 đã gán chân (`fpga/intel/de10/de10_pins.tcl`) và dùng top `DE10_Top.v`. Quartus 13.0sp1 không xuất file `.sof` cho hai chip này, muốn nạp board cần Quartus mới hơn. Chưa thử trên board.

## Build sau khi nối IMEM (M1, 01/12/2026)

Lõi Main lấy lệnh từ IMEM. Cùng thiết bị và cách đo như mục trên.

| Kit | Logic | Thanh ghi | Bộ nhớ | Tốc độ | Hold |
| --- | --- | --- | --- | --- | --- |
| DE2 | 10.224 LE (31%) | 4.705 | 233.472 bit | Fmax 55,44 MHz, slack setup +1,596 ns | +0,391 ns |
| Artix-7 100T | 5.931 LUT | 4.475 FF | 4,5 tile BRAM | WNS +2,791 ns | +0,026 ns |
| KV260 | 5.846 LUT | 4.439 FF | 4,5 tile BRAM | WNS +5,278 ns | +0,016 ns |
| DE10-Standard | 4.371 ALM | 4.899 | 233.664 bit | Fmax 62,23 MHz, slack setup +2,509 ns | +0,203 ns |
| DE10-Nano | 4.410 ALM | 4.913 | 233.664 bit | Fmax 56,22 MHz, slack setup +2,213 ns | +0,303 ns |

IMEM đọc ở cạnh lên nên mỗi địa chỉ lệnh mới tốn 1 chu kỳ chờ. Trong `SoC_App_tb` (firmware hợp lệ), lõi Main chờ lệnh 202.909 trên 365.782 chu kỳ sau khi được nhả (55%).

## Build sau khi IMEM đọc trước lệnh kế (01/12/2026)

Trong cùng chu kỳ phục vụ một lệnh, IMEM đọc luôn từ kế tiếp và giữ lệnh đang phục vụ trong một thanh ghi. Lệnh liền nhau không còn phải chờ, lệnh nhảy chờ 1 chu kỳ.

| Kit | Logic | Thanh ghi | Bộ nhớ | Tốc độ | Hold |
| --- | --- | --- | --- | --- | --- |
| DE2 | 10.304 LE (31%) | 4.768 | 233.472 bit | Fmax 53,07 MHz, slack setup +1,157 ns | +0,391 ns |
| Artix-7 100T | 5.955 LUT | 4.538 FF | 4,5 tile BRAM | WNS +2,926 ns | +0,021 ns |
| KV260 | 5.865 LUT | 4.502 FF | 4,5 tile BRAM | WNS +5,085 ns | +0,012 ns |
| DE10-Standard | 4.446 ALM | 4.941 | 233.664 bit | Fmax 61,63 MHz, slack setup +2,674 ns | +0,197 ns |
| DE10-Nano | 4.452 ALM | 4.948 | 233.664 bit | Fmax 53,50 MHz, slack setup +1,307 ns | +0,238 ns |

Chu kỳ lõi Main chờ lệnh trong `SoC_App_tb` (firmware hợp lệ) giảm từ 202.909 trên 365.782 (55%) xuống 51.700 trên 365.780 (14%).

## Build sau khi thêm bus Normal (M2, 01/12/2026)

Lõi Main có bus AXI4-Lite riêng. Đo trên RTL của commit này trước khi gộp bản firmware HMAC (`020c804`), commit đó chỉ sửa chú thích trong RTL.

| Kit | Logic | Thanh ghi | Bộ nhớ | Tốc độ | Hold |
| --- | --- | --- | --- | --- | --- |
| DE2 | 10.604 LE (32%) | 5.054 | 233.472 bit | Fmax 54,34 MHz, slack setup +1,597 ns | +0,391 ns |
| Artix-7 100T | 6.082 LUT | 4.846 FF | 5 tile BRAM | WNS +2,654 ns | +0,012 ns |
| KV260 | 5.994 LUT | 4.813 FF | 5 tile BRAM | WNS +5,698 ns | +0,012 ns |
| DE10-Standard | 4.580 ALM | 5.264 | 233.664 bit | Fmax 62,02 MHz, slack setup +3,809 ns | +0,186 ns |
| DE10-Nano | 4.588 ALM | 5.273 | 233.664 bit | Fmax 52,60 MHz, slack setup +0,988 ns | +0,234 ns |

## Build sau khi bỏ GPIO0, TIMER0 và thêm BOOT_STATUS (01/12/2026)

Gồm cả thay đổi lõi cho WFI (P-37, commit `aeedeb7`). Công tắc của Artix-7 và DE10 giờ nối vào GPIO1.

| Kit | Logic | Thanh ghi | Bộ nhớ | Tốc độ | Hold |
| --- | --- | --- | --- | --- | --- |
| DE2 | 10.181 LE (31%) | 4.889 | 233.472 bit | Fmax 53,95 MHz, slack setup +1,464 ns | +0,391 ns |
| Artix-7 100T | 5.916 LUT | 4.717 FF | 5 tile BRAM | WNS +2,907 ns | +0,051 ns |
| KV260 | 5.834 LUT | 4.680 FF | 5 tile BRAM | WNS +5,257 ns | +0,005 ns |
| DE10-Standard | 4.487 ALM | 5.129 | 233.664 bit | Fmax 62,00 MHz, slack setup +3,102 ns | +0,208 ns |
| DE10-Nano | 4.470 ALM | 5.186 | 233.664 bit | Fmax 53,89 MHz, slack setup +1,443 ns | +0,258 ns |

## Build sau Firewall, SPI và bộ đệm mailbox (M3 đến M5, 02/12/2026)

Chỉ đo DE2 và DE10-Nano (hai kit chặt timing nhất), cùng cách đo như các mục trên. Các kit khác đo lại ở N-49. Công suất chưa đo lại.

| Kit | Bước | Logic | Thanh ghi | Bộ nhớ | Tốc độ | Hold |
| --- | --- | --- | --- | --- | --- | --- |
| DE2 | Firewall (`a6833cf`) | không lưu | không lưu | không lưu | Fmax 55,16 MHz | không lưu |
| DE2 | SPI (`35b77a1`) | 10.859 LE (33%) | 5.146 | 233.472 bit | Fmax 54,67 MHz, slack setup +1,710 ns | +0,391 ns |
| DE2 | Mailbox burst (`bcc1ad1`) | 13.599 LE (41%) | 7.216 | 233.472 bit | Fmax 54,31 MHz, slack setup +1,314 ns | +0,391 ns |
| DE10-Nano | Firewall (`a6833cf`) | không lưu | không lưu | không lưu | Fmax 58,37 MHz | không lưu |
| DE10-Nano | SPI (`35b77a1`) | 4.776 ALM (11%) | 5.395 | 233.664 bit | Fmax 56,37 MHz, slack setup +2,073 ns | +0,259 ns |
| DE10-Nano | Mailbox burst (`bcc1ad1`) | 6.226 ALM (15%) | 7.414 | 233.664 bit | Fmax 59,22 MHz, slack setup +2,945 ns | +0,284 ns |

Hai vùng đệm mailbox (2 x 32 từ, flip-flop có reset, đọc kết hợp) làm DE2 tăng 2.740 LE và 2.070 thanh ghi, DE10-Nano tăng 1.450 ALM và 2.019 thanh ghi. Nếu diện tích ASIC quá lớn thì giảm còn 16 từ (sửa chỉ số và bộ giải mã địa chỉ trong `Mailbox.v` cùng hằng `MBOX_BURST_WORDS`, hiện cố định 32), chưa chạy Genus nên chưa biết diện tích. Slack ghi theo báo cáo timing của Quartus, số của DE10-Nano không khớp công thức 20 ns trừ 1000 trên Fmax của mục trên, chưa tìm ra lý do.

## PPA cuối của kiến trúc hai vùng (N-49, 02/12/2026)

RTL của commit `e995287` (sau Firewall, SPI, mailbox burst, bỏ cửa sổ ROM App, flash ra khỏi `SoC_Top`). Clock 50 MHz, firmware thử của `mkhex.py`. Chưa thử trên board nào. Công suất chỉ đo lại cho DE2-115, DE0-Nano và các kit Xilinx, các kit Intel còn lại giữ số cũ ở các mục trên.

Kit Intel (Quartus II 13.0sp1, model Slow chậm nhất):

| Kit | Thiết bị | Logic | Thanh ghi | Bộ nhớ | Tốc độ | Hold | Công suất tổng (ước tính) |
| --- | --- | --- | --- | --- | --- | --- | --- |
| DE2 | `EP2C35F672C6` | 13.508 LE (41%) | 7.173 | 233.472 bit | Fmax 53,64 MHz, slack setup +1,282 ns | +0,391 ns | chưa đo lại |
| DE10-Standard | `5CSXFC6D6F31C6` | 6.186 ALM (15%) | 7.451 | 233.664 bit | Fmax 61,10 MHz, slack setup +3,633 ns | +0,217 ns | chưa đo lại |
| DE10-Nano | `5CSEBA6U23I7` | 6.180 ALM (15%) | 7.445 | 233.664 bit | Fmax 55,79 MHz, slack setup +2,076 ns | +0,253 ns | chưa đo lại |
| DE2-115 | `EP4CE115F29C7` | 13.812 LE (12%) | 7.269 | 233.472 bit (6%) | Fmax 53,66 MHz, slack setup +1,365 ns | +0,391 ns | 254,95 mW |
| DE0-Nano | `EP4CE22F17C6` | 13.818 LE (62%) | 7.269 | 233.472 bit (38%) | Fmax 56,58 MHz, slack setup +2,327 ns | +0,357 ns | 222,04 mW |

Kit Xilinx (Vivado 2025.2):

| Kit | Thiết bị | Logic | Thanh ghi | Bộ nhớ | Tốc độ | Hold | Công suất tổng (ước tính) |
| --- | --- | --- | --- | --- | --- | --- | --- |
| Artix-7 100T | `xc7a100tcsg324-1` | 7.270 LUT (11,47%) | 7.062 FF | 5 tile BRAM | WNS +2,514 ns | +0,036 ns | 0,131 W |
| KV260 | `xck26-sfvc784-2LV-c` | 7.187 LUT (6,14%) | 7.024 FF | 5 tile BRAM | WNS +4,935 ns | +0,014 ns | 2,545 W (có PS) |
| Basys 3 | `xc7a35tcpg236-1` | 7.253 LUT (34,87%) | 7.041 FF | 5 tile BRAM | WNS +1,097 ns | +0,017 ns | 0,204 W |
| Arty S7-50 | `xc7s50csga324-1` | 7.248 LUT (22,23%) | 7.041 FF | 5 tile BRAM | WNS +2,273 ns | +0,037 ns | 0,205 W |
| ZedBoard | `xc7z020clg484-1` | 7.244 LUT (13,62%) | 7.041 FF | 5 tile BRAM | WNS +2,580 ns | +0,034 ns | 0,240 W |

DE0-Nano còn dư ít hơn trước (62% LE, trước M5 là 46%), do hai vùng đệm mailbox. DE2-115 và DE0-Nano dùng `fpga/intel/de10/Data_Memory.v`, mã chip chưa đối chiếu với board. Số công suất là ước tính của PowerPlay (độ tin cậy "Low") và của Vivado, không phải số đo.

## DE2 sau M9: Boot ROM 16 KB (09/12/2026)

RTL của commit `d0c461b` (M9: kênh Host trên UART1, trao đổi khóa, Boot ROM 8 KB lên 16 KB), Quartus II 13.0sp1, model Slow, clock 50 MHz. Phát đo thay Nguyên. Các kit khác chưa đo lại. Report ở `fpga/reports/de2_fit_summary.txt`, `de2_fmax.txt`, `de2_power_summary.txt`.

| Kit | Logic | Thanh ghi | Bộ nhớ | Tốc độ | Hold | Công suất tổng (ước tính) |
| --- | --- | --- | --- | --- | --- | --- |
| DE2 | 13.517 LE (41%) | 7.174 | 299.008 bit (62%) | Fmax 53,88 MHz, slack setup +1,279 ns | +0,391 ns | 328,59 mW |

So với bảng N-49 (02/12): bộ nhớ thêm 65.536 bit (đúng 8 KB ROM thêm), logic thêm 9 LE, Fmax gần như không đổi. `RISCV_Core:master_core` vẫn có trong `hrot_de2.map.rpt`. Kit Intel khác cùng dòng: DE0-Nano (608.256 bit) và DE2-115 vẫn đủ bộ nhớ, DE1 vốn đã không vừa.

## Build thêm board mới (01/12/2026)

RTL của commit `3db5f46`, Vivado 2025.2 (lin64), firmware thử của `mkhex.py`, clock SoC 50 MHz. Chưa thử trên board nào.

Basys 3, Arty S7-50 và ZedBoard dùng `fpga/xilinx/digilent/` (MMCM 100 MHz xuống 50 MHz, đã gán chân, ra file `.bit`).

| Kit | Thiết bị | Logic | Thanh ghi | Bộ nhớ | Tốc độ | Hold | Công suất tổng (ước tính) |
| --- | --- | --- | --- | --- | --- | --- | --- |
| Basys 3 | `xc7a35tcpg236-1` | 5.899 LUT (28,36%) | 4.696 FF | 5 tile BRAM | WNS +2,500 ns | +0,028 ns | 0,204 W |
| Arty S7-50 | `xc7s50csga324-1` | 5.901 LUT (18,10%) | 4.696 FF | 5 tile BRAM | WNS +1,866 ns | +0,016 ns | 0,205 W |
| ZedBoard | `xc7z020clg484-1` | 5.898 LUT (11,09%) | 4.696 FF | 5 tile BRAM | WNS +2,255 ns | +0,029 ns | 0,240 W |

Lệnh đo, chạy sau `make hex`, ba đường dẫn hex là đường dẫn tuyệt đối:

- Board Digilent, trong `fpga/xilinx/digilent`: `vivado -mode batch -source build.tcl -tclargs <basys3, arty_s7_50 hoặc zedboard> <boot.hex> <zero.hex> <app.hex>`

Báo cáo gốc: `fpga/reports/<kit>_*.rpt`.

## DE2-115 và DE0-Nano (01/12/2026)

Chỉ đo PPA: Luồng của DE2 (top `DE2_Top`, Quartus II 13.0sp1) đổi mã chip, không gán chân, không có file nạp, chưa thử trên board, mã chip chưa đối chiếu với board. RTL của commit `e533a1c`, firmware thử của `mkhex.py`, clock 50 MHz.

| Kit | Thiết bị | Logic | Thanh ghi | Bộ nhớ | Tốc độ | Hold | Công suất tổng (ước tính) |
| --- | --- | --- | --- | --- | --- | --- | --- |
| DE2-115 | `EP4CE115F29C7` | 10.128 LE (9%) | 4.985 | 233.472 bit (6%) | Fmax 52,93 MHz, slack setup +1,106 ns | +0,140 ns | 235,25 mW |
| DE0-Nano | `EP4CE22F17C6` | 10.161 LE (46%) | 4.985 | 233.472 bit (38%) | Fmax 55,68 MHz, slack setup +2,039 ns | +0,175 ns | 197,27 mW |

DE2-115 và DE0-Nano dùng `fpga/intel/de10/Data_Memory.v` thay cho `rtl/mem/Data_Memory.v`, vì Quartus 13.0sp1 dựng bản chung bằng flip-flop trên Cyclone IV E (134.349 LE, vượt chip DE2-115). Công suất là ước tính của PowerPlay, độ tin cậy "Low".

## Công suất ước tính

Đây là ước tính với toggle rate mặc định, không phải số đo, độ tin cậy do chính công cụ báo là thấp. Chỉ dùng để so sánh các thiết kế với nhau, không dùng làm công suất thực của chip.

| Kit | Động | Tĩnh | Khác | Ghi chú |
| --- | --- | --- | --- | --- |
| DE2 | 146,53 mW | 80,46 mW | I/O 44,19 mW | PowerPlay, vectorless, toggle mặc định 12,5%. Nhiệt độ môi trường 25 °C, nhiệt độ mối nối tính ra 26,6 °C. Độ tin cậy "Low" |
| Artix-7 | 0,047 W | 0,070 W | | Vivado `report_power`. Toàn bộ phần động nằm trong `soc`. Độ tin cậy "Low" (I/O thiếu thông tin hoạt động, nút nội bộ "Medium") |
| KV260 | 2,220 W | 0,322 W | | PS8 chiếm 2,208 W. Phần PL của `soc` chỉ 0,011 W (lõi Master 0,003 W, SHA-256 0,003 W, lõi App 0,001 W). Độ tin cậy "Low" |
| DE10-Standard | 52,06 mW | 410,07 mW | I/O 11,28 mW | PowerPlay, toggle mặc định. Timing và power model Preliminary, Quartus báo chưa tính công suất HPS. Độ tin cậy "Low" |
| DE10-Nano | 52,04 mW | 410,80 mW | I/O 11,25 mW | Như DE10-Standard |

Tổng công suất của KV260 do bộ xử lý PS (Zynq UltraScale+) quyết định và không phụ thuộc vào SoC của đồ án. Khi so với ASIC chỉ nên lấy phần `soc` (0,011 W trên KV260, 0,047 W động trên Artix-7). Hai con số này cách nhau vì hai họ FPGA khác nhau về điện áp, công nghệ và cách công cụ ước tính, không so trực tiếp với nhau được.

## Cách đo lại

| Bước | Lệnh | Lấy số ở đâu |
| --- | --- | --- |
| DE2 | `make de2` | `fpga/intel/de2/build/output_files/hrot_de2.fit.summary` (LE, thanh ghi, bộ nhớ, chân), `hrot_de2.sta.rpt` (Fmax), `hrot_de2.pow.rpt` (công suất) |
| Artix-7 | `make xilinx` | `fpga/xilinx/artix7/build/utilization.rpt`, `timing_summary.rpt`, `power.rpt` |
| KV260 | `make kv260` | `fpga/xilinx/kv260/build/utilization.rpt`, `timing_summary.rpt`, `power.rpt` |
| DE10 | trong `fpga/intel/de10`: `quartus_sh -t build.tcl <standard hoặc nano> <boot.hex> <zero.hex> <app.hex>` sau `make hex` | `fpga/intel/de10/build/<bản>/output_files/hrot_de10.fit.summary`, `hrot_de10.sta.rpt`, `hrot_de10.pow.summary` |

Kiểm nhanh sau mỗi lần đo DE2: bộ nhớ phải còn 299.008 bit (từ M9 ngày 04/12, Boot ROM 16 KB, đo 09/12. Từ M1 tới M8 là 233.472 bit) và `RISCV_Core:master_core` phải có trong `hrot_de2.map.rpt`. Lần đo 07/11 đạt cả hai.

Virtex-7 chưa đo: máy hiện tại không có chip Virtex-7 trong Vivado. Khi có license, chạy `build.tcl` của Artix-7 với `-tclargs <mã chip>`.

Ảnh chụp giao diện ở `docs/diagrams/gui/`: Năm cấu hình đầu, rồi Basys 3 (`24_` tới `27_`), Arty S7-50 (`28_` tới `31_`) và ZedBoard (`32_` tới `35_`).

## SDC bàn giao ASIC

Khung SDC nằm ở `asic/SoC_Top.sdc`. Chu kỳ clock ASIC và độ trễ I/O do Phát (P-20, P-21) đặt theo PDK, file báo lỗi nếu chưa đặt hai biến `CLK_PERIOD_NS` và `IO_DELAY_NS`. Từ 09/11 có thêm top cấp chip `asic/ASIC_Top.v` (bộ đồng bộ reset) và `asic/ASIC_Top.sdc`. Từ 12/11 `ASIC_Top.sdc` chỉ cần `CLK_PERIOD_NS`, độ trễ vào ra lấy 24% và 20% chu kỳ. Số Genus đầu tiên (12/11, 20 tới 8 ns) ghi ở `asic/README.md`.

## Chưa làm được

- Công suất đo thật trên board chưa có. Cần kit và đồng hồ đo dòng, chưa thuộc phạm vi hiện tại.
- Số công suất của DE2 chưa so với bảng tính của Altera (EPE).
