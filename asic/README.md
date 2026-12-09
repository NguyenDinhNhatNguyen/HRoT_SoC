# asic/

Điểm xuất phát cho luồng ASIC (Genus, Innovus) của Phát (P-20, P-21).

| File | Nội dung |
| --- | --- |
| `SoC_Top.sdc` | Khung SDC cho `SoC_Top`: một clock `clk`, false path cho các đầu vào bất đồng bộ, `set_output_delay` cho đầu ra |
| `ASIC_Top.v`, `ASIC_Top.sdc` | Top cấp chip bọc `SoC_Top` (Phát, 09/11): bộ đồng bộ reset bật bất đồng bộ, nhả đồng bộ 2 flop từ chân `rst_pad_n`, như `DE2_Top` làm trên FPGA. SDC đi kèm tính giờ `reset_system` bên trong (đã qua bộ đồng bộ), từ 12/11 theo tỉ lệ của Lab 01 và chỉ cần biến `CLK_PERIOD_NS`. Test: `dv/tb/ASIC_Top_tb.sv` (`set TB ASIC_Top_tb; do run_fw.do`), nằm trong `make test` từ 11/11 |
| `run_yosys.sh`, `yosys/` | Chạy thử Yosys + NanGate45 cho `SoC_Top` trong docker để lấy số sơ bộ (`make asic-yosys`). Bộ nhớ là black box (`yosys/mem_bb.v`) |
| `genus/` | Luồng Genus cho `ASIC_Top` với GPDK45, chỉ chạy trên server trường (`make asic-genus`, Phát, 12/11). `sweep.sh` quét chu kỳ, `save.sh` chép report của Genus, lượt quét và GLS. Xem mục "Chạy Genus trên server trường" |
| `gls/`, `macro_info.sh` | Mô phỏng mức cổng bằng Xcelium (`make asic-gls`), đọc thông số macro SRAM (`make asic-macro-info`) (Phát, 13/11, chạy trên server từ 18/11). Từ 16/11 `gls/run.sh` nhận cả netlist `SRAM=1 ROM=1` |
| `rtl/mem/RAM_Macro_*.v`, `dv/models/sram_macro_model.v` | Wrapper SRAM trên macro `sram_2k_macro` (Nguyên, 16/11, phase 1): lúc đầu hai RAM 4 KB, từ 01/12 RAM Master 8 KB (2 macro), RAM App 4 KB và IMEM 4 KB, tổng 4 macro. Bật bằng `make asic-genus SRAM=1 ROM=1` và `make asic-lec SRAM=1 ROM=1`, mặc định tắt. Mô hình macro chỉ để mô phỏng (`make sim-ram`, `make test`). ROM là logic sinh từ file hex (`make rom-images`, `rtl/mem/ROM_Logic.v`, bật bằng `ROM=1`), Phase 2, 16/11. Từ M7 chỉ còn Boot ROM trên chip (16 KB từ M9), ROM App là flash ngoài chip. Chi tiết ở `docs/project/ASIC_Flow.md` |
| `lec/`, `pnr/`, `sta/`, `save_reports.sh` | Script nháp cho LEC (Conformal), Innovus và Tempus (Nguyên, 15/11), dựa trên flow đã chạy của RV32i-SoC, đã chạy trên HRoT_SoC ngày 18/11, 25/11 và 04/12. Các bước, cổng nghiệm thu và việc còn lại ở `docs/project/ASIC_Flow.md` |

`SoC_Top.sdc` không ghi sẵn chu kỳ clock và độ trễ I/O: phải đặt hai biến `CLK_PERIOD_NS` và `IO_DELAY_NS` trước khi `source`, nếu thiếu thì SDC báo lỗi. Cổng lấy từ `rtl/top/SoC_Top.v`. Luồng Genus và Innovus dùng `ASIC_Top.sdc`, chỉ cần `CLK_PERIOD_NS` (`synth.tcl` đặt từ biến `PERIOD`), độ trễ vào ra theo tỉ lệ chu kỳ của Lab 01 (vào 24%, ra 20%, xem mục "Chạy Genus trên server trường"). Chu kỳ chốt là 11 ns: quét 12 tới 6 ns ngày 18/11 rồi chọn theo quy tắc chừa 10%, dùng cho các lần chạy 25/11, 04/12 và 09/12 (P-33). Giá trị đề xuất ban đầu 20 ns (09/11) chỉ để chạy thử lần đầu. Các đầu vào được coi là bất đồng bộ theo ràng buộc FPGA (`fpga/intel/de2/constraints.sdc`), cần kiểm lại khi có vòng pad của ASIC, nhất là `reset_system` (top FPGA đồng bộ nó trước khi vào `SoC_Top`).

Số đo FPGA để so sánh nằm ở `docs/project/PPA_FPGA.md`.

## Quy tắc khi chạy luồng ASIC

Repo này công khai, nên file của PDK GPDK45 và mọi file dựng từ nó (`.gds`, `.spef`, netlist) không bao giờ được lên repo.

| Quy tắc | Chi tiết |
| --- | --- |
| Chỉ commit report văn bản | Report timing, diện tích, DRC dạng `.rpt` hoặc `.txt` |
| Không commit file dựng từ PDK | Thư viện cell (`.lib`, `.lef`, `.tf`, `.captbl`), netlist, `.spef`, `.sdf`, `.gds`, `.def`. `.gitignore` chặn các đuôi này trong toàn repo, cùng thư mục `PDK_GPDK45/` (từ 12/11). Không dùng `git add -f` |
| Thư viện GPDK45 chỉ ở server trường | Không chép về máy cá nhân hay repo. Đường dẫn đặt bằng biến `PDK_DIR` (mặc định `~/PDK_GPDK45`) |
| Genus, Innovus, Tempus chỉ chạy trên server trường | Docker `hpretl/iic-osic-tools` trên máy Nguyên là bộ công cụ mã nguồn mở (Yosys, OpenROAD, OpenSTA), không có các công cụ Cadence |
| Số từ Yosys với NanGate45 chỉ là sơ bộ | Ghi rõ là Yosys, thư viện mở, không dùng thay số Genus trong báo cáo chính thức |

## Số sơ bộ Yosys + NanGate45 (07/11/2026)

Chạy bằng `make asic-yosys` trong WSL, cần container `hpretl/iic-osic-tools` đang chạy (Yosys 0.70, OpenSTA 3.1.0). Thư viện NanGate45 đặt ở `~/eda/designs/nangate45/` (kiểm sha256, không chép vào repo). Kết quả văn bản nằm ở `asic/out_yosys/` (bị `.gitignore`).

| Chỉ số | Giá trị |
| --- | --- |
| Số cell (gồm flip-flop và 4 black box) | 41.060 |
| Diện tích logic (không gồm bộ nhớ) | 72.012 µm² |
| Flip-flop | 7.004 (`DFF_X1` 6.386, `DFFR_X1` 618) |
| Bộ nhớ (black box) | 4 khối 4 KB, tổng 16 KB, không có diện tích |
| Đường flop sang flop chậm nhất | 4,022 ns chu kỳ tối thiểu, F_max 249 MHz (clock 20 ns, slack +15,978 ns) |
| Vào sang flop, flop ra | 0,114 ns, 3,739 ns |

Hai lần chạy liên tiếp cho cùng diện tích và số flop.

Đường chậm nhất bắt đầu từ một flop reset nội bộ có fanout 893 và độ dốc 1,43 ns, nghĩa là cây reset chưa được buffer. Genus và Innovus sẽ buffer cây này (`ASIC_Top.sdc` có `set_max_fanout` cho việc đó), nên F_max thật có thể cao hơn. Đường reset thuộc loại recovery cũng đo ra slack +17,505 ns, không vi phạm.

Giới hạn, chỉ là xu hướng:

- NanGate45 là thư viện mở, không phải GPDK45, và Yosys khác Genus.
- Bộ nhớ là black box: không có diện tích bộ nhớ, đường đi qua bộ nhớ không được tính giờ, `Data_Memory` mất 32 cổng AND của `MemRead`. Diện tích ASIC thật phải cộng macro SRAM.
- SDC tối thiểu: độ trễ I/O bằng 0, không có `set_max_transition` hay `set_max_fanout`, không đặt dây, clock lý tưởng.
- 7.004 flip-flop nhiều hơn 4.925 thanh ghi của Quartus trên DE2. Phần lớn là file thanh ghi: một `Register_File` ra 1.024 flip-flop trong Yosys (đo riêng, `$_DFFE_PP_`), hai lõi là 2.048. Quartus đưa file thanh ghi vào M4K, nên bộ nhớ DE2 là 135.168 bit = 131.072 bit của 4 bộ nhớ cộng 4.096 bit (2 lõi, mỗi lõi 2 bản cho 2 cổng đọc). Chênh 7.004 − 4.925 = 2.079. Phần 31 flip-flop còn lại là do so khác điều kiện (Phát kiểm 09/11): Quartus tổng hợp `DE2_Top`, nơi `gpio1_i[7:6]` nối 0 và `uart1_rx` nối 1 nên các flop đồng bộ và flop phía sau thành hằng rồi bị bỏ, còn số Yosys ở trên là `SoC_Top` để chân tự do. Tổng hợp `DE2_Top` bằng Yosys cho 6.921 flip-flop, trừ 2.048 của file thanh ghi còn 4.873, ít hơn Quartus 52 (khoảng 1%), do hai công cụ gộp và nhân bản thanh ghi khác nhau.
- Yosys báo `check` không có vòng tổ hợp, không có chân nhiều driver hay chân không driver (0 vấn đề), không suy ra latch, và chỉ một cảnh báo: bộ nhớ `W` của SHA-256 (16 × 32 bit) thành thanh ghi.
- Không kiểm tương đương netlist với RTL. Tên flip-flop mất sau tổng hợp nên so sánh tự động không khớp được, và netlist cần mô hình hành vi của cell NanGate45 để mô phỏng. Việc này để cho LEC (Conformal) trên server trường.

