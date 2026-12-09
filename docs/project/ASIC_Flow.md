# Flow ASIC của HRoT_SoC

> Bản nháp 15/11/2026 (Nguyên). Người đọc: Nhóm trưởng và Phát, khi chạy và duyệt từng bước. Tiến độ theo việc P-33 trong [Google Sheet "Tiến độ Kiến trúc hai vùng"](https://docs.google.com/spreadsheets/d/1KRVgqhBQTtMYmXy_JcUepT4pIpEweyZhe4eJqxbCPAY/edit) (từ 25/11), khi hai nơi lệch nhau thì theo sheet. Tab "Flow ASIC" của [sheet cũ](https://docs.google.com/spreadsheets/d/13jJj9UP1Cxr8ZNFqzQnNTaiulD2_HaKOWAONfCnZnU4/edit) giữ tiến độ từng bước tới 25/11.

## 1. Tóm tắt

- Flow gồm 11 bước, từ RTL tới báo cáo. Cả 11 bước đã chạy và đạt: Genus, LEC, GLS ngày 18/11, Innovus và Tempus signoff ngày 25/11, rồi chạy lại toàn luồng trên RTL sau M7 ngày 04/12 (P-33), có thêm LEC sau route, GLS có SDF và công suất, và chạy lại ngày 09/12 với Boot ROM 16 KB sau M9 (đủ 11 bước). Kết quả ở `asic/README.md`.
- Tất cả script nháp dựa trên flow đã chạy thật của RV32i-SoC (đồ án CE434, cùng nhóm, cùng server và PDK GPDK45). Tất cả đã chạy trên HRoT_SoC từ 18/11.
- LEC (bước 3) chạy được ngay trên netlist hiện tại, vì bộ nhớ là hộp đen ở cả hai phía.
- Hai RAM 4 KB có wrapper SRAM (phase 1) và hai ROM 4 KB là logic sinh từ file hex (phase 2), cả hai từ 16/11. Bật bằng `make asic-genus SRAM=1 ROM=1`. Chạy trên server 18/11: 2 macro, 0 hộp đen, 0 `assign`, 101.597 µm², LEC và GLS PASS. ROM logic 12.204 µm².
- Innovus (bước 5 tới 8) chạy 25/11 trên netlist `SRAM=1 ROM=1` ở 11 ns: 0 DRC, 0 antenna, 0 connectivity sau `editTrim`. Tempus signoff trượt 10 ps, một lượt ECO sửa được: setup +0,042 ns, hold +0,020 ns. Die 443 × 440 µm.
- Lần chạy 04/12 (P-33), netlist có 4 macro và 4 chân SPI: die 518,8 × 515,7 µm, mật độ ngoài macro 71,4%, Tempus signoff setup +0,014 ns, hold +0,020 ns ở 11 ns không cần ECO. 14 lỗi connectivity `VSS` và 1 DRC sau `editTrim` được một lần `ecoRoute` sửa hết, `run_all.tcl` giờ có bước này. GLS có SDF PASS, 0 vi phạm timing. Công suất 2,625 mW vectorless, 1,539 mW theo SAIF hai lần boot.
- Lần chạy 09/12 (Boot ROM 16 KB): Genus 146.887 µm², die 526,4 × 524,2 µm, mật độ ngoài macro 73,4%. Route xong setup âm 3 ps (Tempus âm 23 ps) vì filler, `editTrim`, `ecoRoute` chạy sau `optDesign` làm mất khoảng 50 ps. Một lượt ECO tay (bỏ filler, `optDesign -postRoute` với mục tiêu 80 ps, thêm filler lại) cho Tempus signoff setup +0,071 ns, hold +0,019 ns. GLS có SDF PASS, 0 vi phạm timing, boot 917.163 chu kỳ. Công suất 2,682 mW vectorless, 1,492 mW theo SAIF ở 11 ns.
- Rủi ro chính: `run_all.tcl` có thể kết thúc route với setup âm như ngày 09/12, khi đó phải ECO tay. `.gitignore` chặn mọi file tên bắt đầu bằng `sram_2k_macro` nên wrapper không được đặt tên như vậy.

## 2. Các bước

Công cụ trên server theo `docs/flow_notes.md` của RV32i-SoC: Genus và Innovus 21.1, Conformal_Asic 24.1 (không có Conformal_Ultra), Tempus và Voltus 23.1, Xcelium. Genus 21.10 theo `asic/README.md`.

| # | Bước | Lệnh | Đầu vào | Cổng nghiệm thu | Tình trạng |
| --- | --- | --- | --- | --- | --- |
| 1 | RTL, mô phỏng | `make test` | `rtl/`, `dv/` | `All checks passed`, 22/22 | Xong (13/11) |
| 2 | Tổng hợp | `make asic-genus` | `asic/ASIC_Top.v`, `asic/ASIC_Top.sdc` | Slack >= 0, 0 latch, 0 scan flop, 0 vi phạm design rule | Xong 18/11: 0 scan flop, đạt từ 20 tới 6 ns cho cả hai netlist, chốt 11 ns. Chạy lại 04/12: 4 macro, 9.427 flop, 142.106 µm², WNS +1,085 ns, 1 latch của `Clock_Gate.v` (Tempus kiểm clock gating đạt). Chạy lại 09/12 (Boot ROM 16 KB): 146.887 µm², WNS +1,081 ns |
| 3 | LEC | `make asic-lec` | RTL, netlist Genus | 0 non-equivalent, 0 abort, hộp đen chỉ là bộ nhớ | Xong 18/11: PASS cả hai netlist, sau khi `synth.tcl` thêm `optimize_constant_feedback_seqs false`. Chạy lại 04/12 và 09/12: PASS 9.381 điểm. Sau route (`G2G=1`) PASS 9.317 điểm |
| 4 | Mô phỏng netlist | `make asic-gls` | Netlist, mô hình cell, 3 file hex của `make fw` | `ASIC_Top_tb RESULT: PASS`, giống mô phỏng RTL | Xong 18/11: PASS cả hai netlist, boot 535.898 chu kỳ như RTL, bản `SRAM=1 ROM=1` dùng mô hình macro của trường. Chạy lại 04/12: PASS, boot 800.564 chu kỳ. Netlist sau route có SDF (`SDF=...`, model cell có timing của thư viện đầy đủ): PASS, 0 vi phạm timing. Chạy lại 09/12: cả hai PASS, boot 917.163 chu kỳ |
| 5 | Floorplan, nguồn | `make asic-innovus` | Netlist, SDC, LEF | `verifyGeometry` 0 lỗi | Xong 25/11: 0 lỗi, 2 macro sát mép trái. Chạy lại 04/12: 4 macro ở 4 góc trái, die 518,8 × 515,7 µm. Chạy lại 09/12: die 526,4 × 524,2 µm |
| 6 | Placement | như trên | như trên | 0 cell chưa đặt, overflow dưới 0,5% | Xong 25/11: overflow 0,00%, mật độ 67,6%. Chạy lại 04/12: mật độ ngoài macro cuối 71,4%. Chạy lại 09/12: 73,4% |
| 7 | CTS | như trên | như trên | Skew <= 80 ps, hold >= 0 | 25/11: hold +0,020 ns đạt. Skew 100 ps ở góc setup, chưa đạt mục tiêu 80 ps (97,7% điểm nhận clock trong cửa sổ). Timing sau route vẫn đạt. Chạy lại 04/12: skew 116 ps, hold +0,020 ns. Chạy lại 09/12: skew 122 ps |
| 8 | Route, filler, kiểm tra | như trên | như trên | 0 DRC, 0 lỗi kết nối, 0 antenna | Xong 25/11: 0 DRC, 0 antenna, 0 lỗi kết nối sau `editTrim` (1 mẩu dây `VSS` hở). Chạy lại 04/12: 14 lỗi `VSS` và 1 DRC Metal1 sau `editTrim`, một lần `ecoRoute` đưa về 0 DRC, 0 lỗi kết nối, 0 antenna. Chạy lại 09/12: 1 DRC Metal1, `ecoRoute` theo hộp của script sửa còn 0, 0 lỗi kết nối, 0 antenna |
| 9 | Signoff STA | `make asic-sta SPEF=... NETLIST=... SDC=...` | Netlist sau route, SPEF | Setup, hold, recovery, removal >= 0 | Xong 25/11 sau ECO: setup +0,042, hold +0,020, recovery +8,912, removal +0,173 ns. Chạy lại 04/12, không ECO: setup +0,014, hold +0,020, recovery +9,001, removal +0,106 ns. Chạy lại 09/12: setup −0,023 ns trước ECO, sau một lượt ECO tay setup +0,071, hold +0,019, recovery +8,589, removal +0,128 ns |
| 10 | Công suất | `make asic-power` | Database sau route, SPEF, SAIF của `SAIF=1 NETLIST=asic/out_innovus/ASIC_Top_pnr.v make asic-gls` | Số mW theo testcase | Xong 04/12: 2,625 mW vectorless, 1,539 mW theo SAIF hai lần boot (clock 10 ns, khoảng 1,40 mW ở 11 ns), SAIF phủ 99,7% net. Chạy lại 09/12 trên database sau ECO: 2,682 mW vectorless, 1,492 mW theo SAIF ở 11 ns, phủ 99,72% net. IR drop chưa có |
| 11 | Lưu kết quả | `make asic-lec-save`, `asic-pnr-save`, `asic-sta-save` | Report văn bản | Chỉ file văn bản, không file dựng từ PDK | Xong 25/11, 04/12 và 09/12. File `.gz` của Innovus phải giải nén để xoá tên tài khoản rồi nén lại |

Nguồn của các cổng nghiệm thu bước 5 tới 8: `docs/flow_notes.md` mục 3 của RV32i-SoC.

## 3. Việc cần làm trước khi chạy Innovus

| Việc | Người | Ghi chú |
| --- | --- | --- |
| Wrapper SRAM cho hai RAM (`master_ram`, `app_ram`) | Nguyên | Xong 16/11, phase 1. Từ M2 cả hai RAM dùng `rtl/mem/RAM_Macro_Axi.v` sau AXI (`BANKS` = 2 cho RAM Master 8 KB, 1 cho RAM App 4 KB), `RAM_Macro_Core.v` đã bỏ. Chọn bằng `` `define SRAM_MACRO ``, mặc định tắt. Macro `sram_2k_macro` có 1 cổng đọc ghi, không ghi theo byte nên `SB`, `SH` đọc rồi ghi lại, `Q` ra sau 1 chu kỳ |
| Genus đọc wrapper, ROM logic và `.lib` của macro | Nguyên viết, Phát chạy | `make asic-genus SRAM=1 ROM=1`: không còn hộp đen, kiểm đúng 2 instance `sram_2k_macro` (4 từ M7). Chạy trên server 18/11, 25/11 và 04/12. Cách đặt `` `define `` bằng file đầu tiên trong cùng một lệnh `read_hdl` chưa kiểm trên server. Bài trên diễn đàn Cadence báo cách này chạy được, và `read_hdl -define {tên}` cũng có (chưa thấy tài liệu chính thức), nên nếu lỗi thì thử `-define` sau khi xem `help read_hdl` |
| LEC với wrapper và ROM logic | Nguyên viết, Phát chạy | `make asic-lec SRAM=1 ROM=1` (cùng hex với lần chạy Genus), macro là hộp đen ở cả hai phía |
| Hai ROM 4 KB (`boot_rom`, `app_rom`) | Nguyên | Xong 16/11, phase 2. SRAM macro không có nội dung firmware, nên ROM là logic: `fw/tools/gen_rom_v.py` sinh `build/rom/rom_images.v` từ hex (`make rom-images`), `rtl/mem/ROM_Logic.v` thay `Dual_Port_ROM` bằng `` `define ROM_LOGIC ``. Mỗi cổng đọc là một bản tra cứu riêng, đọc tổ hợp. Firmware cố định trong netlist: đổi firmware thì chạy lại `make rom-images` và Genus |
| Chốt chu kỳ clock | Phát | Xong 18/11: 11 ns, mặc định của `synth.tcl`. Netlist trong `asic/out_genus/` trên server phải chạy lại `make asic-genus SRAM=1 ROM=1` ở 11 ns trước Innovus |
| Chốt kích thước lõi | Phát | Đặt `CORE_W` và `CORE_H`, hoặc để `UTIL` mặc định 0,60 trong `asic/pnr/floorplan.tcl` |

Lưu ý khi đặt tên file wrapper: `.gitignore` chặn `sram_2k_macro*`, `*.lib`, `*.lef`, `*_netlist.v` và `*_pnr.v`. Một file tên `sram_2k_macro_wrap.v` sẽ không lên repo mà không báo lỗi.

## 4. Điểm đã biết từ RV32i-SoC

| Điểm | Xử lý trong script |
| --- | --- |
| `BUFX2` cao gấp đôi, `CLKBUFX2` vi phạm khoảng cách chân. Cấm muộn thì `place_opt_design` chèn 1.220 cell `CLKBUFX2` | Cấm ngay sau `init_design` |
| Hold sau CTS sát 0 làm removal của cây reset chỉ dư 6 ps | `setOptMode -holdTargetSlack 0.020` |
| Hold và removal chỉ báo ở chế độ hold, nếu không thì ghi `n/a` | Hàm `slack_reports` đổi chế độ khi đo |
| `ecoRoute -fix_drc` không kèm vùng thì báo sai | Hàm `fix_drc_boxes` đọc `Bounds` từ `drc.rpt` |
| LEC với macro: hộp đen phải khai báo trước `read design`. Netlist có clock gating nên cần `set flatten model -gated_clock` | Có trong `asic/lec/run_lec.sh` |
| Tempus sau route cần đường dẫn tuyệt đối | Ghi trong `asic/sta/sta.tcl` |
| Macro chỉ có `.lib` corner typical | Cả hai view dùng chung file, report ghi đường qua macro hơi lạc quan |
| Không cần GDS và CDL của macro (giảng viên, 22/10) | GDS chỉ có phần Innovus vẽ, vùng macro để trống, phải ghi trong báo cáo |

## 5. Giới hạn của bản nháp

- Đã chạy: Script bước 2 tới 11 đều đã chạy trên server (18/11, 25/11, 04/12, 09/12). Các lệnh phụ đều bọc `try_cmd` để chỉ báo cảnh báo.
- Đã kiểm ở nhà: Cú pháp bash, cân bằng ngoặc Tcl, cây lệnh `make -n`, và dofile LEC sinh ra đúng (46 file RTL, cùng danh sách với `synth.tcl`).
- Chưa quyết: DFT. RV32i-SoC cũng cấm scan flop và không làm DFT. Đề xuất giữ ngoài phạm vi, ghi vào báo cáo như một giới hạn.
- Wrapper SRAM: `make sim-ram` kiểm `RAM_Macro_Axi` cỡ 4 KB và 8 KB với mảng tham chiếu. `make test` chạy thêm `SoC_Top_tb` (có ghi theo byte vào RAM App), `SoC_Fw_tb` và `ASIC_Top_tb` với RAM là macro. Mô hình macro là của nhóm (`dv/models/sram_macro_model.v`), hành vi macro thật (thời gian truy cập, `Q` khi ghi) chưa biết, `make asic-macro-info` sẽ cho. ROM logic: `ROM_Logic_tb` so từng từ của hai ROM với file hex (khoảng 86.000 phép kiểm), và `ASIC_Top_tb` boot qua ROM logic. Sai 1 bit trong gói App trên flash hoặc trong Boot ROM thì `ASIC_Top_tb` FAIL (từ 01/12 không còn hash vàng, gói App kiểm bằng HMAC, từ M7 ROM App là flash ngoài chip).
- Bước 10 (`asic/pnr/power.tcl`) chạy 04/12 bằng engine Voltus trong Innovus. Bước 4 (`make asic-gls`) chạy 18/11 cho cả hai netlist, 04/12 và 09/12 cho netlist sau route có SDF.

## 6. Cách chạy trên server

```bash
cd ~/HRoT_SoC && git pull --rebase origin main
# fw/build/*.hex và build/rom/rom_images.v phải có sẵn (chép từ máy nhà, hoặc make rom-images)
make asic-genus SRAM=1 ROM=1   # bước 2, 11 ns mặc định, không còn hộp đen
make asic-lec SRAM=1 ROM=1     # bước 3
make asic-gls                  # bước 4
make asic-innovus        # bước 5 tới 8
make asic-sta            # bước 9 trước layout. Sau route: thêm SPEF=$PWD/asic/out_innovus/ASIC_Top.spef
make asic-lec-save asic-pnr-save asic-sta-save   # bước 11, rồi commit asic/reports
```

Trước khi commit, mở `asic/reports/lec_macro/lec.txt` và kiểm đường dẫn: log có thể chứa tên người dùng trên server. Không dùng `git add -f`. Netlist, SPEF, SDF, GDS và cơ sở dữ liệu Innovus ở lại trong `asic/out_*`, git bỏ qua.

## 7. Danh sách TBD

| Mục | Ai quyết |
| --- | --- |
| Diện tích và thời gian của ROM logic (đường lấy lệnh dài hơn). Nếu quá lớn thì cân nhắc rút gọn firmware hoặc dùng lại macro cho ROM | Đã đo 09/12: Boot ROM 16 KB 22.214 µm² (2 cổng), WNS Genus vẫn +1,081 ns, Tempus signoff đạt. Nguyên quyết có giữ không |
| Chu kỳ clock chính thức | Phát. Chốt 11 ns ngày 18/11 |
| Kích thước lõi | Phát. Để `UTIL` 0,60 tự nới lõi, die 526,4 × 524,2 µm ngày 09/12 |
| Voltus chạy được trên server không | Phát. Được: engine Voltus trong Innovus chạy ngày 04/12 |
| DFT có đưa vào hay không | Nhóm trưởng |

## Lịch sử

| Ngày | Người | Thay đổi |
| --- | --- | --- |
| 15/11/2026 | Nguyên | Bản nháp đầu |
| 16/11/2026 | Nguyên | Wrapper SRAM cho hai RAM (phase 1), `SRAM=1` cho Genus và LEC |
| 16/11/2026 | Nguyên | Hai ROM thành logic từ file hex (phase 2), `ROM=1`, test lõi chạy ISA trên RAM macro |
| 09/12/2026 | Phát | Ghi kết quả chạy lại 09/12 (Boot ROM 16 KB, ECO tay), sửa các mục đã cũ: TBD đã có câu trả lời, đường dẫn report LEC, câu về hash vàng và ROM App |
