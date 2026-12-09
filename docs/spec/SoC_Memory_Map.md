# HRoT_SoC v2 — Address and register map

> Owner: Nguyên (RTL). Updated: 05/12/2026 (01/12: removed Secure DMA and Boot_Verifier, Secure zone ROM and RAM raised to 8 KB. 04/12, M9: Boot ROM raised to 16 KB. 05/12: `.noinit` epoch record at the start of the Secure RAM). Firmware/HAL take addresses from this file, its C version is `fw/hal/soc_map.h`.
> All registers are 32-bit, accessed as aligned words. APB peripherals respond immediately (0 wait states).

## Secure zone: Master bus (AXI4-Lite)

This bus has a single master, the Secure core.

| Address | Block | Notes |
| --- | --- | --- |
| `0x0000_0000` 16 KB | Boot ROM | port A: instruction fetch. Port B: the `lw` instruction can read the ROM, read-only, a write → `SLVERR` (to place `.rodata` and the HMAC key in ROM, I-03). An address from `0x0000_4000` up → `DECERR`, no alias. Loaded from `firmware_imem.hex`. Since 04/12 the ROM is 16 KB (firmware 8,713 bytes, with the M9 key exchange added). There is no golden hash any more: the firmware package carries its own HMAC tag, and the key is a firmware constant (`fw/secure_boot/fw_key.h`, test key) (P-25) |
| `0x1000_0000` 8 KB | Secure RAM | `.data/.bss`, stack (`firmware_dmem.hex`). `.rodata` is in the Boot ROM, not here. The first 12 bytes are `.noinit`: the boot epoch of `mbox_service.c`, which crt0 does not clear and no reset clears (05/12, L16, L18). An address from `0x1000_2000` up → `DECERR`. The linker uses the full 8 KB |
| `0x4000_0000` 64 KB | AXI→APB bridge | peripheral bus, 4 KB per slave (table below) |
| `0x5000_0000` 64 KB | SHA-256 | registers at `0x00`–`0x6C`, see `SHA256_Register_Map.md`. Offset `0x100`–`0xFFFF`: reads 0, writes ignored (no alias) |
| `0x6000_0000` | (removed) | The App ROM window was removed on 02/12 (M7): reads and writes both give `DECERR`. The flash image can only be read over SPI |
| `0x2000_0000` 4 KB | IMEM | instruction memory of the Main core. The Secure core can write whole words and read while the Main core is still in reset. After release: `SLVERR`, reads return 0. Byte or halfword write: `SLVERR`. An address from `0x2000_1000` up → `DECERR` |
| `0x2001_0000` 4 KB | Firewall to App RAM | the Secure core reads and writes (also by byte) the App RAM while the Main core is still in reset. After release, or while Boot Guard is clearing: `SLVERR`, reads return 0. An address from `0x2001_1000` up → `DECERR` |
| `0x2002_0000` 4 KB | SPI (flash) | registers of the SPI controller, table in the SPI section below. Same rule as the Firewall: the Secure core uses it while the Main core is still in reset, afterwards `SLVERR` and reads return 0. An address from `0x2003_0000` up → `DECERR` |
| the rest | default slave | `DECERR`, the bus does not hang |

## APB peripheral bus (`0x4000_0000`)

| Address | Block | Status |
| --- | --- | --- |
| `0x4000_0000` | SYSCSR | Yes (Week 8) |
| `0x4000_1000` | UART0 | Yes (Week 8) |
| `0x4000_2000`, `0x4000_3000` | (empty, GPIO0 and TIMER0 removed) | `SLVERR` |
| `0x4000_4000` | WDT | Yes (Week 8) |
| `0x4000_5000` | PLIC-lite | Yes (Week 8) |
| `0x4000_6000` | MAILBOX (Secure side) | Yes (Week 8) |
| `0x4000_7000` onward | (beyond the last slave) | `SLVERR` |

A window without a slave returns `SLVERR`. An unused offset inside a window that has a slave: reads return 0, writes are ignored (OKAY).

## SYSCSR (`0x4000_0000`)