## Macro SRAM của trường

Chân của `sram_2k_macro`: `CLK`, `CEN`, `WEN`, `A[9:0]`, `D[31:0]`, `Q[31:0]`. Một cổng địa chỉ, nghĩa là bộ nhớ một cổng đọc ghi (1RW) sâu 1.024 từ 32 bit (4 KB). 16 KB là 4 macro.

| Bộ nhớ của `SoC_Top` | Cổng cần | Ghép với macro |
| --- | --- | --- |
| `master_ram`, `app_ram` (`Data_Memory`) | 1 cổng đọc ghi, có `wstrb` | Vừa một macro, cần wrapper cho byte enable (macro không có chân tương ứng) |
| `boot_rom` (`Dual_Port_ROM`) | 2 cổng đọc cùng lúc (A: lấy lệnh, B: AXI). ROM App không còn trong chip từ 02/12 (M7): nó là flash ngoài chip, nối qua 4 chân SPI (`spi_sck`, `spi_cs_n`, `spi_mosi`, `spi_miso`), testbench có `SPI_Flash_ROM` | Một macro chỉ có một cổng nên cần hai macro chứa cùng nội dung, hoặc chia thời gian truy cập (đổi thiết kế) |

Chưa biết diện tích, thời gian truy cập và lớp kim loại chắn của macro: các số này nằm ở `.lib`, `.lef` trên server. Macro cho `Q` ra ở chu kỳ sau, khác bộ nhớ đọc cạnh xuống hiện tại. Phát xác nhận 09/11: lõi đã chịu được trễ này theo I-09, không phải sửa thêm. Ở cổng lệnh uncore giữ `instr_stall = 1` trong chu kỳ chờ `Q`, ở cổng dữ liệu giữ `bus_stall = 1`. Phần còn lại thuộc uncore: wrapper byte enable cho RAM, và với ROM hai cổng thì chọn hai macro cùng nội dung hoặc một macro chia thời gian (lõi chờ bằng `instr_stall` khi cổng AXI đang đọc, Boot_Verifier đã gỡ 01/12).

## Chạy Genus trên server trường (P-20)

Soạn 12/11/2026 cho riêng HRoT_SoC (top `ASIC_Top`, SDC `ASIC_Top.sdc`, kết quả trong `asic/`). Server trường, Genus 21.10, PDK ở `~/PDK_GPDK45`. Chạy lần đầu trên server ngày 12/11/2026, kết quả ở mục "Kết quả Genus" bên dưới.

| File | Nội dung |
| --- | --- |
| `genus/config.tcl` | Đường dẫn PDK. Mặc định `~/PDK_GPDK45`, đổi bằng biến môi trường `PDK_DIR`. Cấm `BUFX2`, `CLKBUFX2` (cell cao gấp đôi) |
| `genus/synth.tcl` | Tổng hợp `ASIC_Top`: kiểm trước tổng hợp, `syn_generic`, `syn_map`, `syn_opt` (effort medium), report. Cấm scan flop (`SDFF*`, `SEDFF*`, `SMDFF*`), giữ mọi flop để LEC khớp 1:1, `ideal_seq_async_pins false` để buffer cây reset |
| `ASIC_Top.sdc` | Ràng buộc dùng chung cho Genus, Innovus, Tempus |

Điều kiện (tỉ lệ theo Lab 01):

| Mục | Giá trị |
| --- | --- |
| Clock | `PERIOD` (mặc định 11 ns từ 18/11, trước đó 20 ns), duty 50% |
| Clock uncertainty, transition | Setup 0,15 ns, hold 0,08 ns, transition 0,08 ns |
| Input delay | Max 24% chu kỳ, min 0,3 ns cho `uart*_rx`, `gpio*_i`. `rst_pad_n` và `boot_strap` là false path, input delay 0 |
| Output delay | Max 20% chu kỳ, min 0,2 ns |
| Input transition, output load | 0,1 ns, 0,05 pF |
| Design rule | `set_max_transition 0.5`, `set_max_fanout 32` |
| Clock gating | Bật mặc định (`CG=1`, `lp_clock_gating_min_flops 4`). `CG=0` cho bản so sánh |
| Thư viện | `slow_vdd1v0_basiccells.lib` (corner setup). Genus chỉ kiểm setup, hold và recovery, removal để cho Tempus |

Mặc định các bộ nhớ là black box (không đọc `rtl/mem`): 4 ở lần chạy 12/11, 3 từ M7 (`master_ram`, `app_ram`, `boot_rom`, ROM App thành flash ngoài chip). Từ 16/11 có wrapper SRAM cho hai RAM và ROM logic cho hai ROM (Nguyên, `dbbefa9`, `5dbb80c`): `make asic-genus SRAM=1 ROM=1` đọc thêm `sram_2k_macro.lib`, không còn black box, và `synth.tcl` kiểm đúng số instance `sram_2k_macro` (2 lúc đó, 4 từ 01/12: Secure RAM 8 KB thành 2 macro, thêm IMEM N-46). Cách này đã chạy trên server từ 18/11.

Các bước trong MobaXterm (SSH vào server):

```bash
git clone https://github.com/NguyenDinhNhatNguyen/HRoT_SoC.git ~/HRoT_SoC   # lần đầu
cd ~/HRoT_SoC && git pull --rebase origin main                              # các lần sau, không merge
which genus && ls ~/PDK_GPDK45/lib/slow_vdd1v0_basiccells.lib               # kiểm tool và PDK
make asic-genus > genus_run.txt 2>&1 &                                      # chạy nền
grep -E 'Genus done|ERROR|WARNING' genus_run.txt                            # xem tiến độ
```

| Lệnh | Làm gì | Kết quả |
| --- | --- | --- |
| `make asic-genus` | Genus, có clock gating, 20 ns | `asic/out_genus/` (netlist, SDC, SDF, `reports/`), log ở `asic/run_genus/genus.log` |
| `make asic-genus PERIOD=10` | Đổi chu kỳ, độ trễ vào ra đổi theo | Như trên, ghi đè |
| `make asic-genus CG=0` | Không clock gating, để so công suất | Như trên, ghi đè. Bản so sánh có sẵn trong lượt quét |
| `make asic-genus SRAM=1 ROM=1` | Các RAM trên macro `sram_2k_macro`, Boot ROM là logic. Cần `make rom-images` trước (3 file hex trong `fw/build/`, `python3`). `SRAM=1` hoặc `ROM=1` riêng lẻ cũng chạy được | Như trên, ghi đè. `summary.txt` phải ra `memories_black_box=0`, `macros=4` (2 trước 01/12). Chạy trên server từ 18/11 |
| `make asic-genus MEM_BB=stub` | Thử khai hướng chân cho 3 bộ nhớ bằng `yosys/mem_bb.v` | Chỉ nhận nếu `summary.txt` vẫn ra `flops=7069` và `assigns=0`. Chưa chạy thật |
| `make asic-genus-sweep` | Quét 20, 12, 10, 8, 7, 6 ns rồi một lần `CG=0` ở 20 ns, lần lượt từng lần (khoảng 70 phút). Đổi danh sách: `PERIODS="10 9 8"`. Thêm `SRAM=1 ROM=1` thì quét netlist không còn black box, tên lần chạy có đuôi `_sram_rom` nên không ghi đè lượt quét trước | `asic/out_sweep/<lần chạy>/`, bảng ở `asic/out_sweep/summary.md` (hoặc `summary_sram_rom.md`) |
| `make asic-lec` | Conformal so RTL với netlist (`lec/run_lec.sh` của Nguyên), bộ nhớ là black box ở cả hai phía. `DRY_RUN=1` chỉ sinh dofile. Netlist `SRAM=1 ROM=1` thì chạy `make asic-lec SRAM=1 ROM=1` | `asic/out_lec/lec.txt`, report ở `asic/out_lec/reports/`. Lưu bằng `make asic-lec-save` |
| `make asic-gls` | Xcelium chạy `ASIC_Top_tb` trên netlist (`gls/run.sh`), không SDF. Bộ nhớ còn là black box thì dùng mô hình RTL và cần 3 file hex của `make fw` trong `fw/build/` (build ở nhà, chép lên bằng SFTP). Netlist `SRAM=1 ROM=1` thì script tự nhận ra, dùng mô hình macro của trường (`~/PDK_GPDK45/lib/sram_2k_macro.v`, đổi bằng `GLS_MACRO`), không thấy thì dùng mô hình của nhóm và ghi rõ ở dòng đầu `gls_summary.txt` | `asic/out_gls/xrun.log`, tóm tắt ở `gls_summary.txt` |
| `make asic-lec G2G=1` | Netlist Genus (golden) so với netlist Innovus sau route `asic/out_innovus/ASIC_Top_pnr.v` (revised), `sram_2k_macro` là black box ở hai phía. Chạy 04/12: PASS | `asic/out_lec_pnr/lec.txt`, report ở `asic/out_lec_pnr/reports/` |
| `make asic-gls SDF=asic/out_innovus/ASIC_Top.sdf` | GLS trên netlist sau route có trễ: tự lấy `ASIC_Top_pnr.v`, gắn SDF (góc slow, `MAXIMUM`), bật timing check, clock 11 ns (`GLS_HALF=5.5`), `ASIC_Top_tb` kiểm sau cạnh 3 ns. Model cell mặc định là bản có timing của thư viện đầy đủ (`GSCLIB_DIR`, đổi bằng `GLS_LIB`). `SAIF=1` ghi hoạt động chuyển mạch cho `make asic-power` bằng `dumpsaif`, nên chạy riêng không SDF trên `NETLIST=asic/out_innovus/ASIC_Top_pnr.v` (vẫn ở 11 ns, ghi vào `asic/out_gls`). `TCHECKS=0` tắt timing check, chỉ để tìm nguyên nhân lỗi. Chạy 04/12: PASS, 0 vi phạm | `asic/out_gls_sdf/xrun.log`, `gls_summary.txt` (thêm số thông báo SDF và số vi phạm timing), `ASIC_Top.saif` |
| `make asic-power` | Bước 10: công suất sau layout bằng Voltus trong Innovus (`pnr/power.tcl`), đọc database `asic/run_innovus/DBS` và SPEF. Một lượt vectorless (đầu vào chuyển mạch 0,2 mỗi chu kỳ 11 ns, đổi bằng `ACT`, `PERIOD`) và một lượt theo SAIF của GLS nếu có. IR drop chưa có. Chạy 04/12: 2,625 mW vectorless, 1,539 mW theo SAIF | `asic/out_power/vectorless/`, `asic/out_power/saif/` (`power.rpt`, `power_hier.rpt`), các bước ở `steps.txt` |
| `make asic-macro-info` | In kích thước, chân, diện tích của macro `sram_2k_macro` | `asic/reports/sram_macro_info.txt`, thời gian truy cập chỉ in ra màn hình |
| `make asic-genus-save` | Chép report văn bản của Genus, lượt quét, GLS vào `asic/reports/` (`genus/`, `genus_sweep/`). Bỏ `gates.rpt`, đổi tên máy thành `server` | Commit thư mục này. Netlist, SDF ở lại `asic/out_*` (bị `.gitignore`) |

