# Giao thức mailbox cho Ascon-AEAD128 (P-36)

> Người giữ: Phát. Chốt 01/12/2026 (giao diện I-10). Thanh ghi Mailbox xem `SoC_Memory_Map.md`, thuật toán xem `fw/hal/ascon_aead.h`. Code (01/12): khung và hàm gọi phía App `fw/hal/mbox_proto.h` (`mbp_call`), dịch vụ phía Secure `fw/secure_boot/mbox_service.c`, khóa và tiền tố nonce `fw/secure_boot/mbox_key.h`. Test: `fw/hal/test/mbox_host_test.c`, App demo chạy ENCRYPT, DECRYPT, một bản mã bị sửa, khung 256 byte và luồng dữ liệu của mục 7 trong `SoC_App_tb`.

Lõi App nhờ lõi Secure mã hóa hoặc giải mã dữ liệu. Khóa Ascon chỉ nằm bên Secure. Lõi App chỉ thấy bản mã, nonce và tag.

## 1. Khung tin

Mỗi tin là 1 từ header rồi tới phần dữ liệu. Dữ liệu xếp theo byte, little-endian trong từng từ (byte 0 ở bit 7:0), từ cuối đệm 0. Số từ dữ liệu là `ceil(LEN / 4)`.

| Header | Bit 31:24 | Bit 23:16 | Bit 15:12 | Bit 11:0 |
| --- | --- | --- | --- | --- |
| Yêu cầu (App → Secure) | `0xC0 \| CMD` | SEQ: App tự đặt, Secure gửi lại y nguyên | 0 | LEN: số byte dữ liệu theo sau |
| Trả lời (Secure → App) | `0xD0 \| CMD` | SEQ của yêu cầu | STATUS | LEN: số byte dữ liệu theo sau |

Byte cao `0xC_` và `0xD_` để tách khỏi các từ của bản demo (`APP1` = `0x4150_5031`, `ST` = `0x5354_xxxx`). Từ nào không phải header của giao thức này thì lõi Secure xử lý như cũ (in ra UART0).

## 2. Lệnh

| CMD | Tên | Dữ liệu của yêu cầu | Dữ liệu của trả lời |
| --- | --- | --- | --- |
| 1 | ENCRYPT | bản rõ, 1 tới 256 byte | nonce (16) \|\| bản mã (bằng bản rõ) \|\| tag (16), LEN = bản rõ + 32 |
| 2 | DECRYPT | nonce (16) \|\| bản mã \|\| tag (16), LEN = bản mã + 32, bản mã 1 tới 256 byte | bản rõ, LEN = bản mã. Lỗi thì LEN = 0 |
| 3 | KX_START | Nh (16, số ngẫu nhiên của Host) | Ns (16) \|\| Ts (32), LEN = 48 (mục 8) |
| 4 | KX_FINISH | Th (32), LEN = 32 | rỗng, LEN = 0 |
| 5 | SESS_ENC | như ENCRYPT, nhưng dùng khóa phiên Ks và AD `"HRoT-SS1"` | như ENCRYPT |
| 6 | SESS_DEC | như DECRYPT, nhưng dùng khóa phiên Ks và AD `"HRoT-SH1"` | như DECRYPT |

| STATUS | Nghĩa |
| --- | --- |
| 0 | OK |
| 1 | Sai tag: bản mã, nonce hoặc tag đã bị sửa. Không trả bản rõ nào |
| 2 | LEN sai (0, quá 256 byte dữ liệu, hoặc DECRYPT ngắn hơn 33 byte), hoặc một burst dữ liệu không đúng độ dài mà LEN đòi |
| 3 | CMD không biết |
| 4 | Hết giờ khi đang nhận dở một khung: lõi Secure bỏ khung đó |
| 5 | NOKEY: SESS_ENC hoặc SESS_DEC khi chưa có phiên (chưa KX_FINISH đúng, hoặc phiên đã bị hủy) |
| 6 | HW: bộ SHA-256 báo lỗi khi tính HMAC |
| 7 | REPLAY: SESS_DEC nhận khung Host có bộ đếm nonce cũ (nhỏ hơn mức đã nhận), hoặc sai tiền tố nonce của Host |
| 8 | LIMIT: nửa thấp của bộ đếm nonce đã hết. ENCRYPT và KX_START bị từ chối tới lần khởi động sau, SESS_ENC hủy luôn phiên (Host làm trao đổi khóa mới) |

## 3. Mật mã

