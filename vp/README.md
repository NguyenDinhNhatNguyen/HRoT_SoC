# vp/

Virtual Platform SystemC 2.3.3 hoặc 2.3.4 / TLM-2.0 (loosely-timed) của thế giới Secure. CPU giả lập chạy đúng firmware Secure Boot thật và HAL của nó (`fw/hal`, `fw/secure_boot`, build với `-DHAL_HOST_MODEL`), mỗi lần HAL đọc/ghi thanh ghi là một giao dịch TLM trên bus.

| File | Nội dung |
| --- | --- |
| `src/main.cpp` | `sc_main`, nối bus và các khối, hook `hal_host_*` của HAL. Nạp gói App đã ký (`fw/hal/fw_image.h`) vào ảnh flash, `--tamper` đảo một bit của gói |
| `src/VP_Bus.h` | Bus 1 initiator – N target, giải mã địa chỉ giống `SoC_Top`, địa chỉ lạ → lỗi (DECERR) |
| `src/VP_Peripherals.h` | Bộ nhớ (Boot ROM 16 KB chỉ đọc, IMEM 4 KB ở `0x2000_0000` và RAM App 4 KB ở `0x2001_0000` (Firewall) do firmware Secure ghi trước khi nhả, SPI ở `0x2002_0000` với ảnh flash 4 KB sau nó, không còn cửa sổ ROM App), SYSCSR (APP_CTRL, CHIP_ID, VERSION, Boot Guard, BOOT_STATUS), UART0 (in ra console và giữ log), WDT (đếm, không reset) |
| `src/SHA256_VP_Wrapper.h` | Mô hình thanh ghi SHA-256, 66 chu kỳ mỗi block như RTL |
| `src/CPU_Dummy_Initiator.h` | CPU giả lập: chỉ gọi `secure_boot_run()` của firmware thật qua bus TLM. Kịch bản C++ với golden hash đã bỏ ngày 02/12 vì firmware và RTL không còn golden hash |

Chạy: `make vp` (gọi `sim/run_vp.sh`), gồm 2 kịch bản: image đúng và image bị sửa 1 bit (`--tamper`), cùng chạy firmware Secure Boot thật (`fw/secure_boot/secure_boot.c`). `run_vp.sh` ký firmware App bằng `fw/tools/rom_image.py pack-hex` (P-25), firmware đọc header qua SPI, kiểm tag HMAC-SHA256 và phiên bản, chép lệnh vào IMEM rồi nhả App. Cả hai phải in `VP RESULT: PASS`. `run_vp.sh` link thêm `mbox_proto.c`, `ascon_aead.c` và `mbox_service.c` vì `secure_boot.c` gọi dịch vụ mailbox (P-36), VP không chạy tới phần đó.

Chưa mô hình hóa: GPIO, PLIC-lite, Mailbox, bus và ngoại vi của thế giới App, ngắt, reset do WDT.

Sơ đồ khối của VP: `docs/diagrams/png/20_vp_architecture.png` (trang 20 của `docs/diagrams/HRoT_SoC_Diagrams.drawio`).