| Offset | Name | Access | Description |
| --- | --- | --- | --- |
| `0x00` | APP_CTRL | RW | bit0 `APP_RUN`: 1 = release the reset of the Main core, 0 = hold the reset |
| `0x04` | CHIP_ID | RO | `0x4852_4F54` ("HROT") |
| `0x08` | VERSION | RO | `0x0002_0000` |
| `0x0C` | BOOT_STRAP | RO | [3:0] boot strap pins, latched at reset |
| `0x10` | RST_CAUSE | RW1C | bit0 POR, bit1 WDT, bit2 SW. Only POR or a write of 1 clears it (it survives an SW/WDT reset) |
| `0x14` | SW_RESET | WO | write `0x5A5A_0001` → reset the whole Secure zone (the Main core is held in reset again) |
| `0x18` | BUS_ERR | RW1C | First bus error of the Master since the last clear: bit0 `VALID`, bit1 `WRITE` (1 = write), [3:2] `RESP` (2 = SLVERR, 3 = DECERR), bit4 `OVERFLOW` (more errors after the first one). Write 1 to bit0 to clear the whole register |
| `0x1C` | BUS_ERR_ADDR | RO | Address of the error held in BUS_ERR |
| `0x20` | GUARD | RW | Boot Guard. Write 1 to bit0 `LOCK`: hold the Main core in reset until the power is cycled (POR), regardless of `APP_CTRL` and of any SW/WDT reset, and clear the whole App RAM. Read: bit0 `LOCK`, bit1 `ZERO_BUSY`, bit2 `ZERO_DONE`. There is no way to unlock it by software |
| `0x28` | BOOT_STATUS | RW | [7:0] secure boot result code, driven to the `boot_status` pins (LED). Returns to `0x00` on a system reset |

## UART0 (`0x4000_1000`) — 8N1, 16x sampling, 8-byte TX/RX FIFO

| Offset | Name | Access | Description |
| --- | --- | --- | --- |
| `0x00` | TXDATA | WO | [7:0] push into the TX FIFO (ignored if full) |
| `0x04` | RXDATA | RO | [7:0] take from the RX FIFO (read = pop), bit31 = 1 if the FIFO is empty |
| `0x08` | STATUS | RO / W1C | bit0 TX_FULL, bit1 TX_IDLE, bit2 RX_VALID, bit3 RX_OVERRUN (W1C), bit4 FRAME_ERR (W1C) |
| `0x0C` | BAUD_DIV | RW | `f_clk / (16 × baud) − 1`. Default 26 = 115200 baud @ 50 MHz. Takes effect immediately |
| `0x10` | IRQ_EN | RW | bit0 interrupt on RX_VALID, bit1 interrupt on TX_IDLE |

## SPI (Secure `0x2002_0000`, App `0x4000_4000`)

A single-flash controller, mode 0 (SCK idles low, MOSI changes on the falling edge, MISO is sampled on the rising edge), MSB first, one chip select pin. The hardware shifts 1 or 4 bytes at a time, the firmware handles the command bytes (`fw/hal/spi.c`). `SoC_Top` has 4 SPI pins (`spi_sck`, `spi_cs_n`, `spi_mosi`, `spi_miso`). The flash is currently the App ROM behind a serial front end (`rtl/mem/SPI_Flash_ROM.v` contains `SPI_Flash_Model.v` and the ROM), placed outside `SoC_Top`, in each FPGA top and testbench, and no real flash is connected on the board yet. The model understands the read command `03h`, a 24-bit address, and a continuous byte output with auto-incrementing address, as in section 8.2.6 of the W25Q32FV Rev J datasheet. For any other command MISO stays 0.