PDK ở chỗ khác thì `export PDK_DIR=<đường dẫn>` trước khi chạy.

Tiêu chí nghiệm thu, report trong `asic/out_genus/reports/`:

| Report | Đạt khi |
| --- | --- |
| `audit/pre_syn_unresolved.rpt` | Chỉ 3 instance chưa phân giải: `master_ram`, `app_ram`, `boot_rom` (black box). Ngoài 3 cái này là lỗi (từ 02/12 không còn `app_rom`, xem M7) |
| `audit/pre_syn_design_lint.rpt` | 0 latch, 0 loop, 0 multi-driven |
| `audit/pre_syn_timing_intent.rpt` | 0 unconstrained endpoint, trừ chân của 3 black box |
| `audit/post_syn_design_lint.rpt` | 0 floating input, không còn assign |
| `synthesis/timing.rpt`, `summary.txt` (`wns_ps`) | Slack >= 0 ở 20 ns |
| `synthesis/design_rules.rpt` | 0 max_transition, 0 max_capacitance, 0 max_fanout (cây reset đã buffer) |
| `synthesis/clock_gating.rpt` (bản `CG=1`) | Đa số flop được gate |
| `synthesis/power.rpt` | So hai bản `CG=0` và `CG=1` |
| `summary.txt` | `memories_black_box=3` (4 trước M7), `scan_flops=0`, `latches=0` |

Lưu ý về Genus trên server: Genus đọc Verilog-2001 nên không khai báo `localparam` trong `generate` (RTL hiện tại không có). Genus không ghi đè log mà tạo `genus.log1`, `genus.log2` (`make` đã xoá log cũ). Không dùng `git add -f`.

Giới hạn của lần chạy mặc định: bộ nhớ là black box nên report không có diện tích bộ nhớ và đường đi qua bộ nhớ không được tính giờ, giống lần chạy Yosys. Số đầy đủ lấy từ lần chạy `SRAM=1 ROM=1` (wrapper có từ 16/11, chạy trên server từ 18/11). Ở lần chạy đó `.lib` của macro chỉ có góc typical còn cell chuẩn ở góc slow, nên timing qua macro lạc quan hơn thực tế.

## Thứ tự chạy P-33 (soạn 04/12/2026)

Đã chạy đủ ngày 04/12/2026, kết quả ở mục "Kết quả buổi chạy 04/12/2026 (P-33)". Chạy lại ngày 09/12/2026 với Boot ROM 16 KB và gói hex `hrot_fw_hex_0912`, xem mục "Kết quả buổi chạy lại 09/12/2026". Lần chạy lại dùng các lệnh của bảng dưới, trừ bước 10: GLS có SDF chạy không kèm `SAIF=1`, SAIF lấy từ một lượt trễ 0 riêng (`SAIF=1 NETLIST=asic/out_innovus/ASIC_Top_pnr.v make asic-gls`, khoảng 1 giờ).

Chạy lại toàn luồng trên RTL sau M7 và các sửa ngày 03/12 (commit `223976a`), rồi làm ba bước còn thiếu: LEC sau route, GLS có SDF, công suất. Netlist `SRAM=1 ROM=1` giờ có 4 macro (RAM Secure 2, RAM App 1, IMEM 1) và 4 chân SPI, ROM App đã ra khỏi chip. Ba script mới chỉ chạy thử khô ở nhà (lệnh `xrun`, `lec`, Innovus giả), chưa chạy với công cụ Cadence. Lệnh dài chạy bằng `nohup ... < /dev/null &`, theo dõi bằng `ps`, không chạy hai Genus hoặc hai Innovus cùng lúc.

| Bước | Lệnh | Thời gian | Đạt khi |
| --- | --- | --- | --- |
| 1 | `cd ~/HRoT_SoC && git pull --rebase origin main && git log --oneline -1` | 2 phút | Thấy commit mới nhất của GitHub |
| 2 | Chép 4 file ở `D:\Downloads\hrot_fw_hex_0412` lên server: 3 file hex vào `fw/build/`, `rom_images.v` vào `build/rom/`. Kiểm bằng `sha256sum -c SHA256SUMS.txt` trước khi chia vào hai thư mục | 5 phút | 4 file `OK` |
| 3 | `nohup make asic-genus SRAM=1 ROM=1 > genus_p33.txt 2>&1 < /dev/null &` | 20 phút | `period_ns=11.0`, `macros=4`, `memories_black_box=0`, `assigns=0`, `scan_flops=0`, `wns_ps` dương. Ghi diện tích, so với 85.597 µm² ngày 25/11. Yosys ở nhà (04/12) cho logic tăng khoảng 25% so với 07/11, riêng Mailbox khoảng 19% tổng |
| 4 | Xem clock gating: `grep -i -E "TLAT\|ICG\|latch" asic/out_genus/reports/*.rpt \| head` | 5 phút | Clock lõi Secure đi qua cell ICG của thư viện, hoặc ghi lại cell Genus dùng cho `Clock_Gate.v` (latch và AND) |
| 5 | `nohup make asic-lec SRAM=1 ROM=1 > lec_p33.txt 2>&1 < /dev/null &`, xong thì `nohup make asic-gls > gls_p33.txt 2>&1 < /dev/null &` | 30 phút | LEC 0 non-equivalent, 0 abort, black box chỉ `sram_2k_macro`. GLS `ASIC_Top_tb RESULT: PASS`, dòng đầu 0 black box, 4 macro |
| 6 | `nohup make asic-sta > sta_pre.txt 2>&1 < /dev/null &` | 10 phút | Setup dương. Xem 4 chân SPI không nằm trên đường găng |
| 7 | `nohup make asic-innovus > innovus_p33.txt 2>&1 < /dev/null &` | 1 tới 3 giờ | Như bước 6 của bảng 18/11 dưới đây. Lần đầu đặt 4 macro, xem `pd_checks.rpt` (mật độ ngoài macro 50 tới 70%) và skew |
| 8 | `nohup make asic-sta SPEF=$PWD/asic/out_innovus/ASIC_Top.spef NETLIST=$PWD/asic/out_innovus/ASIC_Top_pnr.v > sta_spef.txt 2>&1 < /dev/null &` | 15 phút | Setup, hold, recovery, removal đều không âm, có clock gating check |
| 9 | `nohup make asic-lec G2G=1 > lec_g2g.txt 2>&1 < /dev/null &` (mới) | 15 tới 30 phút | 0 non-equivalent, 0 abort, black box chỉ `sram_2k_macro` |
| 10 | `nohup make asic-gls SDF=asic/out_innovus/ASIC_Top.sdf SAIF=1 > gls_sdf.txt 2>&1 < /dev/null &` (mới, chạy song song với bước 9 được) | 1 tới vài giờ, hai lần boot khoảng 1,6 triệu chu kỳ | `ASIC_Top_tb RESULT: PASS`, `SDF annotation messages` gần 0 (đọc `asic/out_gls_sdf/sdf_annotate.log` nếu nhiều), `timing violations: 0`, có `ASIC_Top.saif`. Vi phạm chỉ ở flop đầu của bộ đồng bộ (UART RX, SPI MISO, reset) là do testbench đổi đầu vào không theo clock: ghi lại tên flop, chạy thêm `TCHECKS=0` để xác nhận phần còn lại PASS |
| 11 | `nohup make asic-power > power.txt 2>&1 < /dev/null &` (mới, sau bước 10) | 15 phút | Có `asic/out_power/vectorless/power.rpt` và `asic/out_power/saif/power.rpt`, `steps.txt` không có `FAIL` ở `restoreDesign`, `spefIn`, `read_activity_file` |
| 12 | Lưu: `make asic-genus-save asic-pnr-save asic-sta-save`, LEC vào `asic/reports/lec_macro` và `asic/reports/lec_pnr` (`bash asic/save_reports.sh asic/out_lec_pnr/reports asic/reports/lec_pnr`), công suất `bash asic/save_reports.sh asic/out_power asic/reports/power`, `gls_summary.txt` của `out_gls_sdf`. Bỏ tên người dùng và tên máy bằng `sed` như bảng 18/11, kiểm không có file PDK, commit, xuất patch | 20 phút | Chỉ `.rpt`, `.txt`, không netlist, SPEF, SDF, SAIF, GDS, DEF |

