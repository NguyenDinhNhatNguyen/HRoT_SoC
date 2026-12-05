# Mô hình bảo mật

Tài liệu này nêu tài sản cần bảo vệ, kẻ tấn công được giả định, các yêu cầu bảo mật (SR), cách mỗi yêu cầu được thực hiện trong RTL và kiểm bằng test nào, cùng những giới hạn đã biết. Địa chỉ và thanh ghi xem `SoC_Memory_Map.md`.

## Tài sản và ranh giới tin cậy

| Tài sản | Vị trí | Vì sao cần bảo vệ |
| --- | --- | --- |
| Mã secure boot | Boot ROM `0x0000_0000` | Gốc tin cậy, chạy trước mọi mã khác |
| Gói firmware App (header, lệnh, dữ liệu, tag HMAC) | Flash ngoài `SoC_Top`, qua 4 chân SPI (ROM App sau `SPI_Flash_Model`) | Thứ cần được xác minh trước khi chạy. Tag che cả header nên không đổi được phiên bản hay độ dài. Gói không bí mật: lõi App đọc được flash qua SPI của nó sau khi được nhả |
| Khóa HMAC | Secure ROM, `.rodata` của firmware Secure (`fw/secure_boot/fw_key.h`, khóa thử vì repo công khai) | Xác thực nguồn gốc firmware, không chỉ toàn vẹn. Lộ khóa là ký được firmware giả |
| Ngưỡng phiên bản | Hằng trong Secure ROM (`FW_IMAGE_MIN_VERSION`, biến CMake `FW_MIN_VERSION`) | Chống chạy lại firmware cũ có lỗi |
| RAM Secure | `0x1000_0000` | Chứa trạng thái của thế giới Secure |
| Cờ khóa Boot Guard | SYSCSR `GUARD.LOCK` | Giữ App bị cô lập sau khi phát hiện firmware xấu |

Hai thế giới: **Secure** (lõi Master, bus AXI, ngoại vi APB, SHA-256) là vùng tin cậy. **App** (lõi App, RAM và ngoại vi riêng) là vùng không tin cậy cho tới khi firmware của nó được xác minh. Lõi App không có đường tới bus Secure.

## Kẻ tấn công giả định

| Mã | Khả năng | Ngoài phạm vi |
| --- | --- | --- |
| A1 | Cung cấp firmware App bị sửa hoặc firmware cũ có lỗi | |
| A2 | Mã App đã bị chiếm, cố truy cập tài nguyên Secure | |
| A3 | Lỗi phần mềm trong firmware Secure khiến bỏ qua bước kiểm. Từ 01/12 không còn lớp chặn bằng phần cứng, xem L1 | Glitch điện áp hoặc xung nhịp ở mức vật lý |
| | | Tấn công kênh phụ, đọc khóa bằng thăm dò vật lý, JTAG (không có cổng debug) |

## Yêu cầu bảo mật và truy vết