| Offset | Name | Access | Description |
| --- | --- | --- | --- |
| `0x00` | CTRL | RW | bit0 `CS`: 1 = pull /CS low |
| `0x04` | TXDATA | WO | [7:0] send one byte and receive one byte. Ignored while `BUSY` |
| `0x08` | TXWORD | WO | [31:0] send four bytes (byte 0 at [7:0] goes first), receive four bytes. Ignored while `BUSY` |
| `0x0C` | RXDATA | RO | the byte (at [7:0]) or word received in the last transfer, byte 0 at [7:0] |
| `0x10` | STATUS | RO | bit0 `BUSY` |
| `0x14` | CLKDIV | RW | [7:0] a half SCK period is `CLKDIV + 1` clk cycles, reset 5 |

Besides the system reset, the SPI is also reset for one cycle each time the Main core is released and each time the Main core is held again (since 03/12). So CS, CLKDIV and the last received bytes of one zone do not pass to the other zone.

The flash model (`SPI_Flash_Model`, outside `SoC_Top`) answers 3 clk cycles late after each SCK edge and MISO also passes two synchronizer stages, so a half SCK period must be at least 6 clk cycles, that is `CLKDIV` from 5. A real flash can run faster (up to 50 MHz with the W25Q32FV).

## WDT (`0x4000_4000`)

| Offset | Name | Access | Description |
| --- | --- | --- | --- |
| `0x00` | CTRL | RW | bit0 `EN`: write 1 to enable (load COUNT = LOAD). Once enabled, only a reset disables it. bit1 `WARN` (read-only, since 01/12, P-38): `EN` and COUNT ≤ LOAD/2, cleared by KICK, wired to PLIC-lite source 1 |
| `0x04` | LOAD | RW | Number of cycles to the timeout, default 50,000,000 (1 s @ 50 MHz). Locked while `EN = 1` |
| `0x08` | COUNT | RO | Current count value |
| `0x0C` | KICK | WO | Write `0x5A5A_0002` → reload COUNT = LOAD. Any other value is ignored |

When COUNT reaches 0 while enabled → reset the whole Secure zone through SYSCSR, `RST_CAUSE.WDT = 1`.

## PLIC-lite (`0x4000_5000`) — 8 level sources, the source with the lowest index wins

| Offset | Name | Access | Description |
| --- | --- | --- | --- |
| `0x00` | PENDING | RO | [7:0] raw state of the sources |
| `0x04` | ENABLE | RW | [7:0] enable each source |
| `0x08` | CLAIM | RO | 1 + the index of the lowest source that is pending and enabled, 0 if there is none |

There is no per-source priority, threshold or claim latch: a source stays pending until its device clears it. `irq_ext` = OR of (PENDING & ENABLE), connected to `irq_ext` of the Secure core (connected since 27/10, P-14, I-01).

## Mailbox (Secure `0x4000_6000`, App `0x4000_3000` on the App bus)

A data bridge between the two zones at run time (IMEM is loaded only while the Main core is still in reset): one 32-bit word per direction with a FULL flag, and a 32-word burst buffer (128 bytes, N-47). Both sides have the same register layout. The single-word path and the burst path are independent.

| Offset | Name | Access | Description |
| --- | --- | --- | --- |
| `0x00` | OUT | RW | Write to send one word to the other side. Ignored while `OUT_FULL` = 1 |
| `0x04` | IN | RO | The word sent by the other side. Reading it clears `IN_FULL` |
| `0x08` | STATUS | RO | bit0 `IN_FULL` (a word is waiting for me), bit1 `OUT_FULL` (my word has not been read yet), bit2 `BIN_FULL` (a burst is waiting for me), bit3 `BOUT_FULL` (my burst has not been released yet) |
| `0x0C` | IRQ_EN | RW | bit0: interrupt on `IN_FULL`, bit1: interrupt on `BIN_FULL` |
| `0x10` | BLEN | RW | Write n (1 to 32): send the first n words of my TX buffer as one burst. Ignored while `BOUT_FULL` = 1 or when n is outside 1 to 32. Read: n of the burst waiting for me, 0 if there is none |
| `0x14` | BACK | WO | Any write: release the burst I received (clears `BIN_FULL`, the sender may send again) |
| `0x80` - `0xFF` | TXBUF | WO | My TX buffer, 32 words. Writes are ignored while `BOUT_FULL` = 1 (the other side may be reading). Reads return 0. Byte strobes are honored |
| `0x100` - `0x17F` | RXBUF | RO | The TX buffer of the other side, that is the burst waiting for me. Writes are ignored |