Nếu Genus ra diện tích quá lớn so với lõi 413 × 410 µm của lần 25/11 (mật độ sau placement trên 70%), báo Nguyên xem việc giảm bộ đệm Mailbox còn 16 từ: Yosys ở nhà cho Mailbox 32 từ 16.746 µm², 16 từ 8.740 µm² (NanGate45, chỉ là xu hướng).

## Kết quả buổi chạy 04/12/2026 (P-33)

Chạy đủ 12 bước của mục "Thứ tự chạy P-33" trên RTL sau M7 (commit `a054c9e`), netlist `SRAM=1 ROM=1` ở 11 ns: 4 macro (RAM Secure 2, RAM App 1, IMEM 1), Boot ROM là logic, ROM App là flash ngoài chip. Genus 21.10, Conformal, Xcelium 24.03, Innovus 21.19, Tempus, GPDK45. Report ở `asic/reports/genus_macro/`, `lec_macro/`, `lec_pnr/`, `innovus/`, `sta/`, `power/` (commit `94b07d4`). Ảnh layout 4 bước Phát giữ riêng, không đưa vào repo.

| Bước | Kết quả |
| --- | --- |
| Genus 11 ns | 4 macro, 0 black box, 0 `assign`, 0 scan flop, 9.427 flop (99,05% được gate), 494 cell ICG `TLATNTSCAX2`, 1 latch `TLATNXL` (của `Clock_Gate.v`, Genus không gộp thành ICG), WNS +1,085 ns |
| Diện tích Genus | 142.106 µm² tổng, khoảng 32.000 µm² là 4 macro, logic khoảng 110.100 µm² (+29% so với 85.597 µm² ngày 25/11). Boot ROM 17.467 µm² (2 cổng), SHA-256 16.206 µm², lõi App 18.884 µm². Mailbox và RAM App bị làm phẳng vào `soc` nên không có số riêng |
| LEC RTL với netlist | PASS, 9.381 điểm tương đương (có 4 latch), black box chỉ `sram_2k_macro` |
| GLS netlist Genus | PASS 8/8, boot 800.564 chu kỳ, đúng bằng mô phỏng RTL ở nhà |
| Tempus trước layout | Setup +1,164 ns, hold −0,192 ns, recovery +9,690 ns, removal −0,004 ns (chưa có cây clock). Đường sát nhất là `PC[31]` của hai lõi, 4 chân SPI không nằm trên 10 đường xấu nhất |
| Floorplan | `UTIL 0.60` tự nới lõi: die 518,8 × 515,7 µm, lõi 488,8 × 485,6 µm. Macro ở 4 góc trái: IMEM và RAM App dưới, hai bank RAM Secure trên |
| Innovus | 1 giờ 8 phút, 0 lỗi. Cell chuẩn 146.596 µm², mật độ ngoài macro 71,4%. Thêm 1.100 cell `DLY` (sửa hold), 2.455 `CLKBUF`/`CLKINV` (cây clock tới 9.299 flop), 8.994 `BUFX`. Tổng dây 1,35 m |
| CTS | Skew 116 ps ở góc setup (mục tiêu 80 ps, 97,6% điểm nhận nằm trong cửa sổ), 42 ps ở góc hold. Độ trễ cây clock 0,52 tới 0,63 ns |
| Route lần đầu | Setup +0,047 ns, hold +0,020 ns. `verify_drc` 2 lỗi khoảng cách Metal1 trong Boot ROM, `ecoRoute` theo hộp còn 1. Connectivity 14 lỗi trên `VSS`: 7 đoạn Metal1 nối chân tie-low bị hở (`IMPVFC-92`, `IMPVFC-94`), nghi do `editTrim`. Antenna 0 |
| Sửa sau route | Một lần `ecoRoute` trên database `route_drcfix` (script tạm, kết quả ở `innovus/run_0412/fix_route.txt`, cùng các report `*_final`, `fix_*` và `summary_main.txt` của ngày 04/12, chuyển vào thư mục con này ngày 09/12 để không lẫn với report của lần chạy lại): 0 DRC, 0 connectivity, 0 antenna, setup +0,045 ns, hold +0,020 ns. Netlist, SPEF, SDF ghi lại. Từ 04/12 `run_all.tcl` chạy `ecoRoute` ngay sau `editTrim` |
| **Tempus signoff (SPEF)** | **Setup +0,014 ns, hold +0,020 ns, recovery +9,001 ns, removal +0,106 ns. Đạt ở 11 ns, không cần ECO** |
| Clock gating (Tempus) | Cổng AND của `Clock_Gate.v`: setup và hold 1/1 đạt, nên giữ latch và AND rời. 494 ICG: chân `E` 494/494 đạt, chân `SE` 494 không kiểm (nối 0 vì không có scan) |
| Điểm không ràng buộc | Khoảng 1.000 (giới hạn của báo cáo): chân `SE` của ICG ở hai góc, và `rst_sync`, `syscsr_strap_q` do `set_false_path` từ `rst_pad_n`, `boot_strap` |
| LEC sau route (`G2G=1`) | PASS, 9.317 điểm tương đương, black box chỉ `sram_2k_macro` |
| **GLS có SDF** | **PASS 8/8, 0 vi phạm timing, boot 800.564 chu kỳ, clock 11 ns, 19 phút.** Cần model cell có timing của thư viện đầy đủ (`GLS_LIB`, mặc định từ 04/12). 488 cảnh báo `SDFNSB` của macro (model macro không có timing), 500 cảnh báo `SDFNET` vì SDF ghi `RECREM` gộp còn model tách recovery và removal |
| Công suất vectorless | 2,625 mW (trong cell 1,395, chuyển mạch 1,201, rò 0,029), đầu vào 0,2 mỗi chu kỳ 11 ns. Lõi App 0,17 mW, 3 bộ nhớ khoảng 0,06 mW |
| **Công suất theo SAIF** | **1,539 mW** (trong cell 0,833, chuyển mạch 0,676, rò 0,030) từ GLS trễ 0 trên netlist sau route ở clock 10 ns, hai lần boot, 16,05 ms. Quy về 11 ns khoảng 1,40 mW. SAIF phủ 99,7% net, 100% flop và macro |

Lỗi gặp trong buổi và đã sửa ở nhà (sau commit `94b07d4`):

- `gls/run.sh` coi `IMEM imem (` là black box dù netlist có `module IMEM` (wrapper chứa macro thứ tư), nên dừng ở "unexpected memories". Giờ chỉ coi là black box khi netlist không định nghĩa module đó, và không dịch thêm `rtl/mem/IMEM.v`.
- Model `~/PDK_GPDK45/lib/slow_vdd1v0_basiccells.v` là model chức năng, không có khối `specify`, nên lần GLS có SDF đầu không gắn được trễ nào. Có SDF thì `gls/run.sh` mặc định dùng `/home/eda/library/cadence/gsclib045_all_v4.7/gsclib045/verilog/slow_vdd1v0_basicCells.v` và in số khối `specify` vào `gls_summary.txt`.
- Xcelium 24.03 không nhận `$set_toggle_region`, `$toggle_start` lúc chạy (`MSSYSTF`). SAIF giờ ghi bằng lệnh Tcl `dumpsaif` của xmsim. Chạy SAIF không SDF thì clock cũng lấy `GLS_HALF` (11 ns). `pnr/power.tcl` tự tìm SAIF ở `out_gls_sdf` rồi `out_gls`.
- `run_all.tcl` chạy `ecoRoute` sau `editTrim`, như lần sửa tay ở trên.

Còn mở: skew 116 ps chưa đạt 80 ps, mật độ ngoài macro 71,4% hơi trên khoảng 50 tới 70%, IR drop (rail analysis) chưa chạy vì thiếu power-grid view của cell.

## Kết quả buổi chạy lại 09/12/2026 (P-33, Boot ROM 16 KB)

Chạy lại luồng P-33 trên RTL và firmware sau M9 (commit `fc4c438`: Host link trên UART1, trao đổi khoá, bản ghi boot epoch trong RAM Secure, nonce dừng ở 0xFFFFFFFE, Boot ROM 16 KB). Phát chạy thay vì máy Nguyên hỏng. Gói hex `D:\Downloads\hrot_fw_hex_0912` (firmware Secure 8.873 byte). Netlist `SRAM=1 ROM=1` ở 11 ns, 4 macro như ngày 04/12. Report ở `asic/reports/genus_macro/`, `lec_macro/`, `lec_pnr/`, `innovus/`, `sta/` (commit `2b8a02b`). Công suất chạy cuối buổi (commit `2c1316b`, report ở `power/`).