- Thuật toán: Ascon-AEAD128 theo NIST SP 800-232, khóa, nonce và tag 128 bit (`fw/hal/ascon_aead.c`, P-36).
- Khóa: 16 byte riêng cho mailbox, tách khỏi khóa HMAC của gói firmware (`fw_key.h`). Đặt trong `fw/secure_boot/mbox_key.h` dưới dạng khóa thử, vì repo công khai, cùng 8 byte tiền tố nonce.
- Nonce: lõi Secure tạo, lõi App không chọn được. 8 byte cố định của phiên || bộ đếm 64 bit (little-endian): nửa thấp tăng sau mỗi lần ENCRYPT và về 0 mỗi lần khởi động, nửa cao là epoch khởi động (từ 05/12). Epoch nằm trong vùng `.noinit` đầu RAM Secure (`fw/linker.ld`), không bị xóa khi reset mà nguồn vẫn còn (nút reset, WDT, reset mềm), và tăng 1 mỗi lần khởi động, nên nonce không lặp qua các lần reset đó. Khi mất điện, epoch lấy giá trị RAM có lúc bật nguồn (ngẫu nhiên trên chip, 0 trên FPGA), nên trên FPGA nonce vẫn có thể lặp sau khi rút điện. Đây là giới hạn L16 của `Security_Model.md`, chỉ chấp nhận cho bản demo. Nửa thấp dừng ở `0xFFFFFFFE`, không tràn sang nửa cao vì nửa cao đó là epoch của lần khởi động sau: hết bộ đếm thì ENCRYPT trả STATUS 8 tới lần khởi động sau (từ 09/12). Ns của KX_START theo cùng luật.
- AD: chuỗi cố định 8 byte `"HRoT-MB1"` để phân tách miền. Không đưa CMD hay SEQ vào AD, để một khối đã mã hóa vẫn giải mã lại được sau này.

## 4. Truyền

- Header đi qua cặp OUT và IN một từ của Mailbox, đợi cờ `OUT_FULL` (`fw/hal/mailbox.h`). Nhờ vậy lõi Secure vẫn tách được header của giao thức với các từ log của bản demo.
- Dữ liệu đi bằng burst (N-47, N-55, từ 02/12): `ceil(LEN / 4)` từ cắt thành các burst 32 từ theo thứ tự, burst cuối ngắn hơn. Ví dụ ENCRYPT 256 byte là 64 từ, đi trong 2 burst 32 + 32. Trả lời 288 byte là 72 từ, đi trong 3 burst 32 + 32 + 8. Bên gửi đợi `BOUT_FULL` về 0 trước mỗi burst, bên nhận đọc `BLEN`, `RXBUF` rồi ghi `BACK`.
- Bên nhận biết trước độ dài từng burst từ LEN. Burst có độ dài khác thì được nhả và khung bị từ chối: lõi Secure trả STATUS 2, `mbp_call` phía App trả `MBP_ST_IO`.
- Lõi Secure nhận bằng ngắt Mailbox (PLIC-lite nguồn 3, `IRQ_EN` bật cả bit từ và bit burst), nên vẫn ngủ giữa các burst (P-38). Không có burst nào tới trong `MBOX_POLL_LIMIT` lần chờ thì trả STATUS 4.
- Một yêu cầu xong mới gửi yêu cầu tiếp: lõi Secure chỉ xử lý một khung một lúc.
- Header có LEN lớn hơn 288 byte thì lõi Secure trả STATUS 2 ngay, không đọc burst nào. `mbp_call` phía App chặn trước: LEN lớn hơn 288 thì trả STATUS 2 mà không gửi gì. Burst tới mà không có header nào đang chờ (header của nó đã bị từ chối, hoặc burst tới trễ) thì vòng relay của lõi Secure nhả bỏ, không đọc. App luôn ghi header trước các burst, nên burst của một khung mới luôn đi kèm `IN_FULL` = 1.

## 5. Ví dụ

ENCRYPT 5 byte `"hello"`, SEQ = 7:

| Hướng | Từ | Giá trị |
| --- | --- | --- |
| App → Secure | header | `0xC1_07_0_005` = `0xC1070005` |
| App → Secure | dữ liệu, 1 burst 2 từ | `0x6C6C6568` (`h e l l`), `0x0000006F` (`o`) |
| Secure → App | header | `0xD1_07_0_025` = `0xD1070025` (LEN = 5 + 32 = 37) |
| Secure → App | dữ liệu, 1 burst 10 từ | 10 từ chứa 37 byte xếp liền: nonce ở byte 0–15, bản mã ở byte 16–20, tag ở byte 21–36, 3 byte cuối của từ thứ 10 là 0 |