| Mã | Yêu cầu | Thực hiện trong RTL | Kiểm bằng |
| --- | --- | --- | --- |
| SR-01 | Lõi App giữ trong reset cho tới khi firmware Secure nhả | `SYSCSR.v`: `app_run` reset về 0, `app_rst = sys_rst_q \| ~app_run \| lock_q` | `SoC_Top_tb` (App chỉ chạy sau secure boot), `APB_Periph_tb` |
| SR-02 | (Đã gỡ 01/12) Cổng nhả bằng phần cứng | Bỏ cùng Boot_Verifier, xem L1 | |
| SR-03 | (Đã gỡ 01/12) Kết quả xác minh do phần cứng tự tính | Bỏ cùng Boot_Verifier, xem L1 | |
| SR-04 | Khóa HMAC và mã secure boot không sửa được, firmware App bị sửa (cả header) thì bị từ chối | `Dual_Port_ROM.v` không có đường ghi, ghi vào Boot ROM trả `SLVERR`, cửa sổ ROM App đã bỏ nên ghi vào `0x6000_0000` trả `DECERR`. Firmware Secure tính HMAC-SHA256 trên header, lệnh và so với tag trong gói (từ 01/12, P-25) | `SoC_Top_tb` (ghi Boot ROM trả `SLVERR`, ghi và đọc cửa sổ ROM App cũ trả `DECERR`, đọc ra 0), `SoC_Fw_tb +TAMPER` (sửa lệnh), `SoC_Fw_tb +HEADER` (sửa phiên bản), `sb_host_test` S2, S8, S14, S22, S23 |
| SR-05 | Firmware xấu bị khóa vĩnh viễn tới khi cấp nguồn lại, RAM App và IMEM bị xóa | `SYSCSR.v`: `lock_q` chỉ xóa bởi `por_rst`, FSM zeroization xóa RAM App và IMEM cùng lượt | `APB_Periph_tb` (LOCK, quét RAM, giữ qua SW reset), `SoC_Top_tb +TAMPER`, `SoC_Fw_tb +TAMPER` |
| SR-06 | Chống chạy lại firmware cũ | Firmware Secure so phiên bản trong header (đã qua kiểm tag) với `FW_IMAGE_MIN_VERSION` (từ 01/12, `fw/hal/fw_image.h`) | `sb_host_test` S20, `SoC_Fw_tb +ROLLBACK` (gói cũ ký đúng, phiên bản 0, bị khóa, P-32) |
| SR-07 | (Đã gỡ 01/12) Khóa đọc KEY sau khi dùng | Bỏ cùng Boot_Verifier, xem L3 | |
| SR-08 | (Đã gỡ 01/12) Tường lửa của Secure DMA | Bỏ cùng Secure DMA | |
| SR-09 | Lõi App không chạm tài nguyên Secure | Bus App riêng (RAM, UART1, GPIO1, TIMER1, Mailbox), không nối vào AXI Secure | `SoC_App_tb`, đọc `SoC_Top.v` mục thế giới App, `SoC_Attack_tb` (firmware App bị chiếm ghi và đọc địa chỉ IMEM, vùng khóa ở Boot ROM, SHA-256, ROM App, cửa sổ Firewall `0x2001_0000` và SPI `0x2002_0000` phía Secure: đủ 14 lần trap access fault, lệnh load không mang về dữ liệu nào, Master không truy cập `0x2000_0000`–`0x2002_FFFF` sau khi nhả, phía Secure không đổi, P-32) |
| SR-10 | Địa chỉ ngoài vùng không bị lặp về bộ nhớ (không alias) | `SoC_Top.v`: Boot ROM giải mã 16 KB, RAM 8 KB, IMEM 4 KB, ngoài vùng `DECERR`. Flash chỉ tới được qua SPI (M7). Lệnh lấy ngoài IMEM trả 0 (lệnh không hợp lệ) | `SoC_Top_tb` (`DECERR_R=7`, nửa trên RAM không lặp), `IMEM_tb` |
| SR-11 | Lỗi bus được ghi lại cho firmware | `SYSCSR.BUS_ERR` (W1C) và `BUS_ERR_ADDR` | `APB_Periph_tb`, `SoC_Top_tb` |

## Giới hạn đã biết