| Bước | Kết quả |
| --- | --- |
| Genus 11 ns | 4 macro, 0 black box, 0 `assign`, 0 scan flop, 9.427 flop, 494 ICG, 1 latch, WNS +1,081 ns. Các số này giống ngày 04/12 vì chỉ nội dung Boot ROM đổi |
| Diện tích Genus | 146.887 µm² tổng (+4.781 µm² so với 04/12). Boot ROM 22.214 µm² (2 cổng, mỗi cổng khoảng 11.100 µm²) so với 17.467 µm². Lõi App 18.886 µm² không đổi |
| LEC RTL với netlist | PASS, 9.381 điểm tương đương, black box chỉ `sram_2k_macro` |
| GLS netlist Genus | PASS 8/8, boot 917.163 chu kỳ (04/12: 800.564, firmware M9 làm thêm việc của Mailbox Host và bản ghi epoch). Lần đầu chạy firmware có bản ghi epoch trên macro thật: 3 từ đầu của bank 0 RAM Secure được đặt 0 lúc bật nguồn (`ram_powerup.v`) |
| Tempus trước layout | Setup +1,160 ns, hold −0,193 ns, recovery +8,903 ns, removal +0,002 ns |
| Innovus | 1 giờ 20 phút. Die 526,4 × 524,2 µm, cell chuẩn 156.486 µm², mật độ ngoài macro 73,4%. CTS skew 122 ps ở góc setup (mục tiêu 80 ps, 93,4% điểm nhận trong cửa sổ), 43 ps ở góc hold, độ trễ cây clock 0,52 tới 0,65 ns |
| Route | Setup −0,003 ns, hold +0,019 ns. `verify_drc` 1 lỗi khoảng cách Metal1, `ecoRoute` theo hộp của `run_all.tcl` sửa còn 0. Connectivity 0, antenna 0 (bước `ecoRoute` sau `editTrim` thêm ngày 04/12 đã chặn lỗi VSS) |
| Tempus SPEF trước ECO | Setup **−0,023 ns**, hold +0,018 ns. Không đạt |
| ECO sau route | Script tạm `asic/run_innovus/eco_0912.tcl` (không ở trong repo): `restoreDesign route_drcfix`, `deleteFiller`, `setupTargetSlack 0.080`, `optDesign -postRoute -setup -hold`, `addFiller`, `ecoRoute`, kiểm, ghi lại netlist, SPEF, SDF. Lượt đầu không có `deleteFiller` nên `optDesign` báo mật độ 100% (`IMPSP-2002`, `IMPOPT-310`) và bị dừng giữa chừng. Kết quả cuối: setup +0,063 ns, hold +0,020 ns, 0 DRC, 0 connectivity, 0 antenna. `slack_summary.txt` có hai dòng `postroute_eco`, dòng 0,065 là của lượt bị dừng, dòng 0,063 là kết quả cuối |
| **Tempus signoff (SPEF) sau ECO** | **Setup +0,071 ns, hold +0,019 ns, recovery +8,589 ns, removal +0,128 ns. Đạt ở 11 ns** |
| LEC sau route (`G2G=1`) | PASS, 9.317 điểm tương đương, trên netlist sau ECO |
| **GLS có SDF** | **PASS 8/8, 0 vi phạm timing, boot 917.163 chu kỳ, clock 11 ns.** Model cell có 489 khối `specify`, 988 thông báo SDF như ngày 04/12 (`SDFNSB` của macro, `SDFNET` của `RECREM`) |
| Công suất (Voltus trên database sau ECO) | Vectorless 2,682 mW (trong cell 1,370, chuyển mạch 1,283, rò 0,029), đầu vào 0,2 mỗi chu kỳ 11 ns. **Theo SAIF 1,492 mW** (trong cell 0,768, chuyển mạch 0,693, rò 0,031) từ GLS trễ 0 trên netlist sau ECO, hai lần boot, clock 11 ns (04/12 dùng 10 ns rồi quy đổi). GLS SAIF PASS, boot 917.163 chu kỳ, SAIF phủ 99,72% net. Theo SAIF: clock 0,393 mW (26%), cổng A của Boot ROM logic 0,536 mW (36%, mỗi lần lấy lệnh tra cả bảng ROM tổ hợp, 04/12 cũng 35%), lõi App 0,243 mW, 4 macro SRAM 0,040 mW |

Lỗi gặp trong buổi và đã sửa (commit `3accaf4`):

- `gls/run.sh` đọc model macro của PDK bằng bảng mã mặc định, Python 3.6 trên server dùng ASCII mà model có byte khác ASCII trong comment, nên dừng ở "could not write the memory wrappers".
- Regex lấy tên instance để dựng đường dẫn tới macro nhận cả `soc(.clk` khi Genus viết tên dính dấu ngoặc, nên `ram_powerup.v` sai cú pháp. Netlist giả dùng thử ở nhà có dấu cách trước ngoặc nên không lộ lỗi.
- Dòng đếm khối `specify` chỉ nhận dòng thụt bằng dấu cách, model `gsclib045` thụt bằng tab, nên `gls_summary.txt` của lượt SDF in "0 specify blocks" và cảnh báo giả. Report đã lưu ghi số đúng.
- Trên server, `git pull` không có `--rebase` tạo merge commit, rebase sau đó xung đột vì hai commit report cũ của server (25/11, 04/12) đã lên GitHub với hash khác. Đã đưa `main` của server về `origin/main` bằng `git reset --hard`, lịch sử cũ giữ ở nhánh `server_backup_0412`. Từ nay chỉ dùng `git pull --rebase origin main` trên server.

Còn mở: `run_all.tcl` vẫn kết thúc route với setup âm khi `addFiller`, `editTrim`, `ecoRoute` sau `optDesign` làm mất khoảng 50 ps, nên lần này phải ECO tay. Skew 122 ps chưa đạt 80 ps. Mật độ ngoài macro 73,4%, sát ngưỡng 75%.

## Thứ tự chạy buổi Innovus (soạn 18/11/2026)

Đã chạy đủ ngày 25/11/2026, kết quả ở mục "Kết quả buổi chạy 25/11/2026". Ba lỗi gặp trong buổi đã sửa trong `Makefile` và `run_all.tcl`, nên lần chạy lại chỉ cần các bước dưới.

Mục tiêu: netlist `SRAM=1 ROM=1` ở 11 ns qua Innovus (bước 5 tới 8) và Tempus sau route (bước 9). Các script Innovus và Tempus là bản nháp của Nguyên, chưa chạy lần nào trên HRoT_SoC, nên lần đầu có thể dừng ở một lệnh đổi tên giữa các bản tool. Mọi lệnh dài chạy bằng `nohup ... &` vì mạng hay rớt. Chưa chạy hai Genus hoặc hai Innovus cùng lúc.

| Bước | Lệnh | Thời gian | Đạt khi |
| --- | --- | --- | --- |
| 1 | `cd ~/HRoT_SoC && git pull --rebase && git log --oneline -1` (server còn commit report 18/11 đứng tên Nguyên, rebase bỏ qua nó vì nội dung đã có trên GitHub) | 2 phút | Thấy commit mới nhất của GitHub |
| 2 | `ls ~/PDK_GPDK45/lib/ ~/PDK_GPDK45/lef/ fw/build build/rom` | 1 phút | Có `fast_vdd1v0_basicCells.lib` (thư viện hold), `gsclib045_tech.lef`, `gsclib045_macro.lef`, `sram_2k_macro.lef`, 3 file hex, `rom_images.v`. Thiếu file nào thì sửa `asic/pnr/config.tcl` trước |
| 3 | `nohup make asic-genus SRAM=1 ROM=1 > genus_11.txt 2>&1 &` | 18 phút | `period_ns=11.0`, `macros=2`, `memories_black_box=0`, `assigns=0`, `scan_flops=0`, `wns_ps` dương (khoảng +1.100) |
| 4 | `nohup make asic-lec SRAM=1 ROM=1 > lec_11.txt 2>&1 &` rồi `nohup make asic-gls > gls_11.txt 2>&1 &` | 10 phút | LEC `PASS`, GLS `ASIC_Top_tb RESULT: PASS` |
| 5 | `nohup make asic-sta > sta_pre.txt 2>&1 &` (Tempus trước layout, cũng là lần thử đầu của `mmmc.view` và thư viện macro) | 10 phút | `asic/out_sta/pre/summary.txt` có 4 số slack, setup dương. Hold, recovery, removal lần đầu được tính, ghi lại, chưa cần đạt (chưa có cây clock) |
| 6 | `nohup make asic-innovus > innovus_run.txt 2>&1 &`. Xem tiến độ: `tail -3 asic/run_innovus/innovus.log` và `ls asic/run_innovus/DBS` (mỗi bước xong ghi một `.enc`) | 1 tới 3 giờ | Có `asic/out_innovus/ASIC_Top_pnr.v`. `pd_checks.rpt`: 0 cell bị cấm, mật độ ngoài macro 50 tới 70%. `slack_summary.txt` dòng `postroute_async`: cả 4 slack không âm. `drc.rpt`, `connectivity.rpt`, `antenna.rpt` 0 lỗi |
| 7 | `nohup make asic-sta SPEF=$PWD/asic/out_innovus/ASIC_Top.spef NETLIST=$PWD/asic/out_innovus/ASIC_Top_pnr.v > sta_spef.txt 2>&1 &` | 15 phút | `asic/out_sta/spef/summary.txt`: setup, hold, recovery, removal đều không âm |
| 8 | Lưu: `make asic-genus-save asic-pnr-save asic-sta-save`, LEC vào `asic/reports/lec_macro` như ngày 18/11, lệnh `sed` bỏ tên người dùng, tên máy cho `asic/reports/lec_macro/*` và `asic/reports/innovus` (`grep -rl` lại sau đó), kiểm không có file PDK, commit, xuất patch | 15 phút | Chỉ `.rpt`, `.txt`, không netlist, SPEF, SDF, GDS, DEF |

