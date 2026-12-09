# HRoT_SoC

SoC RISC-V hai lõi bất đối xứng với cách ly vật lý và khởi động bảo mật (Hardware Root of Trust & Secure Boot).
Hai vùng tách rời: vùng **Secure** (lõi Secure, Secure ROM, Secure RAM, SHA-256, WDT, UART gỡ lỗi) giữ khóa và quyết
định có cho lõi **Main** (vùng Normal: IMEM, RAM, UART1, GPIO1, TIMER1) chạy hay không.

## Chức năng

- **Secure Boot:** lõi Secure đọc gói firmware của lõi Main (`fw/hal/fw_image.h`: header, lệnh, tag) từ flash qua SPI vào Secure RAM, kiểm
  HMAC-SHA256 bằng khóa trong Secure ROM (dùng SHA-256 phần cứng) và kiểm phiên bản, chép lệnh vào IMEM và dữ liệu
  (`.rodata`, `.data` của App) vào RAM App qua Firewall rồi nhả lõi Main.
  Firmware sai thì Boot Guard giữ lõi Main trong reset tới khi cấp nguồn lại và xóa RAM của nó cùng IMEM.
- **Cách ly:** lõi Main có bus AXI4-Lite riêng, truy cập sai địa chỉ thì trap. Nó chỉ lấy lệnh từ IMEM, không ghi được IMEM
  và không với tới bus Secure. Lõi Secure chỉ chạm RAM App và SPI qua Firewall, khi lõi Main còn bị giữ reset.
- **Mã hóa mailbox:** lõi Main nhờ lõi Secure mã hóa hoặc giải mã bằng Ascon-AEAD128 (NIST SP 800-232), khóa chỉ nằm bên
  Secure (`docs/spec/Mailbox_Ascon_Protocol.md`).
- **Kênh Host:** máy ngoài nói chuyện với lõi Main qua UART1, lõi Main chuyển tiếp tới lõi Secure qua mailbox. Hai bên bắt
  tay bằng HMAC-SHA256 với khóa gốc chung, khóa phiên Ascon chỉ nằm trong lõi Secure, gói lệnh cũ bị từ chối. Epoch khởi
  động giữ trong Secure RAM nên phiên đã ghi không phát lại được sau khi SoC reset (`Mailbox_Ascon_Protocol.md` mục 8,
  Host giả `fw/tools/kx_host.py`).
- **Giảm công suất:** lõi Secure ngủ bằng WFI khi chờ và có thể dừng clock (`CORE_CLOCK_GATE`, bật ở bản ASIC). Cờ báo trước
  của WDT đánh thức nó đúng lúc để đá WDT.
- **Kiểm chứng:** TB đơn vị, UVM, chương trình tự kiểm cho lõi, test host cho firmware, TB toàn SoC với firmware thật và các
  bài tấn công (firmware hay dữ liệu bị sửa, sửa header, độ dài sai, firmware cũ ký đúng, lõi Main bị chiếm tấn công
  địa chỉ Secure, Firewall, SPI và dịch vụ Ascon, phát lại phiên Host sau reset), Virtual Platform SystemC, coverage.

## Cài đặt

Chạy trong WSL2 (Ubuntu). Công cụ cần có:

| Công cụ | Dùng cho | Ghi chú |
| --- | --- | --- |
| `riscv64-unknown-elf-gcc` (multilib rv32i/ilp32), `cmake`, `python3` | `make fw`, test host | lệnh CSR cần `-march=rv32i_zicsr` |
| SystemC 2.3.3 hoặc 2.3.4 | `make vp`, bước VP của `make test` | đặt `SYSTEMC_HOME`. Shell của `make` không đọc `~/.bashrc`, nên truyền thẳng trên dòng lệnh |
| QuestaSim (Windows) | `make test`, `make cov`, `make sim-*` | đường dẫn `vsim.exe` qua biến `QUESTA` |
| Quartus II 13.0sp1, Vivado 2025.2 (Windows) | build FPGA | biến `QUARTUS`, `VIVADO` |
| Cadence Genus, Innovus, Tempus, Conformal, Xcelium | luồng ASIC | chỉ có trên server trường |