Burst send procedure: wait for `BOUT_FULL` = 0, write n words to `TXBUF`, write n to `BLEN`. The receiver sees `BIN_FULL` (or the interrupt), reads `BLEN`, reads n words at `RXBUF`, writes `BACK`. The frame of the Ascon protocol (`Mailbox_Ascon_Protocol.md`) is unchanged, a burst only moves several words at once. The longest frame is 73 words, so it goes in at most 3 bursts. If the receiving side does not use bursts yet, everything works as before through `OUT` and `IN`. The two buffers are 2,048 flip-flops with reset, read combinationally (area not measured yet).

## App zone (seen only by the Main core)

A separate AXI4-Lite bus, with one master, the Main core (since M2).

| Address | Block |
| --- | --- |
| `0x1000_0000` 4 KB | App RAM |
| `0x4000_0000` | UART1 (same layout as UART0) |
| `0x4000_1000` | GPIO1 (GPIO1 section below) |
| `0x4000_2000` | TIMER1 (TIMER1 section below) |
| `0x4000_3000` | MAILBOX (App side) |
| `0x4000_4000` | SPI (SPI section below, used by the Main core once it is running) |
| `0x4000_5000` to `0x4000_FFFF` | `SLVERR` |
| other addresses | `DECERR` |

The Main core has no path to the Secure bus. A load or store that gets `SLVERR` or `DECERR` makes the Main core trap (`mcause` 5 or 7). There is no RAM alias any more. Each access takes a few cycles, and the core waits with `bus_stall`. The whole bus is held in reset together with the Main core. Boot Guard clears the App RAM on `LOCK`.

## GPIO1 (App, `0x4000_1000`) — 8 outputs, 8 inputs

| Offset | Name | Access | Description |
| --- | --- | --- | --- |
| `0x00` | DATA_OUT | RW | [7:0] → pins `gpio1_o` (LED) |
| `0x04` | DATA_IN | RO | [7:0] ← pins `gpio1_i`, synchronized with 2 stages |
| `0x08` | IRQ_EN | RW | [7:0] enable the rising-edge interrupt per pin |
| `0x0C` | IRQ_STAT | W1C | [7:0] pins that had a rising edge |

## TIMER1 (App, `0x4000_2000`) — CLINT style, `mtime` increments every clk cycle

| Offset | Name | Access | Description |
| --- | --- | --- | --- |
| `0x00` | MTIME_LO | RW | `mtime[31:0]` |
| `0x04` | MTIME_HI | RW | `mtime[63:32]`. 64-bit read: HI → LO → HI, read again if HI changed |
| `0x08` | MTIMECMP_LO | RW | `mtimecmp[31:0]` |
| `0x0C` | MTIMECMP_HI | RW | `mtimecmp[63:32]`. Reset = all ones (no interrupt after reset) |

Only whole 32-bit word writes. `timer1_irq` is high when `mtime >= mtimecmp` (1 cycle late). Clear the interrupt by writing a new `mtimecmp`.
When setting a 64-bit `mtimecmp`, write `MTIMECMP_HI = 0xFFFF_FFFF` first, then LO, then the real HI, to avoid a false interrupt in between.

## Interrupts

| Source | Signal | Destination |
| --- | --- | --- |
| UART0 | `uart0_irq` | PLIC-lite source 0 |
| WDT about to expire (P-38) | `wdt_warn` | PLIC-lite source 1, wakes the sleeping Secure core to kick the WDT |
| Mailbox (from the App, waiting) | `mbox_irq_s` | PLIC-lite source 3 (source 2 is left empty) |
| (none) | | `irq_timer` of the Secure core is tied to 0 (the Secure side has no timer any more) |
| PLIC-lite | `plic_irq` | `irq_ext` of the Secure core (connected since 27/10, I-01) |
| TIMER1 | `timer1_irq` | `irq_timer` of the Main core (connected since 27/10) |
| UART1, GPIO1, Mailbox (from the Secure side, waiting) | OR of `uart1_irq`, `gpio1_irq`, `mbox_irq_a` | `irq_ext` of the Main core (connected since 27/10) |