Nếu Innovus dừng giữa chừng: dán 30 dòng cuối của `asic/run_innovus/innovus.log` (tìm dòng `**ERROR`). Bước đã xong được lưu ở `asic/run_innovus/DBS/<bước>.enc`, nên sửa xong chạy lại từ đầu vẫn nhanh hơn chỉ ở phần đầu. Nếu Tempus sau route báo setup âm mà `optDesign` không sửa được thì lùi về 12 ns: `make asic-genus SRAM=1 ROM=1 PERIOD=12`, rồi bước 4 tới 7.

Điểm chưa chắc của bản nháp Innovus:

- `run_all.tcl` không đặt `setMultiCpuUsage`, Innovus chạy 1 CPU nên có thể lâu. Chưa sửa vì là script của Nguyên và server dùng chung.
- Vòng nguồn quanh macro dùng Metal5 và Metal6, chân nguồn của macro ở Metal4 (`sram_macro_info.txt`). `sroute -connect blockPin` phải nối được, xem `pdn_geometry.rpt` và dòng `PD-02` trong log.
- Không có file QRC (`gpdk045.tch` không đọc được), RC lấy từ tech LEF nên trễ dây sau route chỉ gần đúng.

## Thứ tự chạy cho buổi tới trên server

Đã chạy đủ ngày 18/11/2026, kết quả ở mục "Kết quả buổi chạy 18/11/2026". Giữ bảng dưới làm thứ tự chuẩn cho lần chạy lại (ví dụ sau khi đổi firmware thì chạy lại từ bước 9). Soạn 13/11/2026. Các script mới qua chạy thử khô ở nhà (Genus giả, `ASIC_Top_tb` ở chế độ GLS chạy PASS trên RTL bằng iverilog và Questa), chưa chạy với công cụ Cadence.

| Bước | Lệnh | Thời gian | Đạt khi |
| --- | --- | --- | --- |
| 1 | `git pull`, chép 3 file hex vào `fw/build/`. Nếu server không có `python3` thì chép thêm `rom_images.v` vào `build/rom/` (tạo thư mục trước). Bốn file và `SHA256SUMS.txt` nằm sẵn ở `D:\Downloads\hrot_fw_hex`, kiểm bằng `sha256sum -c SHA256SUMS.txt` trước khi chia vào hai thư mục | 5 phút | Đúng commit mới nhất, 4 file `OK` |
| 2 | `make asic-genus` | 10 phút | `scan_flops=0`, `memories_black_box=3` (số flop khác 7069 vì RTL đã đổi), slack dương. Phải đạt mới chạy bước 3 |
| 3 | `make asic-genus-sweep > sweep.txt 2>&1 &` | 70 phút | Thấy chu kỳ đầu tiên có slack âm |
| 4 | `make asic-macro-info` (trong lúc chờ bước 3) | 2 phút | Có kích thước và diện tích macro |
| 4b | Kiểm Voltus (trong lúc chờ bước 3): `which voltus`, rồi `voltus -no_gui -log voltus_check.log`, tới dấu nhắc gõ `exit` | 3 phút | Voltus mở được tới dấu nhắc, không báo lỗi license. Ghi bản Voltus và kết quả vào tab Flow ASIC bước 10 |
| 5 | `make asic-lec` (sau khi bước 3 xong) | 15 tới 30 phút | 0 điểm không tương đương |
| 6 | `make asic-gls` | 15 tới 30 phút | `ASIC_Top_tb RESULT: PASS` |
| 7 | `make asic-genus MEM_BB=stub` | 10 phút | `flops=7069`, `assigns=0`. Nếu số flop giảm thì Genus đã cắt logic sau bộ nhớ, bỏ cách này |
| 8 | `make asic-genus-save asic-lec-save`, rồi bỏ tên người dùng và tên máy khỏi report LEC: `sed -i "s|$HOME|~|g; s/$(id -un)/user/g; s/$(hostname -s)/server/g" asic/reports/lec/*`. Kiểm `git status --short asic/reports`, không dùng `git add -f`, commit | 10 phút | Chỉ có `.rpt`, `.txt`, `.md`, không còn tên người dùng |
| 9 | `make rom-images` (bỏ qua nếu đã chép `rom_images.v` ở bước 1), rồi `make asic-genus SRAM=1 ROM=1` (thêm 16/11) | 15 phút | `sram=1`, `rom=1`, `memories_black_box=0`, `macros=2`, `scan_flops=0`, `assigns=0`, slack dương. Số flop lớn hơn 7.069 vì hai wrapper thêm flop (ước tính 48). Ghi diện tích và slack để so với bước 2 |
| 10 | `make asic-lec SRAM=1 ROM=1` | 15 tới 30 phút | 0 điểm không tương đương, black box chỉ còn `sram_2k_macro` |
| 11 | `make asic-gls` | 15 tới 30 phút | `ASIC_Top_tb RESULT: PASS`, dòng đầu ghi 0 black box, 2 macro và mô hình macro của trường |
| 11b | `make asic-genus-sweep SRAM=1 ROM=1 PERIODS="12 10 8 7 6" CG0=0 > sweep_macro.txt 2>&1 &` (chạy được song song với bước 10 và 11 vì ghi vào `asic/out_sweep/`, nhưng không cùng lúc với một Genus khác) | 50 phút | Có bảng `summary_sram_rom.md`, cột Black boxes và Assigns đều 0. Chốt chu kỳ theo bảng này |
| 12 | `make asic-genus-save`, lưu LEC như bước 8 nhưng chép report LEC bước 5 sang chỗ khác trước (`asic-lec-save` ghi đè `asic/reports/lec`), commit, xuất patch | 10 phút | Report bước 9 nằm ở `asic/reports/genus_macro/`, report bước 2 ở `asic/reports/genus/` còn nguyên |

Chốt chu kỳ clock sau bước 3 (đề xuất 16/11, Phát quyết): lấy chu kỳ nhỏ nhất mà WNS còn dương ít nhất 10% chu kỳ, làm tròn lên số nguyên ns. Lý do: đường qua bộ nhớ chưa được tính giờ (bộ nhớ là hộp đen) và chưa có dây thật, nên không chốt sát giới hạn. Theo số 12/11, mức này nằm quanh 10 ns (WNS +0,63 ns, khoảng 6%) tới 12 ns (+1,74 ns, khoảng 14%). Chốt xong thì báo Nguyên đóng N-30 và đặt `PERIOD` đó làm mặc định cho `synth.tcl`.

Bước 7 ghi đè `asic/out_genus/`, nên chạy sau LEC và GLS, và chạy lại `make asic-genus` trước bước 8 nếu cách stub không đạt. Không chạy hai Genus cùng lúc. Bước 9 cũng ghi đè `asic/out_genus/`, nên phải lưu xong ở bước 8 mới chạy. `save.sh` tự đưa report của lần chạy không còn đủ 3 black box vào `asic/reports/genus_macro/`. Nếu bước 9 đạt (`assigns=0`) thì bước 7 không còn cần cho Innovus.

Điểm chưa chắc, phải xem ở lần chạy đầu:

- LEC: Conformal có ghép được 3 black box khi Genus ghi tên module bộ nhớ khác với RTL không. Phần "Black boxes" cuối lệnh phải chỉ liệt kê 3 bộ nhớ.
- GLS: flop không có reset khởi động ở X. Mô phỏng RTL boot được với X trong file thanh ghi, nhưng mức cổng lan X bi quan hơn. Nếu LED không bao giờ ra 0x01 thì xem `xrun.log` để tìm tín hiệu X đầu tiên.
- GLS: tên `dut.soc.reset_system` trong testbench phải còn trong netlist (Genus giữ phân cấp `soc`).
- Bước 9: `synth.tcl` đặt `` `define `` bằng một file đứng đầu danh sách `read_hdl`, chưa kiểm trên Genus. Nếu `summary.txt` vẫn ra `macros=0` thì xem `help read_hdl` và dùng `-define` (ghi chú của Nguyên trong `docs/project/ASIC_Flow.md`).
- Ước tính ở nhà 16/11 cho bước 9 (Yosys + NanGate45 trên `SoC_Top` với `SRAM_MACRO` và `ROM_LOGIC`, macro là black box, chỉ là xu hướng): 81.248 µm² so với 72.012 µm² của bản black box, tức thêm khoảng 9.200 µm² (13%) cho hai ROM logic và hai wrapper. 7.052 flop, thêm đúng 48. Đường flop sang flop chậm nhất 3,658 ns và không đi qua ROM. Yosys không báo vòng tổ hợp hay latch. Nếu Genus ra số lệch xa các tỷ lệ này thì xem lại trước khi tin.
- Bước 9: ROM logic làm đường lấy lệnh dài hơn (PC qua bảng tra tới thanh ghi IF/ID), nên chu kỳ đạt được có thể lớn hơn số của bước 3. Chốt chu kỳ theo netlist `SRAM=1 ROM=1` vì đó là netlist đưa vào Innovus.
- Bước 11: mô hình macro của trường có thể cho `Q` khác mô hình của nhóm khi ghi hoặc khi chưa ghi lần nào. Wrapper không dùng `Q` ở các chu kỳ đó, nhưng nếu GLS lỗi thì xem dòng `MACRO ERROR` và tín hiệu X đầu tiên trong `xrun.log`.

Đã biết từ buổi chạy 18/11 (đã sửa trong script):

- `python3` của server lỗi `undefined symbol: _Py_LegacyLocaleDetected` vì `LD_LIBRARY_PATH` (thư viện của Xcelium, Calibre, XRT) làm nó nạp nhầm `libpython`. `asic/gls/run.sh` và `make rom-images` giờ gọi Python với `env -u LD_LIBRARY_PATH`.
- LEC lần đầu ra 46 flop non-equivalent. Cả 46 là flop reset đồng bộ chỉ nạp lại đúng giá trị reset của nó (2 bit thấp của `Boot_Verifier.rom_addr`, bit stop của thanh ghi dịch UART, `RRESP` của slave AXI). Genus nối D của chúng vào hằng số, Conformal không chứng minh được flop là hằng trước reset (thêm `-seq_constant_feedback` cũng không đủ). GLS 18/11 PASS với netlist đó, nên netlist đúng. `synth.tcl` giờ đặt `optimize_constant_feedback_seqs false` để Genus giữ MUX như RTL.
- `read_hdl` của Genus 21.10 có `-define` (xem bằng `help read_hdl`). `synth.tcl` dùng nó thay cho file `mem_define.v` đứng đầu danh sách.

## Kết quả buổi chạy 25/11/2026 (Innovus, P-21)

Netlist `SRAM=1 ROM=1` ở 11 ns (chu kỳ chốt 18/11), Genus 21.10, Innovus 21.19, Tempus, Conformal, Xcelium, GPDK45. Report ở `asic/reports/genus_macro/`, `lec_macro/`, `innovus/`, `sta/`. Ảnh chụp minh chứng (terminal và giao diện Innovus) Phát giữ riêng cho slide, không đưa vào repo vì ảnh layout dựng từ PDK.

| Bước | Kết quả |
| --- | --- |
| Genus 11 ns | 2 macro, 0 black box, 0 `assign`, 0 scan flop, 7.117 flop, WNS +1,114 ns |
| LEC | PASS: 7.095 flop, 19 đầu ra, 2 black box (`sram_2k_macro`) tương đương |
| GLS | PASS 8/8, boot 535.898 chu kỳ, mô hình macro của trường |
| Tempus trước layout | Setup +1,176 ns, hold −0,178 ns (chưa có cây clock), recovery +9,933 ns, removal +0,010 ns |
| Floorplan | 2 macro sát mép trái (`master_ram` trên, `app_ram` dưới), chân tín hiệu macro ở cạnh bên, nguồn macro Metal4, vòng quanh macro Metal5 và Metal6. `verifyGeometry` 0 lỗi |
| Placement | Overflow 0,00%, mật độ 67,6%, WNS trước CTS +0,017 ns |
| CTS | Độ trễ cây clock 0,38 tới 0,48 ns. Skew 100 ps ở góc setup, vượt mục tiêu 80 ps, 97,7% điểm nhận clock nằm trong cửa sổ mục tiêu. Skew 42 ps ở góc hold. Hold sau CTS +0,020 ns |
| Route (Innovus) | Setup +0,001 ns, hold +0,009 ns, recovery +8,911 ns, removal +0,166 ns. 0 DRC, 0 antenna. Connectivity: 1 mẩu dây `VSS` hở trên Metal7 cạnh macro trên (`IMPVFC-94`), xoá bằng `editTrim` |
| Tempus signoff (SPEF), trước ECO | Setup **−0,010 ns**, hold +0,018 ns. Innovus dừng ở +1 ps, Tempus lệch khoảng 11 ps |
| ECO (`setupTargetSlack 0.05`, `optDesign -postRoute`) | 8,5 phút. Innovus setup +0,068 ns, hold +0,016 ns. 0 DRC, 0 antenna, 0 connectivity |
| **Tempus signoff (SPEF), sau ECO** | **Setup +0,042 ns, hold +0,020 ns, recovery +8,912 ns, removal +0,173 ns. Đạt ở 11 ns** |

Diện tích và công suất sau layout (trước ECO, ECO chỉ đổi vài chục cell):

| Chỉ số | Giá trị |
| --- | --- |
| Die | 443,2 × 440,4 µm, khoảng 195.200 µm² |
| Lõi | 413,2 × 410,4 µm, 169.577 µm² |
| Cell chuẩn | 110.357 µm², 44.035 cell (Genus 85.597 µm², 32.475 cell). Phần thêm là buffer, cây clock và cell sửa hold |
| Macro | 2 × 8.000 µm² |
| Mật độ cell ngoài macro | 71,9% |
| Công suất Innovus | 2,80 mW (trong cell 1,45, chuyển mạch 1,34, rò 0,011 mW), hoạt động mặc định, chỉ để so tương đối |

Theo nhóm đường của Innovus (`all`, `reg2reg`, `reg2cgate`, `default`), đường sát nhất là `reg2reg` (flop sang flop trong lõi), đúng như Genus. Đường vào ra chân chip (`default`) còn dư khoảng 6,8 ns.

Lỗi gặp và đã sửa trong script (commit sau buổi 25/11):

- `make asic-innovus` chạy nền trong MobaXterm có X11 (`DISPLAY` bật) bị treo sau khi lấy license, 0% CPU, log không có gì. Target giờ chạy `env -u DISPLAY innovus -nowin ... < /dev/null`.
- Mẩu dây nguồn hở: `run_all.tcl` chạy `editTrim` cho `VDD` và `VSS` sau khi thêm filler.
- Signoff trượt 10 ps: `run_all.tcl` đặt `setupTargetSlack 0.050` trước `optDesign -postRoute`, nên lần chạy sau không cần ECO riêng.
- Mở giao diện Innovus qua X11 rất chậm. Ảnh layout xuất bằng `dumpToGIF` (640 × 480) trong một script, không cần thao tác trên cửa sổ.

Ba bước còn thiếu của buổi này (GLS có SDF, LEC sau route, công suất) đã chạy ngày 04/12, xem mục "Kết quả buổi chạy 04/12/2026 (P-33)".

## Kết quả buổi chạy 18/11/2026

Genus 21.10, Conformal (LEC), Xcelium 24.03, GPDK45 `slow_vdd1v0`, top `ASIC_Top`, `CG=1`. Chạy theo mục "Thứ tự chạy cho buổi tới trên server", sau commit `26f5a54` (sửa 3 lỗi tìm thấy trong buổi, xem cuối mục đó). Report: bản black box ở `asic/reports/genus/` và `asic/reports/lec/`, bản `SRAM=1 ROM=1` ở `asic/reports/genus_macro/` và `asic/reports/lec_macro/`, hai bảng quét ở `asic/reports/genus_sweep/`.

| Chỉ số (20 ns) | Bản black box | Bản `SRAM=1 ROM=1` (netlist cho Innovus) |
| --- | --- | --- |
| Bộ nhớ | 4 black box | 2 `sram_2k_macro` (2 RAM), 2 ROM là logic, 0 black box |
| `assign` trong netlist | 68 | 0 |
| Multiple driver sau tổng hợp | Có (do black box) | 0 |
| Flip-flop | 7.069, 88,8% được gate | 7.117 (thêm 48 của 2 wrapper), 98,3% được gate |
| Scan flop, latch | 0, 0 | 0, 0 |
| Cell clock gating | 213 | 220 |
| Diện tích | 73.210 µm² logic | 101.597 µm² tổng, gồm 16.000 µm² của 2 macro, logic 85.597 µm² |
| Slack (WNS) | +6,934 ns | +7,124 ns |
| Đường xấu nhất | Lõi App: `MEM_WB_Reg/Rd_WB` tới `PC[31]` | Lõi Master: `EX_MEM_Reg/Rd_MEM` tới `PC[31]`, không qua ROM |
| Design rule | 0 vi phạm | 0 vi phạm |
| LEC (Conformal) | PASS, 7.049 flop, 0 non-equivalent | PASS, 7.095 flop, 0 non-equivalent, black box chỉ còn `sram_2k_macro` |
| GLS (Xcelium, không SDF) | PASS, boot 535.898 chu kỳ, bộ nhớ là mô hình RTL | PASS, boot 535.898 chu kỳ, mô hình macro của trường |

Diện tích ROM logic (bản `SRAM=1 ROM=1`): Boot ROM 10.721 µm² (2 bản tra cứu cho 2 cổng, mỗi bản khoảng 5.360), App ROM 1.483 µm² (2 bản, firmware App nhỏ). Tổng 12.204 µm², nhỏ hơn 16.000 µm² nếu dùng 2 macro cho ROM. Wrapper `RAM_Macro_Axi` thêm 515 µm² ngoài macro. So với bản black box, logic tăng 12.387 µm² (17%), gần ước tính Yosys ở nhà (13%).

Quét chu kỳ (`CG=1`, WNS dương ở mọi chu kỳ đã thử):

| Chu kỳ | Black box: WNS | Black box: diện tích | `SRAM=1 ROM=1`: WNS | `SRAM=1 ROM=1`: WNS / chu kỳ | `SRAM=1 ROM=1`: diện tích |
| --- | --- | --- | --- | --- | --- |
| 20 ns | +6,977 ns | 73.316 µm² | +7,124 ns | 35,6% | 101.597 µm² |
| 12 ns | +1,640 ns | 73.216 µm² | +2,173 ns | 18,1% | 101.371 µm² |
| 11 ns | | | +1,113 ns | 10,1% | 101.560 µm² |
| 10 ns | +0,786 ns | 73.478 µm² | +0,519 ns | 5,2% | 101.710 µm² |
| 8 ns | +0,458 ns | 74.054 µm² | +0,461 ns | 5,8% | 101.878 µm² |
| 7 ns | +0,011 ns | 74.108 µm² | +0,033 ns | 0,5% | 102.313 µm² |
| 6 ns | +0,001 ns | 74.545 µm² | +0,001 ns | 0% | 103.019 µm² |

- Genus tối ưu tới khi slack vừa không âm thì dừng, nên WNS gần 0 ở 7 và 6 ns nghĩa là đạt nhưng phải dùng cell lớn hơn. Chưa tìm được chu kỳ vi phạm đầu tiên, F_max mức tổng hợp ít nhất 166 MHz cho cả hai bản. Diện tích chỉ tăng khoảng 1,6% từ 12 xuống 6 ns.
- Clock gating (bản black box, 20 ns): `CG=0` là 83.313 µm² và công suất gấp 2,24 lần `CG=1`, tức clock gating giảm 12% diện tích và 55% công suất.
- Công suất Genus dùng hoạt động chuyển mạch mặc định, chỉ dùng để so tương đối giữa các lần chạy. Bản `SRAM=1 ROM=1` có thêm công suất của 2 macro theo `.lib` nên cao hơn bản black box khoảng 9 lần, không so trực tiếp được.
- Lượt quét bản black box chạy trước khi `synth.tcl` có `optimize_constant_feedback_seqs false` (46 flop dùng D nối hằng), chênh lệch dưới 0,05 ns. Lượt quét bản `SRAM=1 ROM=1` chạy với `synth.tcl` đã sửa.

Chốt chu kỳ theo quy tắc ở mục "Thứ tự chạy" (chu kỳ nhỏ nhất mà WNS còn ít nhất 10% chu kỳ, theo bảng `SRAM=1 ROM=1`): 11 ns (khoảng 91 MHz), vừa qua ngưỡng với 10,1%. Phát chốt 11 ns ngày 18/11, `PERIOD` mặc định của `synth.tcl` đổi thành 11. Quy tắc lùi: nếu Tempus sau route báo WNS âm mà Innovus không sửa được thì chuyển sang 12 ns (WNS 18,1%), chạy lại `make asic-genus SRAM=1 ROM=1 PERIOD=12` rồi Innovus.

Trước khi chạy Innovus: netlist và SDC trong `asic/out_genus/` trên server đang là bản `SRAM=1 ROM=1` ở 20 ns (Innovus và Tempus đọc `asic/out_genus/ASIC_Top_synth.sdc`). Phải chạy lại `make asic-genus SRAM=1 ROM=1` (mặc định giờ là 11 ns), rồi mới `make asic-innovus`.

Thông số macro `sram_2k_macro` (`asic/reports/sram_macro_info.txt` và đọc trên server): 80 × 100 µm, 8.000 µm², `.lib` góc typical 1,0 V 25 °C. `CLK` tới `Q` 1,20 ns, setup 0,35 tới 0,40 ns, hold 0,20 ns. Mô hình Verilog của trường: đọc ra `Q` sau `T_ACCESS`, `CEN=1` thì `Q` giữ, khi ghi `Q` giữ giá trị cũ, mảng nhớ khởi động bằng 0, chân điều khiển X thì `Q` ra X kể cả khi `CEN=1`. Các giả định của wrapper đều đúng.

Công cụ khác: Voltus v23.14 mở được, license XL, nên bước 10 của flow làm được trên server.

Report lint (`pre_syn_design_lint.rpt`, `post_syn_design_lint.rpt`): bản lưu ngày 18/11 là bản đầy đủ (bản `SRAM=1 ROM=1` nặng 7,4 MB vì liệt kê 73.461 chân hằng của ROM logic và 32.477 instance). Từ lần lưu sau, `asic/genus/save.sh` cắt mỗi danh sách còn 50 dòng đầu kèm một dòng ghi số dòng đã cắt. Giữ nguyên mọi tiêu đề, mọi dòng `Total number`, danh sách `lib_cell` (dùng để thấy cell scan lọt vào) và bảng `Summary`. Bản đầy đủ còn trên server ở `asic/out_genus/reports/audit/` tới lần chạy Genus sau. Thử ở nhà trên report 18/11: bản `SRAM=1 ROM=1` từ 7,2 MB còn 60 KB, mọi dòng ngoài danh sách giữ nguyên, các file khác giống từng byte.

## Kết quả Genus (12/11/2026)

Genus 21.10, GPDK45 `slow_vdd1v0` (0,9 V, 125 °C), top `ASIC_Top`, `CG=1`, 4 bộ nhớ là black box. Report bản 20 ns nằm ở `asic/reports/genus/` (`cab84df`).

| Chỉ số (20 ns) | Giá trị |
| --- | --- |
| Timing | Đạt, slack +6,977 ns, đường xấu nhất 12,774 ns |
| Đường xấu nhất | Lõi App: `MEM_WB_Reg/Rd_WB` qua `Forwarding_Unit`, bộ so sánh của ALU, tới `PC[31]` |
| Diện tích logic | 73.256 µm², 24.791 cell (không gồm bộ nhớ) |
| Flip-flop | 7.069, trong đó 6.234 (88%) được gate bởi 213 cell clock gating |
| Scan flop, latch | 8 cell `SMDFFHQX1` (xem ghi chú dưới bảng quét), 0 latch |
| Design rule | 0 vi phạm max transition, max capacitance, max fanout (cây reset đã được buffer) |
| Ràng buộc | 0 đầu vào, đầu ra thiếu delay, slew hay tải |
| Thời gian chạy | Khoảng 10 phút |

Quét chu kỳ cùng ngày (report còn trên server ở `asic/out_sweep/`, chưa vào repo):

| Chu kỳ | Slack (WNS) | F_max ước lượng | Diện tích logic | Design rule |
| --- | --- | --- | --- | --- |
| 20 ns | +6,977 ns | 77 MHz | 73.256 µm² | 0 vi phạm |
| 12 ns | +1,737 ns | 97 MHz | 73.314 µm² | 0 vi phạm |
| 10 ns | +0,625 ns | 107 MHz | 73.436 µm² | 0 vi phạm |
| 8 ns | +0,175 ns | 128 MHz | 74.114 µm² | 0 vi phạm |

F_max = 1 / (chu kỳ − WNS), chỉ là ước lượng từ đường xấu nhất, đã gồm 0,15 ns uncertainty. 7 ns và 6 ns quét ngày 18/11 (mục trên).

Điểm cần biết khi đọc report:

- `summary.txt` ghi `flops=7061` và `scan_flops=0`, nhưng `clock_gating.rpt` đếm 7.069 flop. 8 flop chênh là cell `SMDFFHQX1` (flop có mux tích hợp, thuộc nhóm cell scan của gsclib045), thấy trong danh sách cell ở cuối `post_syn_design_lint.rpt`. Lần chạy 12/11 chỉ cấm và chỉ đếm tên `SDFF*` nên sót. Genus dùng chúng như flop có mux, không phải chuỗi scan, nên chức năng và timing không sai, nhưng tiêu chí "0 scan flop" chưa đạt. `synth.tcl` đã sửa 13/11 (cấm và đếm cả `SEDFF*`, `SMDFF*`), xác nhận 18/11: `scan_flops=0`, `flops=7069`.
- `pre_syn_timing_intent.rpt` báo "multiple drivers" trên `clk`, `app_instr_addr`, `boot_addr`, `reg_raddr`, `reg_wdata`, `reg_wen`, `reg_wstrb`. Đây đều là net nối vào chân của 4 bộ nhớ black box: Genus không biết hướng chân của module chưa phân giải nên coi chúng là nguồn lái. Không phải lỗi RTL.
- Netlist còn 68 lệnh `assign` (`reg_wstrb` 4, `reg_wdata` 32, `reg_raddr` 32 bit), cùng nguyên nhân trên. Innovus không nhận `assign`. Wrapper SRAM và ROM logic có từ 16/11, nên netlist cho Innovus (P-21) là bản `SRAM=1 ROM=1`, xác nhận 18/11: `assigns=0`.
- `post_syn_design_lint.rpt` báo 502 chân module không có nguồn lái. Tất cả có fanout 0: đó là các bit không dùng (bit địa chỉ cao của slave AXI, chân `stall` hằng của lõi App), vô hại.
- `gates.rpt` không đưa vào repo vì nó liệt kê từng cell của thư viện kèm diện tích.

## Việc chỉ làm được trên server trường (Phát, P-20 và P-21)

Ghi 09/11/2026. Những việc dưới cần GPDK45, macro SRAM hoặc công cụ Cadence nên không làm ở nhà được.

| Việc | Cần gì | Ghi chú |
| --- | --- | --- |
| Chốt `CLK_PERIOD_NS` và `IO_DELAY_NS` | Genus với GPDK45, thông số pad | Từ 12/11 độ trễ vào ra theo tỉ lệ 24% và 20% chu kỳ của Lab 01, nên chỉ còn chốt chu kỳ. Xong 18/11: chốt 11 ns theo bảng quét `SRAM=1 ROM=1` (mục "Kết quả buổi chạy 18/11/2026"), báo Nguyên đóng N-30 |
| Chạy Genus với `ASIC_Top` làm top, nạp `ASIC_Top.sdc` | GPDK45 | Đã chạy 12/11 bằng `make asic-genus`, đạt từ 20 tới 8 ns, cây reset đã được buffer. Còn: quét 7 và 6 ns, bản `CG=0`. Recovery và removal của reset kiểm bằng Tempus |
| Đọc diện tích, thời gian truy cập của macro `sram_2k` | `.lib`, `.lef` của macro trên server | Cộng diện tích bộ nhớ vào số Yosys và Genus, kiểm trễ `Q` có vừa một chu kỳ không |
| Kiểm tương đương netlist với RTL | Conformal LEC | Sau Genus |
| Mô phỏng netlist (GLS) | Mô hình hành vi cell GPDK45 | `RISCV_Core_prog_tb` dùng lại được (bọc phần in thanh ghi bằng `ifndef GLS`) |
| Innovus, so sánh PPA FPGA và ASIC (P-21) | Innovus, Tempus | Số FPGA ở `docs/project/PPA_FPGA.md` |
