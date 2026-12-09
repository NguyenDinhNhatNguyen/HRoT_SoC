# HRoT_SoC v2 — Bản đồ địa chỉ & thanh ghi

> Người giữ: Nguyên (RTL). Cập nhật: 05/12/2026 (01/12: gỡ Secure DMA và Boot_Verifier, ROM và RAM của vùng Secure lên 8 KB. 04/12, M9: Boot ROM lên 16 KB. 05/12: bản ghi epoch `.noinit` ở đầu RAM Master). Firmware/HAL lấy địa chỉ từ file này, bản C của nó là `fw/hal/soc_map.h`.
> Mọi thanh ghi 32-bit, truy cập word căn lề. Ngoại vi APB trả kết quả ngay (0 wait state).

## Thế giới Secure: bus Master (AXI4-Lite)

Bus này chỉ có một master là lõi Master.

| Địa chỉ | Khối | Ghi chú |
| --- | --- | --- |
| `0x0000_0000` 16 KB | Boot ROM | cổng A: fetch lệnh. Cổng B: lệnh `lw` đọc được ROM, chỉ đọc, ghi → `SLVERR` (để đặt `.rodata` và khóa HMAC trong ROM, I-03). Địa chỉ từ `0x0000_4000` trở lên → `DECERR`, không alias. Nạp từ `firmware_imem.hex`. Từ 04/12 ROM là 16 KB (firmware 8.713 byte, thêm trao đổi khóa M9). Không còn golden hash: gói firmware mang tag HMAC riêng, khóa là hằng số của firmware (`fw/secure_boot/fw_key.h`, khóa thử) (P-25) |
| `0x1000_0000` 8 KB | RAM Master | `.data/.bss`, stack (`firmware_dmem.hex`). `.rodata` nằm trong Boot ROM, không nằm ở đây. 12 byte đầu là `.noinit`: epoch khởi động của `mbox_service.c`, crt0 không xóa và không reset nào xóa (05/12, L16, L18). Địa chỉ từ `0x1000_2000` trở lên → `DECERR`. Linker dùng đủ 8 KB |
| `0x4000_0000` 64 KB | Cầu AXI→APB | bus ngoại vi, mỗi slave 4 KB (bảng dưới) |
| `0x5000_0000` 64 KB | SHA-256 | thanh ghi ở `0x00`–`0x6C`, xem `SHA256_Register_Map.md`. Offset `0x100`–`0xFFFF`: đọc 0, ghi bỏ qua (không alias) |
| `0x6000_0000` | (bỏ) | Cửa sổ ROM App đã bỏ ngày 02/12 (M7): đọc và ghi đều `DECERR`. Ảnh flash chỉ đọc được qua SPI |
| `0x2000_0000` 4 KB | IMEM | bộ nhớ lệnh của lõi App. Lõi Master ghi cả từ và đọc được khi lõi App còn reset. Đã nhả: `SLVERR`, đọc ra 0. Ghi byte hoặc nửa từ: `SLVERR`. Từ `0x2000_1000` trở lên → `DECERR` |
| `0x2001_0000` 4 KB | Firewall tới RAM App | lõi Master đọc, ghi (cả theo byte) RAM App khi lõi App còn reset. Đã nhả hoặc Boot Guard đang xóa: `SLVERR`, đọc ra 0. Từ `0x2001_1000` trở lên → `DECERR` |
| `0x2002_0000` 4 KB | SPI (flash) | thanh ghi của bộ điều khiển SPI, bảng ở mục SPI bên dưới. Cùng luật với Firewall: lõi Master dùng khi lõi App còn reset, sau đó `SLVERR` và đọc ra 0. Từ `0x2003_0000` trở lên → `DECERR` |
| còn lại | default slave | `DECERR`, không treo bus |

## Bus ngoại vi APB (`0x4000_0000`)