| # | Giới hạn | Hệ quả |
| --- | --- | --- |
| L1 | Việc nhả lõi App chỉ do firmware Secure quyết định | Firmware lỗi có thể nhả khi chưa kiểm. Lớp chặn còn lại là Boot Guard `LOCK` và WDT |
| L2 | Không có bộ nhớ giữ được khi mất điện | Ngưỡng phiên bản chỉ đổi khi thay Secure ROM |
| L3 | Khóa HMAC nằm trong Secure ROM và firmware Secure đọc được bất cứ lúc nào | Chỉ để demo, không khóa đọc được sau khi dùng |
| L4 | Chỉ so hash hoặc HMAC, không có chữ ký bất đối xứng | Không có chuỗi chứng chỉ và không thu hồi khóa |
| L6 | (Đã đóng ở M2) `data_err` của cả hai lõi đã nối. Phía App chưa có thanh ghi ghi lại địa chỉ lỗi như `BUS_ERR` | Truy cập lỗi của lõi App gây trap (`mcause` 5/7) |
| L7 | Lõi chỉ có chế độ máy (M), không có PMP hay phân quyền | Bảo vệ dựa vào tách bus chứ không phải đặc quyền trong lõi |
| L8 | Không có cổng debug (JTAG) | Không có lỗ hổng debug, nhưng cũng không có đường debug an toàn |
| L9 | Không có bộ phát hiện glitch hay so sánh dư thừa | Không chống glitch phần mềm hay vật lý ở bước nhả |
| L11 | Zeroization chỉ xóa RAM App | Mailbox (cả hai vùng đệm burst) và thanh ghi lõi không được xóa. Vùng đệm giữ dữ liệu cho tới khi bị ghi đè hoặc reset hệ thống |
| L12 | Bộ nhớ dùng cạnh xuống của xung nhịp (suy ra M4K/BRAM) | Phù hợp FPGA, không phù hợp ASIC (R8) |

## Kiến trúc hai vùng theo slide Proposal: yêu cầu mới (đang thiết kế)

Lý do thay đổi: Firmware của lõi Main phải được vùng Secure kiểm rồi mới đưa sang vùng Normal. Địa chỉ và quyền xem `SoC_Memory_Map.md`.

| Mã | Yêu cầu | Cách thực hiện dự kiến | Kiểm dự kiến |
| --- | --- | --- | --- |
| SR-12 | Byte lõi Main chạy và dữ liệu nó dùng là byte đã được kiểm (lệnh ở M1, đoạn dữ liệu 02/12, P-25) | Kiểm bản trong Secure RAM rồi ghi bản đó sang IMEM và RAM App (qua Firewall), không đọc lại flash. Chỉ ghi sau khi tag và phiên bản đạt, phần còn lại của IMEM và RAM App ghi 0 | `SoC_Fw_tb` (sửa ROM App sau lần đọc cuối, IMEM không đổi), `sb_host_test` S18, S21, S25 tới S27, `SoC_App_tb` (RAM App lúc nhả bằng đoạn dữ liệu rồi tới 0, `+TAMPERDATA`) |
| SR-13 | Lõi Main không ghi được bộ nhớ lệnh (đã làm ở M1) | IMEM chỉ có cổng lấy lệnh về phía Normal | `IMEM_tb`, đọc `SoC_Top.v`, `SoC_Attack_tb` (lõi Main ghi vào địa chỉ lệnh của nó, IMEM không đổi) |
| SR-14 | Vùng Secure chỉ ghi được vùng Normal khi lõi Main còn reset (đã làm ở M1, M3) | IMEM và Firewall trả `SLVERR` khi lõi Main đã chạy hoặc Boot Guard đang xóa | `IMEM_tb`, `Firewall_tb`, `SoC_Top_tb` |
| SR-16 | Dữ liệu qua mailbox được mã hóa và xác thực bằng khóa chỉ Secure biết | Ascon-AEAD128 bằng firmware trên lõi Secure (`fw/hal/ascon_aead.c`), giao thức mailbox I-10 (`fw/hal/mbox_proto.c`, dịch vụ `fw/secure_boot/mbox_service.c`, khóa riêng `mbox_key.h`), xong 01/12 | `ascon_host_test`: 12 vector KAT của nhóm Ascon (SP 800-232), sửa bản mã, tag, AD, nonce, khóa đều bị từ chối và bản rõ bị xóa. `ascon_core_test` chạy cùng code trên lõi RTL (vector 1089, sai tag bị từ chối). `mbox_host_test`: ENCRYPT, DECRYPT, nonce mới mỗi lần, sửa nonce, bản mã hay tag đều bị từ chối, LEN và CMD sai. `SoC_App_tb`: App mã hóa, giải mã qua mailbox, bản mã bị sửa bị từ chối |
| SR-17 | Dịch vụ Ascon của lõi Secure chịu được lưu lượng Mailbox xấu từ App | Header kiểm LEN trước khi đọc burst, burst sai độ dài bị nhả và khung bị từ chối, burst không có header bị vòng relay nhả, mỗi lần chờ có giới hạn nên WDT luôn được đá (I-10, N-55) | `mbox_host_test` A4, A5, A8, `sb_host_test` S13, `SoC_Attack_tb` bước 6 (burst lạc, LEN 4095, burst ngắn, rồi yêu cầu đúng vẫn được phục vụ, Master không trap, WDT không reset, P-32) |
| SR-18 | Flash xấu không làm lõi Secure đọc hay ghi ngoài vùng của gói | Header kiểm trước, độ dài sai thì dừng sau 8 từ, chỉ đọc đúng độ dài gói, SPI không trả lời thì có giới hạn chờ (P-25, N-53) | `sb_host_test` S3, S23, S24, S27, `SoC_Fw_tb +BADLEN` (độ dài vượt 4 KB: chỉ đọc 8 từ, khóa App, P-32) |
| SR-19 | Host ngoài chỉ điều khiển được SoC sau khi chứng minh có khóa gốc, và khóa phiên không rời lõi Secure | Bắt tay HMAC-SHA256 hai chiều (Ts, Th), Ks chỉ trong Secure RAM, mỗi hướng một AD và tiền tố nonce, bộ đếm chống phát lại gói CMD, KX_START mới hoặc KX_FINISH sai hủy phiên, epoch khởi động trong Ns nên phiên ghi được không phát lại được sau reset (`Mailbox_Ascon_Protocol.md` mục 8) | `mbox_host_test` `t_kx`, `t_epoch` (111 check), `SoC_Link_tb` (phần C: reset rồi phát lại phiên), `kx_host.py selftest` |