Các phần nonce, bản mã, tag nối liền nhau theo byte, không căn theo từ.

## 6. Hiệu năng đo trên RTL

Đo trong `SoC_App_tb` (iverilog, 02/12, clock 50 MHz, Master có cổng clock), tính từ lúc App ghi header yêu cầu tới lúc App đọc xong trả lời (đọc header trả lời và nhả burst cuối). Gồm cả truyền qua Mailbox, lõi Secure thức dậy và Ascon bằng phần mềm.

| Khung | Burst đi, về | Chu kỳ | Thời gian ở 50 MHz |
| --- | --- | --- | --- |
| ENCRYPT 8 byte (bản ghi công tắc) | 1, 1 | 9.516 | 190 µs |
| DECRYPT 40 byte | 1, 1 | 11.072 | 221 µs |
| DECRYPT 56 byte | 1, 1 | 14.140 | 283 µs |
| DECRYPT 56 byte, bản mã bị sửa (STATUS 1) | 1, 0 | 13.462 | 269 µs |
| ENCRYPT 256 byte | 2, 3 | 64.794 | 1,30 ms, khoảng 200 KB/s |
| DECRYPT 288 byte | 3, 2 | 62.366 | 1,25 ms |

Khung đầu tiên (ENCRYPT 24 byte) mất 56.506 chu kỳ vì lúc đó lõi Secure còn đang in log "App released" ra UART0, nên không đưa vào bảng.

## 7. Luồng dữ liệu của bản demo (Doc mục 0.C, bước 6-8)

Firmware App (`fw/app/main.c`) đọc công tắc ở đầu vào GPIO1, ghép thành bản ghi 8 byte (`'S'`, `'W'`, công tắc, 0, số thứ tự 32 bit), nhờ lõi Secure ENCRYPT, rồi DECRYPT lại để tự kiểm. Đúng thì gửi ra UART1 hai dòng `SW <công tắc hex>` và `Sealed <nonce || bản mã || tag, 80 chữ số hex>`, sai thì `Seal err`. `SoC_App_tb` đặt công tắc là `A5` và kiểm: có dòng `SW a5`, nonce là tiền tố `HRoTNC01` với bộ đếm 2, bản mã khác bản ghi.

## 8. Trao đổi khóa Host - Main - Secure (M9, 04/12/2026)

Thầy muốn thấy hai luồng trao đổi khóa: Host với lõi Main qua UART1, và lõi Main với lõi Secure qua Mailbox. Cả hai chung một khóa gốc, theo kiểu bắt tay có chứng minh hai chiều. Lõi Main không bao giờ giữ khóa. Nó chỉ chuyển gói giữa UART1 và Mailbox, Secure giữ mọi khóa.

Code: Secure `fw/secure_boot/mbox_service.c` và `kx_key.h`, App `fw/app/host_link.c`, Host `fw/tools/kx_host.py` (có `selftest` và lệnh `run PORT`, chưa thử trên board thật). Test: `fw/hal/test/mbox_host_test.c` (T `t_kx`), `SoC_Link_tb` trong `make test`.

### 8.1 Bắt tay

Khóa gốc `kx_psk` 32 byte, giá trị thử trong `kx_key.h` (repo công khai), Host có cùng giá trị. Nhãn dài 12 byte: `"HRoT-KX1 key"`, `"HRoT-KX1 soc"`, `"HRoT-KX1 hst"`.

| Bước | Host | Main | Secure |
| --- | --- | --- | --- |
| 1 | Chọn Nh (16 byte ngẫu nhiên), gửi HELLO | Chuyển Nh bằng KX_START | Lưu Nh, tạo Ns = `"HRoTKX01"` \|\| bộ đếm 32 bit \|\| epoch khởi động 32 bit (little-endian) |
| 2 | | | Ts = HMAC(psk, nhãn soc \|\| Nh \|\| Ns) |
| 3 | Nhận SERVER (Ns \|\| Ts), kiểm Ts | Gửi SERVER cho Host | Trả Ns \|\| Ts. Trạng thái PENDING |
| 4 | Ks = HMAC(psk, nhãn key \|\| Nh \|\| Ns) cắt 16 byte, Th = HMAC(psk, nhãn hst \|\| Nh \|\| Ns), gửi FINISH | Chuyển Th bằng KX_FINISH | Tính lại Th, so sánh. Đúng thì tính Ks, xóa Nh và Ns, trạng thái ACTIVE |
| 5 | Nhận READY | Gửi READY (hoặc ERR) | STATUS 0 (sai thì STATUS 1 và xóa mọi thứ) |