| Địa chỉ | Khối | Trạng thái |
| --- | --- | --- |
| `0x4000_0000` | SYSCSR | Có (Tuần 8) |
| `0x4000_1000` | UART0 | Có (Tuần 8) |
| `0x4000_2000`, `0x4000_3000` | (trống, GPIO0 và TIMER0 đã bỏ) | `SLVERR` |
| `0x4000_4000` | WDT | Có (Tuần 8) |
| `0x4000_5000` | PLIC-lite | Có (Tuần 8) |
| `0x4000_6000` | MAILBOX (phía Secure) | Có (Tuần 8) |
| `0x4000_7000` trở đi | (ngoài slave cuối) | `SLVERR` |

Cửa sổ chưa có slave trả `SLVERR`. Offset chưa dùng trong một cửa sổ có slave: đọc ra 0, ghi bị bỏ qua (OKAY).

## SYSCSR (`0x4000_0000`)

| Offset | Tên | Truy cập | Mô tả |
| --- | --- | --- | --- |
| `0x00` | APP_CTRL | RW | bit0 `APP_RUN`: 1 = nhả reset App Core, 0 = giữ reset |
| `0x04` | CHIP_ID | RO | `0x4852_4F54` ("HROT") |
| `0x08` | VERSION | RO | `0x0002_0000` |
| `0x0C` | BOOT_STRAP | RO | [3:0] chân boot strap, chốt lúc reset |
| `0x10` | RST_CAUSE | RW1C | bit0 POR, bit1 WDT, bit2 SW. Chỉ POR hoặc ghi 1 mới xóa (còn nguyên sau SW/WDT reset) |
| `0x14` | SW_RESET | WO | ghi `0x5A5A_0001` → reset toàn thế giới Secure (App bị giữ reset lại) |
| `0x18` | BUS_ERR | RW1C | Lỗi bus đầu tiên của Master kể từ lần xóa gần nhất: bit0 `VALID`, bit1 `WRITE` (1 = ghi), [3:2] `RESP` (2 = SLVERR, 3 = DECERR), bit4 `OVERFLOW` (có thêm lỗi sau lỗi đầu). Ghi 1 vào bit0 để xóa cả thanh ghi |
| `0x1C` | BUS_ERR_ADDR | RO | Địa chỉ của lỗi đang giữ trong BUS_ERR |
| `0x20` | GUARD | RW | Boot Guard. Ghi 1 vào bit0 `LOCK`: giữ App Core trong reset tới khi bật lại nguồn (POR), mặc kệ `APP_CTRL` và mọi SW/WDT reset, đồng thời xóa toàn bộ RAM App. Đọc: bit0 `LOCK`, bit1 `ZERO_BUSY`, bit2 `ZERO_DONE`. Không có cách mở khóa bằng phần mềm |
| `0x28` | BOOT_STATUS | RW | [7:0] mã kết quả secure boot, ra chân `boot_status` (LED). Về `0x00` khi reset hệ thống |

## UART0 (`0x4000_1000`) — 8N1, lấy mẫu 16x, FIFO TX/RX 8 byte

| Offset | Tên | Truy cập | Mô tả |
| --- | --- | --- | --- |
| `0x00` | TXDATA | WO | [7:0] đẩy vào FIFO TX (bỏ qua nếu đầy) |
| `0x04` | RXDATA | RO | [7:0] lấy từ FIFO RX (đọc = pop), bit31 = 1 nếu FIFO rỗng |
| `0x08` | STATUS | RO / W1C | bit0 TX_FULL, bit1 TX_IDLE, bit2 RX_VALID, bit3 RX_OVERRUN (W1C), bit4 FRAME_ERR (W1C) |
| `0x0C` | BAUD_DIV | RW | `f_clk / (16 × baud) − 1`. Mặc định 26 = 115200 baud @ 50 MHz. Có hiệu lực ngay |
| `0x10` | IRQ_EN | RW | bit0 ngắt khi RX_VALID, bit1 ngắt khi TX_IDLE |

## SPI (Secure `0x2002_0000`, App `0x4000_4000`)