Giá trị mặc định của `QUESTA`, `QUARTUS`, `VIVADO` nằm ở đầu `Makefile`. Ví dụ chạy regression:

```bash
make fw
SYSTEMC_HOME=/usr/local/systemc-2.3.4 QUESTA=<đường dẫn tới vsim.exe> make test
```

## Lệnh

| Lệnh | Việc |
| --- | --- |
| `make test` | Regression toàn bộ bằng QuestaSim + SystemC (40 bước: TB đơn vị, lõi, UVM, test host của firmware, ngoại vi APB, SPI, Firewall, IMEM, wrapper SRAM, SoC secure boot, firmware thật của hai lõi, các bài tấn công, ngắt, top ASIC `ASIC_Top`, VP). Log ở `build/logs/` |
| `make cov` | Coverage trên QuestaSim (code coverage và covergroup của lõi, SHA-256, APB), báo cáo ở `build/cov/` |
| `make -C fw/hal/test test` | Test host của firmware: driver, Secure Boot, HMAC, Ascon, giao thức mailbox, ảnh ROM, HAL SHA-256 (thêm `crosscheck`, `rv32`) |
| `make sim-unit` | 11 testbench đơn vị của lõi |
| `make sim-core TB=RISCV_Core_tb` | Mô phỏng lõi (mặc định `RISCV_Core_prog_tb`: ISA, trap, Ascon trên lõi, 4 chế độ stall và clock) |
| `make sim-uvm TEST=<test> SEED=<n>` | UVM AXI4-Lite (mặc định `axi4_lite_full_test`) |
| `make sim-soc` / `make sim-ip` | Mô phỏng toàn SoC / ngoại vi APB (SYSCSR, UART, GPIO, TIMER, WDT, PLIC, Mailbox) |
| `make sim-ram` / `make rom-images` + `make sim-rom` | Wrapper SRAM của bản ASIC / ROM dựng thành logic từ file hex firmware |
| `make vp` | Virtual Platform SystemC chạy HAL và firmware Secure Boot thật (firmware hợp lệ và firmware bị sửa) |
| `make fw` | Build firmware Secure và App (`fw/build/firmware_imem.hex`, `firmware_dmem.hex`, `app_firmware.hex` là gói App đã ký) |
| `make de2`, `make xilinx PART=<part>`, `make kv260` | Build FPGA cho DE2, Artix-7 thử, Kria KV260. Các kit DE10, Basys 3, Arty S7-50, ZedBoard build bằng script trong thư mục của chúng (xem `fpga/README.md`) |
| `make asic-yosys` | Số sơ bộ ASIC của `SoC_Top` bằng Yosys + NanGate45 trong docker |
| `make asic-genus`, `asic-genus-sweep`, `asic-lec`, `asic-gls`, `asic-innovus`, `asic-sta` | Luồng ASIC của `ASIC_Top` với GPDK45, chỉ chạy trên server trường (xem `asic/README.md`) |

Quy ước: chỉ làm việc trên nhánh `main`, chạy `make test` trước khi push. Mô phỏng RTL chính thức dùng QuestaSim
(Makefile gọi Questa, Quartus, Vivado trên Windows qua WSL interop). Mỗi testbench in một dòng tổng kết bằng tiếng Anh
(`... RESULT: PASS|FAIL`, `SUMMARY ...`, `TEST PASSED`) để `sim/regress.sh` đọc. Khóa trong `fw/secure_boot/fw_key.h` và
`mbox_key.h` chỉ là khóa thử vì repo công khai.

## Cấu trúc

