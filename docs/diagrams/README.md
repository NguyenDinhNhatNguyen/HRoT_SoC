# Bộ sơ đồ kiến trúc và lưu đồ vận hành

File `HRoT_SoC_Diagrams.drawio` gồm 22 trang, mở bằng [draw.io](https://app.diagrams.net) hoặc draw.io Desktop. Mỗi trang có một ảnh PNG (độ phân giải 2x) trong `png/` để chèn thẳng vào báo cáo. Tên khối và tên dây viết bằng tiếng Anh, mô tả bằng tiếng Việt khi cần.

## Danh sách trang

| Trang | Ảnh | Nội dung | Gợi ý dùng ở chương | Nguồn |
| --- | --- | --- | --- | --- |
| 01 | `01_system_overview.png` | Tổng quan hai vùng Secure và Normal: Firewall, SPI, flash ngoài `SoC_Top` qua 4 chân, Mailbox, IMEM, App Reset, Zeroization. Cũng là ảnh `two_world_architecture.png` | Kiến trúc tổng thể | `rtl/top/SoC_Top.v` |
| 02 | `02_memory_map.png` | Bản đồ địa chỉ bus Secure, các khe APB và bus Normal. Cửa sổ ROM App `0x6000_0000` đã bỏ | Kiến trúc, bản đồ bộ nhớ | `docs/spec/SoC_Memory_Map.md` |
| 03 | `03_secure_bus_fabric.png` | AXI4-Lite Master, giải mã 9 slave, cầu APB, bắt lỗi bus | Bus và kết nối | `SoC_Top.v`, `rtl/bus/` |
| 04 | `04_master_core.png` | Pipeline 5 tầng, Hazard, Forwarding, CSR_Unit, ngắt, `data_err`, WFI | Lõi RISC-V | `rtl/top/RISCV_Core.v`, `rtl/core/` |
| 05 | `05_firewall.png` | Firewall: `held`, `zero_busy`, cổng thanh ghi RAM App và SPI, bảng quyết định | Cách ly hai thế giới | `rtl/bus/Firewall.v`, `SoC_Top.v` |
| 06 | `06_spi_and_flash.png` | SPI: thanh ghi, chủ thanh ghi, reset mỗi lần nhả hay giữ lõi Main (Phát, 04/12), 4 chân, `SPI_Flash_ROM`, giới hạn `CLKDIV` | Flash và khởi động | `rtl/periph/SPI.v`, `rtl/mem/SPI_Flash_ROM.v` |
| 07 | `07_syscsr_and_boot_guard.png` | SYSCSR: reset, RST_CAUSE, BUS_ERR, LOCK, Zeroization, BOOT_STATUS | Khối bảo mật phần cứng | `rtl/periph/SYSCSR.v` |
| 08 | `08_secure_peripherals_and_interrupts.png` | UART0, WDT, PLIC-lite, Mailbox, đường ngắt, ngủ WFI | Ngoại vi | `rtl/periph/`, `SoC_Top.v` |
| 09 | `09_app_world.png` | Thế giới Normal: lõi Main, IMEM, bus AXI4-Lite riêng, RAM, ngoại vi, SPI, ngắt | Cách ly hai lõi | `SoC_Top.v` |
| 10 | `10_security_architecture.png` | Chuỗi tin cậy (đọc gói qua SPI, HMAC, phiên bản, Firewall) và các lớp bảo vệ, mã SR-01 đến SR-18 | Mô hình bảo mật | `docs/spec/Security_Model.md` |
| 11 | `11_secure_boot_flow.png` | Lưu đồ Secure Boot, mọi nhánh lỗi và mã `SB_*` | Luồng khởi động an toàn | `fw/secure_boot/secure_boot.c` |
| 12 | `12_tamper_and_lockdown_flow.png` | Boot hỏng, Boot Guard khóa lõi Main, xóa RAM App và IMEM, reset nào mở được khóa, các test | Luồng khi bị tấn công | `secure_boot.c`, `SYSCSR.v` |
| 13 | `13_mailbox_protocol_and_burst.png` | Giao thức mailbox Ascon: header qua đường một từ, dữ liệu qua burst 32 từ, dịch vụ của lõi Secure | Mailbox và mã hóa | `docs/spec/Mailbox_Ascon_Protocol.md`, `rtl/periph/Mailbox.v` |
| 14 | `14_firewall_decision_and_port_owner.png` | Quyết định mở hoặc đóng của Firewall và thứ tự chủ cổng RAM App | Cách ly hai thế giới | `Firewall.v`, `SoC_Top.v` |
| 15 | `15_bus_transaction_and_error_flow.png` | Một giao dịch bus, OKAY, SLVERR, DECERR, `BUS_ERR`, trap | Bus, xử lý lỗi | `AXI4_Lite_Master.v`, `SoC_Top.v`, `SYSCSR.v` |
| 16 | `16_interrupt_and_trap_flow.png` | Ngắt, WFI và ngoại lệ, vào trap, `trap_handler`, MRET | Lõi, firmware | `CSR_Unit.v`, `fw/startup/crt0.S` |
| 17 | `17_reset_and_power_flow.png` | POR, WDT, SW_RESET: cái nào xóa gì, ngủ và dừng xung nhịp lõi Secure | Reset và nguồn | `SYSCSR.v`, `Clock_Gate.v` |
| 18 | `18_verification_flow.png` | `make test` (40 bước), `regress.sh`, luồng FPGA 10 kit | Kiểm chứng | `sim/regress.sh`, `Makefile` |
| 19 | `19_kv260_pmod_j2.png` | Chân Pmod J2 của KV260: chân connector, net, chân FPGA, cổng SoC | FPGA, nạp board | sơ đồ AMD XTP682, `fpga/xilinx/kv260/kv260.xdc` |
| 20 | `20_vp_architecture.png` | Virtual Platform: firmware Secure Boot thật, `VP_Bus`, các target, phần chưa mô hình hóa | Virtual Platform | `vp/src/` |
| 21 | `21_fpga_testbed.png` | Testbed FPGA: top bọc, `SoC_Top`, `SPI_Flash_ROM`, 10 kit, nạp và kiểm | FPGA | `fpga/`, `docs/project/PPA_FPGA.md` |
| 22 | `22_key_exchange_host_main_secure.png` | Trao đổi khóa Host - Main - Secure: HELLO, SERVER, FINISH, READY, rồi CMD và SEALED bằng khóa phiên | Trao đổi khóa | `docs/spec/Mailbox_Ascon_Protocol.md` mục 8, `fw/app/host_link.c`, `fw/secure_boot/mbox_service.c` |

## Quy ước hình

| Màu | Vai trò |
| --- | --- |
| Xanh lá | Lõi RISC-V |
| Tím | Bộ nhớ (ROM, RAM) |
| Cam | SHA-256 |
| Đỏ | Khối bảo mật (Firewall, Boot Guard, đường lỗi) |
| Vàng | SYSCSR, Boot Guard, thế giới App |
| Xanh dương | Bus, ngoại vi |

Khối vuông góc. Dây nét liền là đường dữ liệu hoặc điều khiển, nét đứt là ngắt, đường trả về hoặc chi tiết phụ. Trang 01 ghi "(Page NN)" dưới mỗi khối lớn để chỉ sang trang chi tiết.

## Tạo lại

Sơ đồ được sinh bằng script trong `gen/`, nên khi RTL đổi có thể sửa script rồi chạy lại:

```text
cd docs/diagrams/gen
python export.py            # ghi lại .drawio và 21 ảnh PNG (cần draw.io Desktop)
python export.py --no-png   # chỉ ghi .drawio
```

Biến môi trường `DRAWIO` đặt đường dẫn tới `draw.io.exe` nếu khác mặc định. Nếu sửa tay trong draw.io thì lần chạy `export.py` sau sẽ ghi đè, nên sửa trong script hoặc sao lưu bản sửa tay trước.

## Giới hạn

- Vẽ lại ngày 04/12/2026 theo RTL `4da23c8` (có reset SPI của Phát) và firmware `secure_boot.c` ở `bd8ccb7`. Lưu đồ trang 11, 12, 16 bám firmware của Phát, khi anh ấy đổi cần đối chiếu lại.
- Số liệu trong sơ đồ (địa chỉ, mã `SB_*`, số kiểm tra, số chu kỳ) lấy từ file nguồn ở cột "Nguồn", không có số đo mới. Số chu kỳ Ascon ở trang 13 lấy từ `SoC_App_tb`.
- Khoảng cách và vị trí được giãn bằng hằng `SX`, `SY` trong `gen/dlib.py` (vị trí và kích thước nhóm nhân hệ số, kích thước khối giữ nguyên, khối tự cao thêm khi chữ dài). Dây nối dùng hàm `px`, `py` để điểm uốn khớp mép khối. Bố cục kiểm bằng ảnh xuất từ draw.io Desktop, các trang 03, 08, 09, 13, 16 chỉ còn đường thẳng hoặc gấp một lần.
- Chưa thử trên board nào, nên trang 19 và 21 chỉ mô tả cách nối và kiểm.