Bộ điều khiển một flash, mode 0 (SCK nghỉ ở mức thấp, MOSI đổi ở cạnh xuống, MISO lấy mẫu ở cạnh lên), MSB trước, một chân chọn chip. Phần cứng dịch 1 hoặc 4 byte mỗi lần, firmware lo các byte lệnh (`fw/hal/spi.c`). `SoC_Top` có 4 chân SPI (`spi_sck`, `spi_cs_n`, `spi_mosi`, `spi_miso`). Flash hiện là ROM App sau một mặt tiền nối tiếp (`rtl/mem/SPI_Flash_ROM.v` chứa `SPI_Flash_Model.v` và ROM), đặt ngoài `SoC_Top`, trong từng top FPGA và testbench, chưa nối flash thật trên board. Mô hình hiểu lệnh đọc `03h`, địa chỉ 24 bit, byte ra liên tục với địa chỉ tự tăng, như mục 8.2.6 của datasheet W25Q32FV Rev J. Lệnh khác thì MISO giữ 0.

| Offset | Tên | Truy cập | Mô tả |
| --- | --- | --- | --- |
| `0x00` | CTRL | RW | bit0 `CS`: 1 = kéo /CS xuống thấp |
| `0x04` | TXDATA | WO | [7:0] gửi một byte và nhận một byte. Bỏ qua khi `BUSY` |
| `0x08` | TXWORD | WO | [31:0] gửi bốn byte (byte 0 ở [7:0] đi trước), nhận bốn byte. Bỏ qua khi `BUSY` |
| `0x0C` | RXDATA | RO | byte (ở [7:0]) hoặc từ nhận được ở lần truyền cuối, byte 0 ở [7:0] |
| `0x10` | STATUS | RO | bit0 `BUSY` |
| `0x14` | CLKDIV | RW | [7:0] nửa chu kỳ SCK là `CLKDIV + 1` chu kỳ clk, reset 5 |

Ngoài reset hệ thống, SPI còn được reset một chu kỳ mỗi lần lõi App được nhả và mỗi lần lõi App bị giữ lại (từ 03/12). Vì vậy CS, CLKDIV và các byte nhận cuối cùng của vùng này không sang được vùng kia.

Mô hình flash (`SPI_Flash_Model`, ngoài `SoC_Top`) trả lời chậm 3 chu kỳ clk sau mỗi cạnh SCK và MISO còn qua hai tầng đồng bộ, nên nửa chu kỳ SCK phải từ 6 chu kỳ clk, tức `CLKDIV` từ 5. Flash thật chịu được nhanh hơn (tới 50 MHz với W25Q32FV).

## WDT (`0x4000_4000`)

| Offset | Tên | Truy cập | Mô tả |
| --- | --- | --- | --- |
| `0x00` | CTRL | RW | bit0 `EN`: ghi 1 để bật (nạp COUNT = LOAD). Đã bật thì chỉ reset mới tắt. bit1 `WARN` (chỉ đọc, từ 01/12, P-38): `EN` và COUNT ≤ LOAD/2, KICK xóa, nối ra PLIC-lite nguồn 1 |
| `0x04` | LOAD | RW | Số chu kỳ tới hạn, mặc định 50.000.000 (1 s @ 50 MHz). Bị khóa khi `EN = 1` |
| `0x08` | COUNT | RO | Giá trị đếm hiện tại |
| `0x0C` | KICK | WO | Ghi `0x5A5A_0002` → nạp lại COUNT = LOAD. Giá trị khác bị bỏ qua |

COUNT về 0 khi đang bật → reset toàn thế giới Secure qua SYSCSR, `RST_CAUSE.WDT = 1`.

## PLIC-lite (`0x4000_5000`) — 8 nguồn mức, nguồn có chỉ số nhỏ nhất thắng

| Offset | Tên | Truy cập | Mô tả |
| --- | --- | --- | --- |
| `0x00` | PENDING | RO | [7:0] trạng thái thô của các nguồn |
| `0x04` | ENABLE | RW | [7:0] bật từng nguồn |
| `0x08` | CLAIM | RO | 1 + chỉ số nguồn nhỏ nhất đang pending và được bật, 0 nếu không có |

