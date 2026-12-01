# vp/

Virtual Platform SystemC 2.3.3 hoặc 2.3.4 / TLM-2.0 (loosely-timed) của thế giới Secure. CPU giả lập chạy đúng HAL SHA-256 của firmware (`fw/hal`, build với `-DHAL_HOST_MODEL`), mỗi lần HAL đọc/ghi thanh ghi là một giao dịch TLM trên bus.

| File | Nội dung |
| --- | --- |
| `src/main.cpp` | `sc_main`, nối bus và các khối, hook `hal_host_*` của HAL. Kịch bản C++ tự đặt golden hash vào Boot ROM, chế độ `--fw` nạp gói App đã ký (`fw/hal/fw_image.h`) vào ROM App |
| `src/VP_Bus.h` | Bus 1 initiator – N target, giải mã địa chỉ giống `SoC_Top`, địa chỉ lạ → lỗi (DECERR) |
| `src/VP_Peripherals.h` | Bộ nhớ (ROM App 4 KB và Boot ROM 8 KB chỉ đọc, IMEM 4 KB ở `0x2000_0000` do firmware Secure ghi trước khi nhả), SYSCSR (APP_CTRL, CHIP_ID, VERSION, Boot Guard, BOOT_STATUS), UART0 (in ra console và giữ log), WDT (đếm, không reset) |
| `src/SHA256_VP_Wrapper.h` | Mô hình thanh ghi SHA-256, 66 chu kỳ mỗi block như RTL |
| `src/CPU_Dummy_Initiator.h` | Kịch bản C++ (kiểu cũ, chỉ để thử bus và SHA-256): đọc CHIP_ID và golden từ Boot ROM, bật WDT, băm ROM App, so golden, nhả App hoặc khóa bằng Boot Guard, log qua UART0. Firmware thật không còn dùng golden hash |

Chạy: `make vp` (gọi `sim/run_vp.sh`), gồm 4 kịch bản: image đúng và image bị sửa 1 bit (`--tamper`), mỗi loại chạy với kịch bản C++ của `CPU_Dummy_Initiator` và với firmware Secure Boot thật (`--fw`, `fw/secure_boot/secure_boot.c`). Ở chế độ `--fw`, `run_vp.sh` ký firmware App bằng `fw/tools/rom_image.py pack-hex` (P-25), firmware kiểm header, tag HMAC-SHA256 và phiên bản, chép lệnh vào IMEM rồi nhả App. Cả bốn phải in `VP RESULT: PASS`. `run_vp.sh` link thêm `mbox_proto.c`, `ascon_aead.c` và `mbox_service.c` vì `secure_boot.c` gọi dịch vụ mailbox (P-36), VP không chạy tới phần đó.

Chưa mô hình hóa: GPIO, PLIC-lite, Mailbox, bus và ngoại vi của thế giới App, ngắt, reset do WDT.

Sơ đồ khối của VP: `docs/diagrams/png/20_vp_architecture.png` (trang 20 của `docs/diagrams/HRoT_SoC_Diagrams.drawio`).