```text
HRoT_SoC/
├── rtl/            RTL dùng chung cho mô phỏng, FPGA và ASIC (xem rtl/README.md)
│   ├── core/       lõi RV32I 5 tầng, có Zicsr, trap máy, WFI
│   ├── bus/        AXI4-Lite master/slave, cầu AXI→APB, bộ giải mã APB, Firewall
│   ├── periph/     SYSCSR, UART, GPIO, TIMER, WDT, PLIC-lite, Mailbox, SPI, FIFO, cổng clock
│   ├── mem/        Boot ROM, RAM, ROM hai cổng, `SPI_Flash_ROM` (mô hình flash SPI chứa gói App, đặt ngoài `SoC_Top`), IMEM, wrapper SRAM và ROM logic cho ASIC
│   ├── crypto/     lõi SHA-256 và vỏ AXI
│   └── top/        RISCV_Core.v, SoC_Top.v
├── dv/             kiểm chứng (xem dv/README.md)
│   ├── tb/         testbench lõi và toàn SoC, tb/soc/ ngoại vi APB, tb/mem/ bộ nhớ
│   ├── agents/ env/ tests/   môi trường UVM AXI4-Lite, SHA-256 và APB
│   ├── tests/asm/ tests/c/   chương trình tự kiểm cho lõi và SoC (assembly, C)
│   ├── models/     mô hình SRAM macro cho mô phỏng
│   └── sw/         mkhex.py: firmware thử viết tay cho SoC_Top_tb và FPGA
├── fw/             firmware (xem docs/guides/Dev_Guide.md)
│   ├── hal/        HAL SHA-256, HMAC, Ascon, driver UART/GPIO/Mailbox/WDT/SPI, khung mailbox, test host (hal/test/)
│   ├── secure_boot/  Secure Boot và dịch vụ mailbox của lõi Secure, khóa thử
│   ├── app/        firmware demo của lõi Main
│   ├── startup/    crt0
│   └── tools/      ký gói App, dựng ảnh Boot ROM, ROM logic
├── vp/             Virtual Platform SystemC/TLM-2.0 (xem vp/README.md)
├── sim/            script Questa, regress.sh, cov.sh, run_vp.sh
├── fpga/           top bọc chân, constraints, script build và báo cáo FPGA (xem fpga/README.md)
├── asic/           top cấp chip ASIC_Top, SDC, luồng Yosys và Cadence (xem asic/README.md)
└── docs/           tài liệu (xem docs/README.md)
```

## Tài liệu nên đọc trước

- [docs/guides/Dev_Guide.md](docs/guides/Dev_Guide.md): phân công, quy ước, cách chạy
- [docs/spec/SoC_Memory_Map.md](docs/spec/SoC_Memory_Map.md): bản đồ địa chỉ và thanh ghi, trình tự khởi động
- [docs/spec/Security_Model.md](docs/spec/Security_Model.md): mô hình bảo mật, yêu cầu và truy vết tới test
- [docs/spec/Mailbox_Ascon_Protocol.md](docs/spec/Mailbox_Ascon_Protocol.md): giao thức mailbox cho Ascon
- [docs/diagrams/](docs/diagrams/README.md): bộ sơ đồ kiến trúc và lưu đồ (draw.io)

## Known limits and open items

- Security limits L1 to L18 are listed in [docs/spec/Security_Model.md](docs/spec/Security_Model.md). The main ones: the HMAC key is a test key kept in the Boot ROM, a power loss resets the boot epoch on the FPGA (nonce reuse, L16 and L18), and there is no glitch or physical attack protection.
- Clock tree skew of the ASIC run is 122 ps, above the 80 ps target (C-02). Timing signoff still passes. This is accepted as a known limit.
- `asic/pnr/run_all.tcl` can end the route with negative setup slack. The 09/12/2026 run needed one manual ECO, see [docs/project/ASIC_Flow.md](docs/project/ASIC_Flow.md).
- The Mailbox buffers hold 32 words. Reduce them to 16 words only if the ASIC area is too large.
- The Secure core sleeps with WFI. Waking the Main core on a UART1 RX interrupt is not done.
- The Host link over a real serial port is not tested. `DE2_Top.v` leaves UART1 unconnected because the board has one RS-232 port.
- Power numbers of the FPGA are PowerPlay estimates, not measurements.
- Task IDs such as P-37 or N-30 in comments and documents refer to the task list of the project, kept in the git history.

Tiến độ và giao diện giữa hai người theo dõi ở Google Sheet "Tiến độ Kiến trúc hai vùng" (link trong `docs/README.md`).