Không có ưu tiên riêng, ngưỡng hay chốt claim: nguồn còn pending tới khi thiết bị của nó tự xóa. `irq_ext` = OR của (PENDING & ENABLE), nối vào `irq_ext` của lõi Master (nối từ 27/10, P-14, I-01).

## Mailbox (Secure `0x4000_6000`, App `0x4000_3000` trên bus App)

Cầu dữ liệu giữa hai thế giới lúc đang chạy (IMEM chỉ nạp khi lõi App còn reset): mỗi chiều một từ 32-bit kèm cờ FULL, và một vùng đệm burst 32 từ (128 byte, N-47). Hai phía có cùng bố cục thanh ghi. Đường một từ và đường burst độc lập nhau.

| Offset | Tên | Truy cập | Mô tả |
| --- | --- | --- | --- |
| `0x00` | OUT | RW | Ghi để gửi một từ sang phía kia. Bị bỏ qua khi `OUT_FULL` = 1 |
| `0x04` | IN | RO | Từ phía kia gửi sang. Đọc xong thì xóa `IN_FULL` |
| `0x08` | STATUS | RO | bit0 `IN_FULL` (có từ đang chờ tôi), bit1 `OUT_FULL` (từ của tôi chưa được đọc), bit2 `BIN_FULL` (có burst đang chờ tôi), bit3 `BOUT_FULL` (burst của tôi chưa được nhả) |
| `0x0C` | IRQ_EN | RW | bit0: ngắt khi `IN_FULL`, bit1: ngắt khi `BIN_FULL` |
| `0x10` | BLEN | RW | Ghi n (1 tới 32): gửi n từ đầu của vùng đệm TX của tôi thành một burst. Bị bỏ qua khi `BOUT_FULL` = 1 hoặc n ngoài 1 tới 32. Đọc: n của burst đang chờ tôi, không có thì 0 |
| `0x14` | BACK | WO | Ghi bất kỳ: nhả burst tôi đã nhận (xóa `BIN_FULL`, bên gửi được gửi tiếp) |
| `0x80` - `0xFF` | TXBUF | WO | Vùng đệm TX của tôi, 32 từ. Ghi bị bỏ qua khi `BOUT_FULL` = 1 (bên kia có thể đang đọc). Đọc ra 0. Tôn trọng byte strobe |
| `0x100` - `0x17F` | RXBUF | RO | Vùng đệm TX của bên kia, tức burst đang chờ tôi. Ghi bị bỏ qua |

Quy trình gửi burst: đợi `BOUT_FULL` = 0, ghi n từ vào `TXBUF`, ghi n vào `BLEN`. Bên nhận thấy `BIN_FULL` (hoặc ngắt), đọc `BLEN`, đọc n từ ở `RXBUF`, ghi `BACK`. Khung của giao thức Ascon (`Mailbox_Ascon_Protocol.md`) không đổi, burst chỉ chuyển nhiều từ một lần. Một khung dài nhất 73 từ nên đi trong tối đa 3 burst. Phía nhận chưa dùng burst thì mọi thứ chạy như cũ qua `OUT` và `IN`. Hai vùng đệm là 2.048 flip-flop có reset, đọc kết hợp (chưa đo diện tích).

## Thế giới App (chỉ lõi App thấy)

Bus AXI4-Lite riêng, một master là lõi App (từ M2).

| Địa chỉ | Khối |
| --- | --- |
| `0x1000_0000` 4 KB | RAM App |
| `0x4000_0000` | UART1 (cùng bố cục UART0) |
| `0x4000_1000` | GPIO1 (mục GPIO1 bên dưới) |
| `0x4000_2000` | TIMER1 (mục TIMER1 bên dưới) |
| `0x4000_3000` | MAILBOX (phía App) |
| `0x4000_4000` | SPI (mục SPI bên dưới, lõi App dùng khi đã chạy) |
| `0x4000_5000` tới `0x4000_FFFF` | `SLVERR` |
| địa chỉ khác | `DECERR` |