## Two-zone architecture per the Proposal slide (under design)

The tables above describe the current RTL. This section is the specification of the part not yet connected to `SoC_Top`. Fixed on 30/11.

### Two buses and the Firewall

| Side | Bus | Blocks |
| --- | --- | --- |
| Secure | AXI4-Lite | Secure core, Secure ROM 16 KB, Secure RAM 8 KB, SHA-256, SYSCSR, UART0, WDT, PLIC-lite |
| Normal | AXI4-Lite | Main core, Normal RAM, ROM (SPI), UART1, GPIO1, TIMER1 |
| Boundary | | Firewall, Mailbox |

The Firewall (`rtl/bus/Firewall.v`, since M3) selects the owner at the register port of the target block, not on the Normal bus, so no transaction is cut in the middle. For now it lets the Secure core read and write the App RAM while the Main core is held in reset, and IMEM blocks itself by the same rule. The SPI registers go through a second Firewall at `0x2002_0000`, with the same rule. The Main core has no path into the Secure bus.

### IMEM (`rtl/mem/IMEM.v`, connected to `SoC_Top` since M1)

| State of the Main core | Secure writes a whole word | Secure writes a byte or halfword | Secure reads | Main core |
| --- | --- | --- | --- | --- |
| Still in reset | OKAY | `SLVERR`, data unchanged | OKAY | Not running |
| Released | `SLVERR`, data unchanged | `SLVERR` | `SLVERR` | Instruction fetch only |

IMEM is 4 KB wide, reads on the rising edge, data is available after 1 cycle. On an instruction fetch, IMEM reads the next word ahead: sequential instructions, or a core that stands still, do not wait, a jump waits 1 cycle through `instr_stall` (I-09). A fetch outside `0x0000_0000`..`0x0000_0FFF` returns the word `0x0000_0000`, which the core treats as an illegal instruction (`mcause` 2).

### Normal side bus

| Address | Block | Notes |
| --- | --- | --- |
| `0x1000_0000` 4 KB | Normal RAM | Same address as `fw/app/app.ld` |
| `0x4000_0000` | UART1 | |
| `0x4000_1000` | GPIO1 | |
| `0x4000_2000` | TIMER1 | |
| `0x4000_3000` | MAILBOX (Normal side) | |
| ROM (SPI) | | Address: TBD |
| Other addresses | (none) | A bus error is wired to `data_err` of the Main core |

The four interrupt sources of the Normal side are ORed as they are now, no interrupt controller is added.

### Boot sequence

The Secure core reads the firmware package from the ROM (SPI) into the Secure RAM, checks HMAC-SHA256 with KEY and checks the version number, copies the instructions into IMEM and the data into the Normal RAM, then releases the Main core. If a check fails, the Main core stays in reset. The package format is in `fw/hal/fw_image.h`.

Current state (02/12): a 4 KB App ROM plays the flash, sits behind `SPI_Flash_Model` outside `SoC_Top` (`SPI_Flash_ROM`), and holds the signed firmware package (header, instructions, data, tag). The Secure core reads the package over SPI (`spi_flash_read`, M4): it reads the 32-byte header first, stops if the header is wrong, otherwise reads exactly the instruction part, the data part and the tag, and does not read the empty part after the tag. The firmware computes HMAC-SHA256 over the copy in the Secure RAM and compares it with the tag, checks the version against `FW_IMAGE_MIN_VERSION`, writes the data segment (`.rodata` and `.data` of the App, at most 1 KB) to the start of the App RAM through the Firewall `0x2001_0000` (P-25), copies the instruction segment into IMEM (the rest of the App RAM and IMEM is written with 0), then releases the Main core.

### Data encryption through the mailbox

Ascon-AEAD128 (NIST SP 800-232) is done by firmware on the Secure core. The key stays only on the Secure side.