SR-15 (Secure Monitor) chuyển sang hướng phát triển. Yêu cầu cũ bị ảnh hưởng: SR-05 xóa cả IMEM. SR-10 thêm cửa sổ 4 KB của IMEM trên đường lấy lệnh. L6 đóng khi bus Normal nối `data_err`.

| # | Giới hạn mới | Hệ quả |
| --- | --- | --- |
| L14 | Flash là ROM App sau mô hình SPI (`SPI_Flash_ROM`) đặt trong top FPGA và testbench. `SoC_Top` đã có 4 chân SPI, nhưng chưa có flash thật trên board (N-44) | Tấn công vào nội dung flash được kiểm bằng cách sửa ROM trong testbench (`+TAMPER`, `+TAMPERDATA`, `+HEADER`, `+BADLEN`, sửa sau lần đọc cuối). Chưa kiểm được tấn công trên dây SPI thật, hay flash thật bị thay hoặc bị đọc trộm trên đường dây |
| L16 | Chưa có bộ nhớ giữ được khi mất điện cho bộ đếm nonce. Từ 05/12 nửa cao bộ đếm là epoch khởi động giữ trong RAM Secure qua reset mà nguồn vẫn còn | Sau nút reset, reset WDT hay reset mềm nonce không lặp. Sau khi mất điện, trên FPGA epoch về 0 nên nonce có thể lặp với cùng khóa. Chỉ chấp nhận cho demo |
| L17 | Không có Secure Monitor | Không phát hiện lỗi vật lý lúc chạy như lật bit |
| L18 | Ns là bộ đếm, SoC không có nguồn ngẫu nhiên. Từ 05/12 nửa cao của Ns là epoch khởi động giữ trong RAM Secure qua reset mà nguồn vẫn còn. Khóa gốc `kx_psk` là khóa thử trong repo công khai | Nếu Ns lặp thì kẻ gian phát lại được cả một phiên đã ghi (Th cũ được nhận, Ks cũ, gói CMD cũ được nhận lại, SEALED lặp nonce). Sau nút reset, reset WDT hay reset mềm thì Ns không lặp và Th cũ bị từ chối (`SoC_Link_tb` phần C). Còn hở sau khi mất điện: trên FPGA epoch về 0. Chỉ chấp nhận cho demo, cần nguồn ngẫu nhiên hoặc bộ đếm giữ được khi mất điện |
