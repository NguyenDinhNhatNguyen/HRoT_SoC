# Hướng dẫn phát triển — HRoT SoC

> Đọc file này trước khi sửa code. Bộ sơ đồ kiến trúc và lưu đồ (21 trang): `docs/diagrams/`. Mô hình bảo mật và truy vết yêu cầu: `docs/spec/Security_Model.md`. Trạng thái và việc đang chờ: `docs/project/Project_Status.md`. Tiến độ, hạn và giao diện đã chốt (I-xx): [Google Sheet "HRoT_SoC — Tiến độ Đồ án 2"](https://docs.google.com/spreadsheets/d/13jJj9UP1Cxr8ZNFqzQnNTaiulD2_HaKOWAONfCnZnU4/edit) — **nguồn chính thức, đọc bản mới nhất trước khi làm**. Bản đồ địa chỉ/thanh ghi: `docs/spec/SoC_Memory_Map.md` (Nguyên giữ).

## 1. Cấu trúc và phân công

| Thư mục | Nội dung | Phụ trách |
| --- | --- | --- |
| `rtl/core/`, `rtl/top/RISCV_Core.v` | Lõi RV32I 5 tầng (forwarding, load-use stall, flush ở EX, load/store byte/half) | Phát |
| `rtl/bus/`, `rtl/periph/`, `rtl/mem/`, `rtl/crypto/`, `rtl/top/SoC_Top.v` | AXI4-Lite master + interconnect, cầu AXI→APB, SYSCSR (BUS_ERR, Boot Guard), UART, GPIO, TIMER, WDT, PLIC-lite, Mailbox, SHA-256, bộ nhớ (cả IMEM), bus APB thế giới App | Nguyên |
| `dv/tb/` · `dv/tb/soc/` | TB đơn vị, TB lõi (`RISCV_Core_tb`, `RISCV_Core_prog_tb`, `RISCV_Core_hazard_tb`), chỉ TB trực tiếp · `APB_Periph_tb`, `SoC_Top_tb` | Phát (lõi) · Nguyên (IP, SoC) |
| `dv/agents`, `dv/env`, `dv/tests`, `dv/hrot_dv_pkg.sv` | Môi trường UVM AXI4-Lite, SHA-256 và APB. Từ 26/10 (P-10) slave mô hình nằm ở `dv/agents`, các top UVM (`tb_top.sv`, `tb_sha256_top.sv`, `tb_apb_top.sv`) nằm ở `dv/env`. Từ 30/10 (P-17) có agent APB, scoreboard APB và scoreboard SHA-256 dùng golden C qua DPI | Phát |
| `dv/tests/asm/`, `dv/tests/c/` · `dv/sw/mkhex.py` | Chương trình tự kiểm tra cho lõi (`core_isa_test`, `core_trap_test`, `ascon_core_test` bằng C, P-36), chương trình tấn công `soc_attack_app` (P-32) · firmware thử viết tay cho `SoC_Top_tb` | Phát · Nguyên |
| `fw/` | HAL SHA-256, HMAC-SHA256 (`hmac_sha256.h`, P-35), Ascon-AEAD128 bằng phần mềm (`ascon_aead.h`, NIST SP 800-232, P-36), khung mailbox Ascon và hàm gọi phía App (`mbox_proto.h`, I-10), định dạng gói firmware (`fw_image.h`, P-35), driver UART/GPIO (`uart.h`, `gpio.h`, P-11), driver Mailbox (`mailbox.h`, P-16), driver WDT (`wdt.h`), crt0, linker script, Secure Boot (`fw/secure_boot`, P-13), firmware App demo (`fw/app`, P-16), `fw/tools/golden.py`, `fw/tools/rom_image.py` | Phát |
| `vp/` | Virtual Platform SystemC/TLM-2.0 (chạy HAL thật) | Nguyên |
| `fpga/` (`intel/de2`, `xilinx/artix7`, `xilinx/kv260`, `reports`) · `asic/`, `pd/` | Tổng hợp FPGA và báo cáo · luồng ASIC (`asic/`: SDC, `ASIC_Top`, luồng thử Yosys, luồng Genus cho server trường, xem `asic/README.md`) | Nguyên · Phát |

## 2. Giao kèo của `RISCV_Core` với bên ngoài

- `instr_rdata` / `data_rdata` phải hợp lệ **trước cạnh lên kế tiếp** sau khi địa chỉ đổi. Bộ nhớ trong SoC đọc đồng bộ ở **cạnh xuống** (suy ra M4K/BRAM), nên lõi vẫn thấy dữ liệu trong cùng chu kỳ, đổi lại đường đọc chỉ còn nửa chu kỳ (10 ns @ 50 MHz).
- Truy cập qua bus chưa xong thì `bus_stall = 1` (đóng băng toàn pipeline). Trong `SoC_Top`: `bus_stall = (data_we | data_re) & ~resp_valid` (tổ hợp).
- Store: `data_wdata` đã lặp byte/half lên mọi lane, `data_wstrb[3:0]` chọn lane. Load: `data_rdata` là word căn lề, lõi tự dịch và mở rộng dấu/0.
- Truy cập lệch lề không được hỗ trợ (không trap).
- **Zicsr và trap máy (P-09, 26/10):** CSR `mstatus` (MIE, MPIE, MPP đọc 11), `misa` (RV32I), `mie` (MTIE, MEIE), `mip` (MTIP, MEIP, chỉ đọc), `mtvec` (chỉ chế độ direct), `mscratch`, `mepc`, `mcause`, `mtval`, `mvendorid`/`marchid`/`mimpid`/`mhartid` (đọc 0). CSR khác hoặc ghi vào CSR chỉ đọc là lệnh không hợp lệ. Trap: ngắt (`mcause` 0x8000000B / 0x80000007), lệnh không hợp lệ (2), EBREAK (3), ECALL (11), `mtval` = 0. MRET khôi phục MIE từ MPIE. FENCE, FENCE.I chạy như NOP. Từ 01/12 (P-37) WFI giữ cả pipeline ở tầng MEM tới khi có ngắt vừa chờ vừa được bật trong `mie` (không xét `mstatus.MIE`), cổng ra `wfi_sleep` của lõi lên 1 trong lúc chờ. P-38 (01/12): `SoC_Top` dùng nó để dừng clock lõi Secure khi `CORE_CLOCK_GATE = 1` (`ASIC_Top`), firmware Secure ngủ bằng WFI sau khi nhả App và thức dậy nhờ Mailbox hoặc cờ báo trước của WDT. Lúc gửi UART0 nó cũng ngủ: driver UART có hook chờ `uart_set_wait_hook`, firmware Secure cài hook bật ngắt TX_IDLE rồi WFI (mặc định không có hook thì hỏi vòng như cũ). Thức dậy với `mstatus.MIE = 1` thì ngắt được nhận ở lệnh đầu tiên sau WFI không truy cập bộ nhớ (như mọi ngắt), `mepc` trỏ vào lệnh đó. Ngắt không bao giờ nhận trên chính lệnh WFI. Trap xử lý ở tầng MEM: lệnh cũ hơn đã xong, lệnh mới hơn bị hủy. Ngắt chỉ nhận trên lệnh không truy cập bộ nhớ, nên một lệnh load/store không bao giờ bị cắt hay chạy lại. Sau reset `mstatus.MIE = 0` và `mie = 0`, nên firmware cũ chạy như trước.
- **Cổng ngắt (I-01, chốt 25/10, có trong lõi từ P-09):** `irq_timer`, `irq_ext`: đầu vào mức cao, đồng bộ `clk`, giữ mức tới khi nguồn tự xóa (TIMER1: ghi `mtimecmp`, PLIC: claim/complete), lõi không bắt cạnh → `mip.MTIP` (bit 7) / `mip.MEIP` (bit 11), ưu tiên MEI > MTI. Trong `SoC_Top` đã nối từ 27/10 (P-14): Master `irq_timer` nối 0 (bỏ TIMER0 ngày 01/12), `irq_ext` ← PLIC-lite. App `irq_timer` ← TIMER1, `irq_ext` ← UART1 | GPIO1 | Mailbox. Access fault (P-24, có trong lõi từ 04/11): `data_err` mức cao trong chu kỳ truy cập dữ liệu ở MEM kết thúc (`bus_stall` thấp) → trap `mcause` 5 (load) / 7 (store), `mtval` = địa chỉ, load lỗi không ghi thanh ghi. Từ 04/11 (N-37) `SoC_Top` nối `master_data_err` (SLVERR hoặc DECERR của truy cập CPU, không tính lỗi của DMA) vào lõi Master, chương trình thử `mkhex.py` có trap handler quay về sau lệnh lỗi và đếm 7 lỗi cố ý. Lõi App nối từ 01/12 qua bus AXI4-Lite riêng (M2). Firmware Master có trap handler (`crt0.S` → `trap_handler` → `secure_boot_trap()`): khóa App và KEY, LED `0xAF`, in mcause/mepc/mtval, rồi đá WDT mãi.
- **ASIC (R8, chốt trước Tuần 12):** khi Nguyên thêm bộ nhớ đọc cạnh lên, lõi cần tín hiệu chờ ở IF và MEM để chịu 1 chu kỳ trễ. Ở MEM dùng lại `bus_stall`. Ở IF, từ 07/11 lõi có cổng `instr_stall` (I-09, Phát đề xuất và Nguyên đồng ý 07/11): đầu vào mức cao, đồng bộ `clk`, nghĩa là `instr_rdata` chưa hợp lệ trong chu kỳ này. Lõi xử lý như stall load-use: PC và IF/ID giữ, ID/EX nhận bubble, EX/MEM/WB vẫn chạy, redirect (nhánh, nhảy, trap) vẫn được ưu tiên. `SoC_Top` nối 0 cho cả hai lõi vì ROM trên FPGA trả dữ liệu ngay trong chu kỳ. `RISCV_Core_prog_tb` chạy mỗi chương trình thêm một lần với `bus_stall` và `instr_stall` ngẫu nhiên, ROM trả `0xFFFF_FFFF` khi `instr_stall` lên.
- Reset active-high, PC reset = `0x0`. Register file không reset (x1..x31 là X đến khi được ghi).

## 3. Bản đồ bộ nhớ Master (thế giới Secure)

Nguồn chính thức: `docs/spec/SoC_Memory_Map.md`. Tóm tắt:

| Địa chỉ | Vùng | Ghi chú |
| --- | --- | --- |
| `0x0000_0000` 8 KB | Boot ROM | cổng A fetch lệnh (`.text`), cổng B cho `lw` đọc dữ liệu chỉ-đọc (`.rodata`, khóa HMAC). Ghi → `SLVERR`. Nạp `firmware_imem.hex` |
| `0x1000_0000` 8 KB | RAM Master | `firmware_dmem.hex` (`.data`, phải rỗng vì RAM macro của ASIC không nạp sẵn, `ASSERT` trong `linker.ld`), `.bss` + stack |
| `0x4000_0000` | Cầu AXI→APB | SYSCSR `0x4000_0000` (APP_CTRL ở offset 0), UART0 `+0x1000`, `+0x2000` và `+0x3000` trống (`SLVERR`), WDT `+0x4000`, PLIC-lite `+0x5000`, Mailbox `+0x6000`. Từ `+0x7000` trở đi `SLVERR` (Secure DMA và Boot_Verifier đã gỡ 01/12) |
| `0x5000_0000` | SHA-256 | `docs/spec/SHA256_Register_Map.md`, `fw/hal/sha256_regs.h`, 66 chu kỳ START→DONE. Offset `0x100`–`0xFFFF` đọc 0 |
| `0x2000_0000` 4 KB | IMEM | bộ nhớ lệnh của lõi App, lõi Master ghi khi lõi App còn reset, đã nhả thì `SLVERR` |
| `0x2001_0000` 4 KB | Firewall tới RAM App | lõi Master đọc, ghi RAM App khi lõi App còn reset, đã nhả hoặc Boot Guard đang xóa thì `SLVERR`, đọc ra 0 (N-42) |
| `0x2002_0000` 4 KB | SPI (flash) | thanh ghi bộ điều khiển SPI qua Firewall thứ hai, cùng luật. Firmware đọc gói đã ký bằng `spi_flash_read` (N-44, N-53). Lõi App thấy SPI ở `0x4000_4000` sau khi được nhả |
| `0x6000_0000` 4 KB | ROM App, cổng B | chỉ đọc, chứa gói firmware đã ký (P-25), cũng là nội dung flash sau `SPI_Flash_Model`. Ghi → `SLVERR` |
| còn lại | default slave | `DECERR`, không treo bus. Từ 04/11 mỗi bộ nhớ giải mã đúng kích thước của nó: đọc hay ghi ngoài vùng ra `DECERR`, không còn lặp về đầu bộ nhớ |

Lõi là Harvard nhưng Boot ROM có cổng đọc dữ liệu: `lw` từ `0x0000_xxxx` đọc được ROM nên `.rodata` đặt được trong ROM (N-21). Từ 27/10 `linker.ld` đặt `.text` và `.rodata` trong ROM. Từ 01/12 Boot ROM 8 KB, firmware dùng đủ 8 KB, không còn golden hash: gói firmware Normal (`fw/hal/fw_image.h`) mang tag HMAC-SHA256, khóa thử nằm trong `fw/secure_boot/fw_key.h` (P-25). Thế giới App có bản đồ riêng (RAM App 4 KB ở `0x1000_0000`, UART1, GPIO1, TIMER1, Mailbox, SPI ở `0x4000_xxxx`, địa chỉ khác trap từ N-45), xem `docs/spec/SoC_Memory_Map.md`. Lõi App chạy từ IMEM và không đọc được lệnh của nó như dữ liệu, nên `fw/app/app.ld` đặt `.rodata` cùng `.data` vào đầu RAM App: đó là đoạn dữ liệu của gói đã ký (tối đa 1 KB), Secure Boot ghi vào RAM App qua Firewall trước khi nhả (P-25). Header, lệnh, dữ liệu và tag phải vừa flash 4 KB (`app.ld` và `rom_image.py` báo lỗi khi build).

## 4. Chạy kiểm tra

**Quy ước (I-07):** chỉ commit trên `main`, chạy trong WSL, mô phỏng bằng QuestaSim, `make test` PASS trước khi push. WSL cần `make`, `gcc`, `python3` (`sudo apt install build-essential python3`), toolchain `riscv64-unknown-elf-*` cho `make fw`, SystemC cho `make vp`.

| Lệnh (thư mục gốc repo) | Việc |
| --- | --- |
| `make test` | Regression toàn bộ (`sim/regress.sh`): 11 TB đơn vị, chương trình ISA, `RISCV_Core_tb`, hazard, UVM (full + reset giữa giao dịch, SHA-256, APB), HAL host, APB, wrapper SRAM, IMEM, SoC secure boot (firmware hợp lệ và firmware bị sửa `+TAMPER`), firmware thật của hai lõi, ngắt, access fault, `ASIC_Top_tb` (bộ đồng bộ reset của top ASIC, từ 11/11), VP. Log ở `build/logs/`. Bước bị SKIP (thiếu gcc hoặc toolchain) làm regression FAIL, `ALLOW_SKIP=1 make test` để chấp nhận. `SEED=<n> make test` đổi seed của các test UVM ngẫu nhiên |
| `make cov` | Coverage (P-19, `sim/cov.sh`): test lõi, SHA-256 và APB trên Questa với code coverage (`+cover`) và covergroup (`+define+HROT_COV`), gộp UCDB, báo cáo ở `build/cov/` (`summary.txt`, `cvg.txt`, `code.txt`, `html/`). Mã 0 khi mọi lần chạy PASS và đạt mục tiêu của test plan SHA-256 mục 6. Không nằm trong `make test` |
| `make sim-unit` | 11 TB đơn vị (`sim/run_unit.do`), mỗi TB in `SUMMARY <TÊN>: PASS = x \| FAIL = y` |
| `make sim-core TB=<tb>` | `RISCV_Core_prog_tb` (mặc định, chạy `core_isa_test`, `core_trap_test` và `ascon_core_test`, in số chu kỳ ở mỗi lần ghi vào `MARK` `0x3E4`) \| `RISCV_Core_tb` \| `RISCV_Core_hazard_tb` |
| `make sim-uvm TEST=<test> SEED=<n>` | UVM: `base_test` \| `axi4_lite_wstrb_test` \| `axi4_lite_rand_test` \| `axi4_lite_full_test`, thêm `+RESET_AT_NS=<t>` qua `PLUSARGS` trong `run_uvm.do`. SHA-256 thật: `set DUT sha256` (test `sha256_*`). Ngoại vi APB thật: `set DUT apb` (test `apb_reg_test`, `apb_periph_test`, `apb_full_test`) |
| `make sim-ip` / `make sim-soc` / `make vp` | APB (SYSCSR, GPIO, UART, TIMER, WDT, PLIC-lite, Mailbox) / toàn SoC (thêm tham số `set PLUSARGS +TAMPER` trong `sim/run_soc.do` để chạy firmware bị sửa) / Virtual Platform |
| `make fw` | `fw/build/firmware_imem.hex` (Boot ROM 8 KB), `firmware_dmem.hex`, `app_firmware.hex` và `app_firmware.bin` (ROM App 4 KB chứa gói đã ký: header, lệnh, tag HMAC, phiên bản lấy từ biến CMake `APP_VERSION`, P-25), `.dis`, `.map`. Ngưỡng phiên bản của firmware Secure là biến CMake `FW_MIN_VERSION` (mặc định 1). Đổi `fw/secure_boot/fw_key.h` thì gói App tự ký lại |
| `make -C fw/hal/test test` · `crosscheck` · `rv32` | Driver UART/GPIO/Mailbox, Secure Boot (`sb_host_test`), HMAC (`hmac_host_test`), Ascon (`ascon_host_test`, 12 vector KAT chính thức), giao thức mailbox (`mbox_host_test`), bước ký gói và ảnh Boot ROM (`rom_image_test.py`) rồi HAL SHA-256 trên host · so với `sha256sum` · build rv32i cả HAL và các driver |
| `vsim -c -do "set TB SoC_Fw_tb; do run_fw.do"` (trong `sim/`) | Firmware Secure Boot thật trên toàn SoC (cần `make fw` trước), thêm `set PLUSARGS +TAMPER` để chạy firmware bị sửa lệnh, `+HEADER` để sửa phiên bản trong header mà giữ tag (P-25), `+ROLLBACK` để nạp gói cũ ký đúng nhưng phiên bản 0, `+BADLEN` để đặt độ dài trong header vượt flash (P-32). `set TB SoC_Attack_tb` chạy firmware App bị chiếm tấn công vùng Secure: địa chỉ Secure, cửa sổ Firewall và SPI, lưu lượng Mailbox xấu vào dịch vụ Ascon (P-32). `set TB SoC_Irq_tb` chạy test ngắt hai lõi (P-14). `set TB SoC_App_tb` chạy firmware thật của cả hai lõi với gói App do build ký (P-16, P-25), có `+TAMPER` và `+TAMPERDATA` |
| Tạo lại hex test lõi | lệnh ở đầu `dv/tests/asm/core_isa_test.S`, `core_trap_test.S` (test trap cần `-march=rv32i_zicsr_zifencei` từ P-19 vì có FENCE.I), `soc_attack_app.S` và `dv/tests/c/ascon_core_test.c` (cần `-fno-reorder-functions` để `_start` nằm ở địa chỉ 0) |
| `make de2` / `make xilinx PART=<part>` / `make kv260` | Quartus / Vivado (Artix-7 thử) / Vivado (KV260), kết quả ở `fpga/<hãng>/<kit>/build/`, báo cáo đã lưu ở `fpga/reports/` |

Từ P-22 (26/10), `regress.sh` chạy mỗi TB đơn vị bằng một `vsim` riêng và cho mọi `vsim` đọc stdin từ `/dev/null`, nên `make test` không còn đứng chờ ở dấu nhắc `VSIM(paused)>`. `sim/run_vp.sh` nhận cả SystemC 2.3.3 (`lib-linux64/`) lẫn 2.3.4 (`lib/`) qua biến `SYSTEMC_HOME`.

**Ngoài Questa (công cụ mã nguồn mở, image docker `hpretl/iic-osic-tools`):** công cụ ở `/foss/tools/<tool>/bin`, iverilog cần `LD_LIBRARY_PATH=/foss/tools/iverilog/lib`. UVM trên Verilator cần thư viện `chipsalliance/uvm-verilator` và **z3 trong PATH** (thiếu z3 thì mọi `randomize()` thất bại), build mất khoảng 8 phút. Từ P-17 mọi build UVM phải có thêm `dv/agents/apb_if.sv` và `dv/env/sha256_ref_dpi.c` trên dòng lệnh (Questa: `run_uvm.do` đã có). **Máy WSL dễ lag: chạy job nặng với `docker run --cpus=2 --memory=4g` và `nice -n 19`.**

## 5. Quy ước code

- RTL/TB Verilog: comment và chuỗi in ra bằng tiếng Anh (từ 25/10/2026, toàn bộ file RTL core, DV và firmware của Phát đã chuyển sang ngày 25/10). Mỗi file có `` `timescale 1ns / 1ps ``, kết thúc bằng newline, xuống dòng LF.
- TB tự kiểm tra, in một dòng `SUMMARY <TÊN>: PASS = x | FAIL = y` (hoặc `<tb> RESULT: PASS|FAIL`) và gọi `$finish`. `regress.sh` dựa vào dòng này.
- `*.svh` chỉ được `` `include `` vào `hrot_dv_pkg.sv`, không biên dịch riêng.
- Assertion của lõi (P-19): `dv/tb/RISCV_Core_sva.sv` có 11 assertion về cổng dữ liệu, fetch và trap, bind vào mọi `RISCV_Core` qua module `RISCV_Core_sva_bind`. `sim/run_rtl.do` và `sim/run_fw.do` biên dịch file này và đưa `work.RISCV_Core_sva_bind` làm top thứ hai của `vsim` (Questa 10.2c không elaborate `bind` để ở compilation unit). Chỉ chạy trên Questa. Assertion FAIL in `** Error`, nên `make test` tính là FAIL.
- RTL reset active-high, còn interface UVM `axi4_lite_if` và `apb_if` reset active-low (`rst_n`).
- Firmware: C11 freestanding, rv32i (không M), không libc, nhân/chia lấy từ libgcc, build `-Os` (từ 27/10) và `-flto` để vừa Boot ROM 8 KB (firmware Secure 7.444 byte ngày 02/12). Địa chỉ ngoại vi lấy theo `docs/spec/SoC_Memory_Map.md` (I-02).
- Sau mỗi lần đổi RTL phải chạy lại `make de2`: bộ nhớ DE2 phải còn 135.168 bit và `RISCV_Core:master_core` phải có trong báo cáo map. Mô phỏng không bắt được lỗi Quartus bỏ cả lõi khi một ROM có cổng đọc thứ ba (04/11, xem `docs/project/FPGA_Results.md`).
- Đổi bản đồ địa chỉ hay giao diện giữa hai người: cập nhật mục "Mốc & Giao diện" trong sheet và báo trước.
- Viết comment, tài liệu: không dùng dấu `;` trong câu, bảng Markdown dùng dòng phân cách `| --- | --- |`.
- Mỗi dòng code chỉ một lệnh kết thúc bằng `;`. Lệnh sau `if`, `else`, `else if`, `for`, `while` và sau nhãn `case` (kể cả `default:`) xuống dòng mới, thụt vào một mức (4 dấu cách). Trong C/C++, khối `{ ... }` có từ hai lệnh trở lên phải viết trên nhiều dòng. Riêng hàm một lệnh như `{ return x; }` được giữ trên một dòng.
