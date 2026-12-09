# Trạng thái dự án - HRoT SoC

Tiến độ và hạn nằm ở Google Sheet (xem `docs/README.md`). Khi Sheet và file này lệch nhau thì theo Sheet. File này chỉ giữ trạng thái kỹ thuật hiện tại. Lịch sử theo ngày (kiến trúc cũ tới 25/11 và các lần sửa trước 09/12/2026) xem bằng `git log -- docs/project/Project_Status.md`.

## Thay đổi gần nhất

Cập nhật: 09/12/2026.

- Ngày 09/12 (P-33 chạy lại trên server trường, Phát thay Nguyên): luồng ASIC trên bản `fc4c438` (M9, Boot ROM 16 KB, gói hex `hrot_fw_hex_0912`), report ở commit `2b8a02b`, kết quả ở `asic/README.md` mục "Kết quả buổi chạy lại 09/12/2026". Genus 146.887 µm² (Boot ROM 22.214 µm²), 9.427 flop, WNS +1,081 ns. LEC RTL với netlist và LEC sau route PASS. GLS netlist Genus và GLS có SDF PASS, 0 vi phạm timing, boot 917.163 chu kỳ, bản ghi epoch được đặt 0 trong macro thật. Innovus mật độ ngoài macro 73,4%, skew 122 ps, route xong setup −3 ps (Tempus −23 ps), một lượt ECO tay (bỏ filler, `optDesign -postRoute` mục tiêu +80 ps, thêm filler lại) cho Tempus signoff setup +0,071 ns, hold +0,019 ns, 0 DRC, 0 connectivity, 0 antenna. Công suất trên database sau ECO (report ở commit `2c1316b`): 2,682 mW vectorless, 1,492 mW theo SAIF ở 11 ns (GLS SAIF PASS, phủ 99,72% net), cổng lấy lệnh của Boot ROM logic chiếm 36%. Sửa `asic/gls/run.sh` (`3accaf4`): đọc model macro có byte khác ASCII, regex tên instance khi Genus viết `soc(`, đếm khối `specify` thụt bằng tab.

- Ngày 09/12 (Phát, rà toàn hệ thống): nửa thấp của bộ đếm nonce (ENCRYPT, Ns, SESS_ENC) dừng ở `0xFFFFFFFE` thay vì tràn sang nửa cao, vì nửa cao là epoch của lần khởi động sau (ENCRYPT, Ns) hoặc phải bằng 0 (phiên). Hết bộ đếm thì trả STATUS 8 (LIMIT): ENCRYPT và KX_START chờ lần khởi động sau, SESS_ENC hủy phiên. `mbox_host_test` thêm B3 (124/0, bắt 4/4 lỗi cài thử), `kx_host.py` mô hình luật này, vector không đổi. Sửa tài liệu và comment cũ: link Sheet trong Dev_Guide và file này, sơ đồ 22 trang, `golden.py` đã xóa, số bit bộ nhớ DE2, cỡ Boot ROM trong `ascon_aead.c` và `asic/gls/run.sh`. Firmware Secure 8.873 byte, đổi nên P-33 phải chạy trên bản này. Questa 10.2c `make test` 40/40. Đo lại DE2 với Boot ROM 16 KB (thay Nguyên, N-49): 13.517 LE (41%), 299.008 bit (62%), Fmax 53,88 MHz, slack setup +1,279 ns, `fpga/reports/de2_*` làm mới (bản trước từ 04/11), `PPA_FPGA.md` thêm mục 09/12.

- Ngày 05/12 (Phát, review M9 và sửa lỗ hổng): phát lại cả một phiên Host đã ghi sau khi SoC reset được (Ns là bộ đếm về 0 nên Th, Ks cũ được nhận lại, gói CMD cũ được nhận lại, SEALED và ENCRYPT lặp nonce, cùng gốc với L16). Sửa bằng epoch khởi động: `mbox_service_boot()` đầu `main()` đọc bản ghi `.noinit` 12 byte ở đầu RAM Secure (`fw/linker.ld`, crt0 không xóa, không reset nào xóa RAM), tăng 1 rồi ghi lại, epoch thành nửa cao bộ đếm của Ns và của nonce ENCRYPT. Sau nút reset, reset WDT, reset mềm thì Ns và nonce không lặp, còn hở khi mất điện trên FPGA (L16, L18 ghi lại). `firmware_dmem.hex` có 4 từ 0 (`fw/cmake/nonempty_hex.cmake`), testbench có macro SRAM đặt 3 từ đó về 0 lúc bật nguồn (`dv/tb/ram_powerup.svh`), `asic/gls/run.sh` sinh `ram_powerup.v` cho netlist (chưa chạy trên server). Sửa thêm: `host_nonce_ok` từ chối bộ đếm `0xFFFFFFFF` (trước đó `rx_next` quay về 0 và gói cũ lọt lại), comment "Boot ROM is 8 KB" cũ, mục 8.2 ghi gói dội ngược nhận STATUS 7 (thực tế STATUS 1), `kx_host.py` mô hình epoch và giới hạn bộ đếm. `mbox_host_test` 111/0 (thêm `t_epoch`, bắt 3/3 lỗi cài thử), `kx_host selftest` thêm ca phát lại sau reset, `SoC_Link_tb` thêm phần C (reset rồi gửi lại HELLO, FINISH, CMD đã ghi: Ns có epoch 1, Th cũ nhận ERR 1, CMD cũ nhận ERR 5) PASS 28 check. Firmware Secure 8.849 byte.

## Trạng thái hiện tại

| Hạng mục | Kết quả | Nguồn |
| --- | --- | --- |
| Kiểm chứng | `make test` 40/40 PASS trên Questa 10.2c (09/12/2026), coverage chức năng 100% | `build/logs/regress_full.txt`, `build/cov/summary.txt` |
| FPGA DE2 (Boot ROM 16 KB) | 13.517 LE (41%), 299.008 bit (62%), Fmax 53,88 MHz, slack setup +1,279 ns | `docs/project/PPA_FPGA.md` |
| Các kit FPGA khác | Đo 02/12/2026, chưa đo lại sau M9 | `docs/project/PPA_FPGA.md` |
| ASIC (Boot ROM 16 KB, 09/12/2026) | 11 ns, Genus 146.887 µm², Tempus signoff setup +0,071 ns, hold +0,019 ns sau một lượt ECO tay, GLS có SDF PASS, công suất 2,682 mW vectorless, 1,492 mW theo SAIF | `docs/project/ASIC_Flow.md` |
| Giới hạn bảo mật | L1 đến L18 | `docs/spec/Security_Model.md` |

## Việc còn mở

- Skew cây clock ASIC 122 ps, chưa đạt mục tiêu 80 ps (C-02). Quyết định 09/12: chấp nhận, ghi là giới hạn.
- `run_all.tcl` có thể kết thúc route với setup âm, khi đó phải ECO tay như ngày 09/12 (xem `docs/project/ASIC_Flow.md`).
- Mailbox giữ 32 từ. Chỉ giảm còn 16 từ nếu ASIC quá lớn.
- Lõi Secure ngủ bằng WFI. Ngắt UART1 RX để lõi Main thức dậy chưa làm.
- Kênh Host qua cổng nối tiếp thật chưa thử. `DE2_Top.v` không nối UART1 ra chân vì board chỉ có một cổng RS-232.
- Mất điện làm epoch về 0 trên FPGA nên nonce có thể lặp với cùng khóa (L16, L18). Cần nguồn ngẫu nhiên hoặc bộ nhớ không mất dữ liệu.
- Chưa đo công suất thật. Công suất FPGA là ước tính của PowerPlay.