Lõi App không có đường nào sang bus Secure. Load hoặc store nhận `SLVERR`, `DECERR` thì lõi App trap (`mcause` 5 hoặc 7). Không còn alias RAM. Mỗi truy cập tốn vài chu kỳ, lõi chờ bằng `bus_stall`. Cả bus được giữ reset cùng lõi App. Boot Guard xóa RAM App khi `LOCK`.

## GPIO1 (App, `0x4000_1000`) — 8 ra, 8 vào

| Offset | Tên | Truy cập | Mô tả |
| --- | --- | --- | --- |
| `0x00` | DATA_OUT | RW | [7:0] → chân `gpio1_o` (LED) |
| `0x04` | DATA_IN | RO | [7:0] ← chân `gpio1_i`, đã đồng bộ 2 tầng |
| `0x08` | IRQ_EN | RW | [7:0] bật ngắt cạnh lên theo từng chân |
| `0x0C` | IRQ_STAT | W1C | [7:0] chân đã có cạnh lên |

## TIMER1 (App, `0x4000_2000`) — kiểu CLINT, `mtime` tăng mỗi chu kỳ clk

| Offset | Tên | Truy cập | Mô tả |
| --- | --- | --- | --- |
| `0x00` | MTIME_LO | RW | `mtime[31:0]` |
| `0x04` | MTIME_HI | RW | `mtime[63:32]`. Đọc 64-bit: HI → LO → HI, đọc lại nếu HI đổi |
| `0x08` | MTIMECMP_LO | RW | `mtimecmp[31:0]` |
| `0x0C` | MTIMECMP_HI | RW | `mtimecmp[63:32]`. Reset = toàn 1 (không ngắt sau reset) |

Chỉ ghi cả word 32-bit. `timer1_irq` mức cao khi `mtime >= mtimecmp` (trễ 1 chu kỳ). Xóa ngắt bằng cách ghi `mtimecmp` mới.
Khi đặt `mtimecmp` 64-bit, ghi `MTIMECMP_HI = 0xFFFF_FFFF` trước, rồi LO, rồi HI thật, để tránh ngắt giả giữa chừng.

## Ngắt

| Nguồn | Tín hiệu | Đích |
| --- | --- | --- |
| UART0 | `uart0_irq` | PLIC-lite nguồn 0 |
| WDT sắp hết giờ (P-38) | `wdt_warn` | PLIC-lite nguồn 1, đánh thức lõi Secure đang ngủ để đá WDT |
| Mailbox (từ App đang chờ) | `mbox_irq_s` | PLIC-lite nguồn 3 (nguồn 2 để trống) |
| (không có) | | `irq_timer` của lõi Master nối 0 (phía Secure không còn timer) |
| PLIC-lite | `plic_irq` | `irq_ext` của lõi Master (nối từ 27/10, I-01) |
| TIMER1 | `timer1_irq` | `irq_timer` của lõi App (nối từ 27/10) |
| UART1, GPIO1, Mailbox (từ Secure đang chờ) | OR của `uart1_irq`, `gpio1_irq`, `mbox_irq_a` | `irq_ext` của lõi App (nối từ 27/10) |

## Kiến trúc hai vùng theo slide Proposal (đang thiết kế)

Các bảng ở trên mô tả RTL hiện tại. Mục này là đặc tả cho phần chưa nối vào `SoC_Top`. Chốt ngày 30/11.

### Hai bus và Firewall

| Phía | Bus | Khối |
| --- | --- | --- |
| Secure | AXI4-Lite | Lõi Secure, Secure ROM 16 KB, Secure RAM 8 KB, SHA-256, SYSCSR, UART0, WDT, PLIC-lite |
| Normal | AXI4-Lite | Lõi Main, RAM Normal, ROM (SPI), UART1, GPIO1, TIMER1 |
| Ranh giới | | Firewall, Mailbox |

