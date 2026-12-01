# Giao thức mailbox cho Ascon-AEAD128 (P-36)

> Người giữ: Phát. Chốt 01/12/2026 (giao diện I-10). Thanh ghi Mailbox xem `SoC_Memory_Map.md`, thuật toán xem `fw/hal/ascon_aead.h`. Code (01/12): khung và hàm gọi phía App `fw/hal/mbox_proto.h` (`mbp_call`), dịch vụ phía Secure `fw/secure_boot/mbox_service.c`, khóa và tiền tố nonce `fw/secure_boot/mbox_key.h`. Test: `fw/hal/test/mbox_host_test.c`, App demo chạy ENCRYPT, DECRYPT và một bản mã bị sửa trong `SoC_App_tb`.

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

| STATUS | Nghĩa |
| --- | --- |
| 0 | OK |
| 1 | Sai tag: bản mã, nonce hoặc tag đã bị sửa. Không trả bản rõ nào |
| 2 | LEN sai (0, quá 256 byte dữ liệu, hoặc DECRYPT ngắn hơn 33 byte) |
| 3 | CMD không biết |
| 4 | Hết giờ khi đang nhận dở một khung: lõi Secure bỏ khung đó |

## 3. Mật mã

- Thuật toán: Ascon-AEAD128 theo NIST SP 800-232, khóa, nonce và tag 128 bit (`fw/hal/ascon_aead.c`, P-36).
- Khóa: 16 byte riêng cho mailbox, tách khỏi khóa HMAC của gói firmware (`fw_key.h`). Đặt trong `fw/secure_boot/mbox_key.h` dưới dạng khóa thử, vì repo công khai, cùng 8 byte tiền tố nonce.
- Nonce: lõi Secure tạo, lõi App không chọn được. 8 byte cố định của phiên || 8 byte bộ đếm, bộ đếm tăng sau mỗi lần ENCRYPT. Trong một lần chạy, nonce không bao giờ lặp. Bộ đếm về 0 sau mỗi lần cấp nguồn vì không có bộ nhớ giữ được khi mất điện, nên nonce có thể lặp giữa các lần khởi động. Đây là giới hạn L16 của `Security_Model.md`, chỉ chấp nhận cho bản demo.
- AD: chuỗi cố định 8 byte `"HRoT-MB1"` để phân tách miền. Không đưa CMD hay SEQ vào AD, để một khối đã mã hóa vẫn giải mã lại được sau này.

## 4. Truyền

- Từng từ đi qua cặp OUT và IN của Mailbox, đợi cờ `OUT_FULL` như hiện nay (`fw/hal/mailbox.h`). Lõi Secure nhận bằng ngắt Mailbox (PLIC-lite nguồn 3), nên vẫn ngủ giữa các từ (P-38).
- Một yêu cầu xong mới gửi yêu cầu tiếp: lõi Secure chỉ xử lý một khung một lúc.
- Nếu N-47 đổi Mailbox thành FIFO hoặc vùng đệm, khung giữ nguyên, chỉ truyền nhanh hơn.
- Header có LEN lớn hơn 288 byte thì lõi Secure trả STATUS 2 ngay, không đọc thêm từ nào. Nếu App vẫn gửi dữ liệu theo sau, lõi Secure coi từng từ đó như từ thường: ghi log, hoặc coi là header mới nếu byte cao của nó là `0xC_`. `mbp_call` phía App chặn trước: LEN lớn hơn 288 thì trả STATUS 2 mà không gửi gì.

## 5. Ví dụ

ENCRYPT 5 byte `"hello"`, SEQ = 7:

| Hướng | Từ | Giá trị |
| --- | --- | --- |
| App → Secure | header | `0xC1_07_0_005` = `0xC1070005` |
| App → Secure | dữ liệu | `0x6C6C6568` (`h e l l`), `0x0000006F` (`o`) |
| Secure → App | header | `0xD1_07_0_025` = `0xD1070025` (LEN = 5 + 32 = 37) |
| Secure → App | dữ liệu | 10 từ chứa 37 byte xếp liền: nonce ở byte 0–15, bản mã ở byte 16–20, tag ở byte 21–36, 3 byte cuối của từ thứ 10 là 0 |

Các phần nonce, bản mã, tag nối liền nhau theo byte, không căn theo từ.