Ks không rời Secure. KX_START mới luôn hủy phiên cũ. KX_FINISH sai, sai độ dài hoặc không có KX_START trước thì phiên không bật (STATUS 1, 2, hoặc 5).

### 8.2 Dữ liệu trong phiên

Ascon-AEAD128 với khóa Ks. Mỗi hướng một AD và một tiền tố nonce, bộ đếm nonce bắt đầu từ 0 cho mỗi Ks:

| Hướng | AD | Nonce (16 byte) |
| --- | --- | --- |
| SoC đến Host (SESS_ENC) | `"HRoT-SS1"` | `"HRoTSN01"` \|\| bộ đếm 64 bit |
| Host đến SoC (SESS_DEC) | `"HRoT-SH1"` | `"HRoTHN01"` \|\| bộ đếm 64 bit |

SESS_DEC chỉ nhận nonce có tiền tố Host, nửa cao bộ đếm bằng 0, bộ đếm không nhỏ hơn mức mong đợi tiếp theo và khác `0xFFFFFFFF` (để mức mong đợi không quay về 0). Gói phát lại hoặc sai tiền tố bị từ chối bằng STATUS 7. Phía SoC cũng giữ nửa cao bằng 0: bộ đếm SESS_ENC dừng ở `0xFFFFFFFE`, lần sau trả STATUS 8 và hủy phiên, Host làm trao đổi khóa mới. Gói do chính SoC gửi dội ngược không mở được vì sai AD, bị từ chối bằng STATUS 1. Khóa mailbox cũ (`mbox_key.h`) và khóa phiên tách hẳn nhau.

### 8.3 Khung UART1 giữa Host và Main

Khung nhị phân `0xA5, TYPE, LEN, payload` (LEN 1 byte, tối đa 48). App in `Link ready` rồi mới nghe khung. Một khung dừng giữa chừng quá `HL_IDLE_TICKS` (10.000.000 tick TIMER1) thì bị bỏ.

| TYPE | Tên | Hướng | Payload |
| --- | --- | --- | --- |
| `0x01` | HELLO | Host đến SoC | Nh (16) |
| `0x81` | SERVER | SoC đến Host | Ns \|\| Ts (48) |
| `0x02` | FINISH | Host đến SoC | Th (32) |
| `0x82` | READY | SoC đến Host | rỗng |
| `0x03` | CMD | Host đến SoC | nonce \|\| bản mã \|\| tag (33): bản rõ 1 byte là giá trị LED |
| `0x83` | SEALED | SoC đến Host | nonce \|\| bản mã \|\| tag (34): bản ghi niêm phong { LED, công tắc } |
| `0x8F` | ERR | SoC đến Host | 1 byte STATUS (mục 2). Lỗi phía App: 2 là độ dài, 3 là TYPE lạ |

CMD đúng làm GPIO1 hiện giá trị LED rồi trả SEALED. App kiểm tra STATUS của UART trước khi đọc RXDATA (mô phỏng cho byte dữ liệu X khi FIFO trống).

### 8.4 Giới hạn

- Ns là bộ đếm, không phải số ngẫu nhiên (SoC không có nguồn ngẫu nhiên). Nếu Ns lặp lại thì kẻ gian phát lại được cả một phiên đã ghi: gửi lại HELLO và FINISH cũ, SoC nhận Th cũ, có lại Ks cũ, các gói CMD cũ được nhận lại và SEALED dùng lại nonce cũ. Từ 05/12 nửa cao của Ns là epoch khởi động giữ trong RAM Secure, nên sau nút reset, reset WDT hay reset mềm thì Ns khác hẳn và Th cũ bị từ chối (STATUS 1), `SoC_Link_tb` phần C kiểm đúng ca này. Chỉ còn hở khi mất điện: trên FPGA epoch về 0 nên phiên ghi được từ lần cấp nguồn trước vẫn phát lại được. Trên chip, RAM lúc bật nguồn có giá trị ngẫu nhiên nên epoch khó đoán, nhưng không bảo đảm. Ghi là L18 của `Security_Model.md`.
- Khóa gốc là khóa thử trong repo công khai. Sản phẩm thật phải nạp khóa riêng.
- Chưa thử với Host thật qua cổng nối tiếp: `SoC_Link_tb` đóng vai Host bằng vector của `kx_host.py`.