Firewall (`rtl/bus/Firewall.v`, từ M3) chọn chủ ở cổng thanh ghi của khối đích, không phải trên bus Normal, nên không có giao dịch nào bị cắt ngang. Hiện cho lõi Secure đọc, ghi RAM App khi lõi App còn bị giữ reset, IMEM tự chặn theo cùng luật. Thanh ghi SPI đi qua một Firewall thứ hai ở `0x2002_0000`, cùng luật. Lõi Main không có đường vào bus Secure.

### IMEM (`rtl/mem/IMEM.v`, đã nối vào `SoC_Top` từ M1)

| Trạng thái lõi Main | Secure ghi cả từ | Secure ghi byte, nửa từ | Secure đọc | Lõi Main |
| --- | --- | --- | --- | --- |
| Còn reset | OKAY | `SLVERR`, không đổi dữ liệu | OKAY | Không chạy |
| Đã được nhả | `SLVERR`, không đổi dữ liệu | `SLVERR` | `SLVERR` | Chỉ lấy lệnh |

IMEM rộng 4 KB, đọc ở cạnh lên, dữ liệu có sau 1 chu kỳ. Khi lấy lệnh, IMEM đọc trước từ kế tiếp: lệnh liền nhau hoặc lõi đứng yên không phải chờ, lệnh nhảy chờ 1 chu kỳ qua `instr_stall` (I-09). Lệnh lấy ngoài `0x0000_0000`..`0x0000_0FFF` trả về từ `0x0000_0000`, lõi coi là lệnh không hợp lệ (`mcause` 2).

### Bus phía Normal

| Địa chỉ | Khối | Ghi chú |
| --- | --- | --- |
| `0x1000_0000` 4 KB | RAM Normal | Cùng địa chỉ với `fw/app/app.ld` |
| `0x4000_0000` | UART1 | |
| `0x4000_1000` | GPIO1 | |
| `0x4000_2000` | TIMER1 | |
| `0x4000_3000` | MAILBOX (phía Normal) | |
| ROM (SPI) | | Địa chỉ: TBD |
| Địa chỉ khác | (không có) | Lỗi bus nối vào `data_err` của lõi Main |

Bốn nguồn ngắt của phía Normal nối OR như hiện tại, không thêm bộ điều khiển ngắt.

### Trình tự khởi động

Lõi Secure đọc gói firmware từ ROM (SPI) vào Secure RAM, kiểm HMAC-SHA256 với KEY và kiểm số phiên bản, chép lệnh vào IMEM và dữ liệu vào RAM Normal, rồi nhả lõi Main. Kiểm sai thì giữ lõi Main trong reset. Định dạng gói ở `fw/hal/fw_image.h`.

Hiện tại (02/12): ROM App 4 KB đóng vai flash, nằm sau `SPI_Flash_Model` ngoài `SoC_Top` (`SPI_Flash_ROM`), và chứa gói firmware đã ký (header, lệnh, dữ liệu, tag). Lõi Master đọc gói qua SPI (`spi_flash_read`, M4): đọc header 32 byte trước, header sai thì dừng, đúng thì đọc tiếp đúng phần lệnh, dữ liệu và tag, không đọc phần trống sau tag. Firmware tính HMAC-SHA256 trên bản chép trong Secure RAM và so với tag, kiểm phiên bản với `FW_IMAGE_MIN_VERSION`, ghi đoạn dữ liệu (`.rodata` và `.data` của App, tối đa 1 KB) vào đầu RAM App qua Firewall `0x2001_0000` (P-25), chép đoạn lệnh vào IMEM (phần còn lại của RAM App và IMEM ghi 0) rồi nhả lõi App.

### Mã hóa dữ liệu qua mailbox

Ascon-AEAD128 (NIST SP 800-232) làm bằng firmware trên lõi Secure. Khóa chỉ nằm bên Secure.
