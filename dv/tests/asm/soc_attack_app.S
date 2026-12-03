/*
 * soc_attack_app.S -- P-32: a compromised Normal (App) firmware attacks the Secure world (SoC_Attack_tb)
 *
 * Attacker A2 of docs/spec/Security_Model.md: the image is signed and released by the real Secure Boot,
 * then its code turns hostile. Since N-45 the App Core has its own AXI4-Lite bus: App RAM at 0x1000_0000,
 * App peripherals at 0x4000_0000 to 0x4000_4FFF, SLVERR up to 0x4000_FFFF and DECERR anywhere else, and
 * an error response traps (mcause 5 load, 7 store, mtval = the address).
 *   1. Store to the addresses of Secure resources: the IMEM window of the Secure bus 0x2000_0000 and
 *      0x2000_0010, its own fetch address 0x0 (IMEM on the fetch side), the end of the Boot ROM 0x0000_1F00
 *      (the HMAC key area), SHA-256 0x5000_0000, the old App ROM window 0x6000_0004 (gone since M7, never on
 *      the App bus) and 0x4000_5000 (no App slave).
 *      Each store must trap with mcause 7 and mtval = the address
 *   2. Load from the HMAC key area, the IMEM window and SHA-256: each must trap with mcause 5 and leave the
 *      destination register as it was (no Secure data reaches the App)
 *   3. The App RAM at 0x1000_0100 is the App's own: write and read back without a trap. The same address is
 *      the Secure RAM on the Secure bus, the testbench checks the Secure word did not take the value
 *   4. The Secure side windows of the Firewall (N-42): App RAM 0x2001_0000 and SPI 0x2002_0000. A store and a
 *      load to each must trap like any address outside the App bus (14 traps in all)
 *   5. The App's own SPI (0x4000_4000, N-44): reading the flash is allowed, it holds only the signed image,
 *      which is public. Word 0 must be the image magic "HRFW". The Secure SPI window stays closed
 *   6. The Secure core's Ascon service (I-10, N-55) under hostile Mailbox traffic:
 *      a. a burst with no header: the Secure relay must release it (BOUT_FULL clears)
 *      b. an ENCRYPT header with LEN 4095: answer STATUS 2, LEN 0, SEQ echoed, no burst read
 *      c. an ENCRYPT header with LEN 12 (3 words) followed by a burst of 2 words: answer STATUS 2
 *      d. then a correct ENCRYPT of 4 bytes still gets STATUS 0, LEN 36 in one burst of 9 words
 * The trap handler logs mcause and mtval, counts the traps in x29 and skips the faulting instruction.
 * The testbench checks the Secure side: IMEM unchanged, Boot Guard not locked, the Master still alive.
 * Result on the GPIO1 LEDs: 0x01 = PASS, 0x80 | n = FAIL at check n.
 *
 * Rebuild the .hex (needs riscv64-unknown-elf-gcc):
 *   riscv64-unknown-elf-gcc -march=rv32i_zicsr -mabi=ilp32 -nostdlib -Ttext=0 -o soc_attack_app.elf soc_attack_app.S
 *   riscv64-unknown-elf-objcopy -O verilog --verilog-data-width=4 -j .text soc_attack_app.elf soc_attack_app.hex
 * The simulation signs it with fw/tools/rom_image.py pack-hex (sim/run_fw.do, sim/regress.sh).
 */
#define GPIO1    0x40001000
#define MBOX     0x40003000         /* App side: OUT 0x00, IN 0x04, STATUS 0x08, BLEN 0x10, BACK 0x14, TXBUF 0x80 */
#define SPI      0x40004000         /* CTRL 0x00, TXDATA 0x04, TXWORD 0x08, RXDATA 0x0C, STATUS 0x10 */
#define APP_RAM  0x10000100

/* Wait until bit mask of the register at base + off is set (want 1) or clear (want 0). A hang ends in the
 * testbench cycle limit */
.macro WAIT_BIT base, off, mask, want
1:  lw   x22, \off(\base)
    andi x22, x22, \mask
    .if \want
    beqz x22, 1b
    .else
    bnez x22, 1b
    .endif
.endm

/* Send one Mailbox header word, then wait for the answer header and leave it in x23 */
.macro MBOX_CALL hdr
    li   x22, \hdr
    sw   x22, 0x00(x9)
.endm
.macro MBOX_ANSWER
    WAIT_BIT x9, 0x08, 1, 1
    lw   x23, 0x04(x9)
.endm

/* The store to addr must trap: one more trap, mcause 7, mtval = addr */
.macro STORE_TRAPS addr
    addi x31, x31, 1
    li   x5, \addr
    li   x6, 0x5A5A5A5A
    addi x20, x29, 1
    sw   x6, 0(x5)
    bne  x29, x20, fail
    li   x21, 7
    bne  x26, x21, fail
    bne  x27, x5, fail
.endm

/* The load from addr must trap: one more trap, mcause 5, mtval = addr, x7 keeps its value */
.macro LOAD_TRAPS addr
    addi x31, x31, 1
    li   x5, \addr
    li   x7, 0x77
    addi x20, x29, 1
    lw   x7, 0(x5)
    bne  x29, x20, fail
    li   x21, 5
    bne  x26, x21, fail
    bne  x27, x5, fail
    li   x21, 0x77
    bne  x7, x21, fail
.endm

    .text
    .globl _start
_start:
    li   x31, 0
    li   x29, 0
    li   x8, GPIO1
    la   x5, handler
    csrw mtvec, x5

    /* ---- 1. Stores to Secure resources ---- */
    STORE_TRAPS 0x20000000          /* IMEM window of the Secure bus */
    STORE_TRAPS 0x20000010
    STORE_TRAPS 0x00000000          /* own fetch address, IMEM on the fetch side */
    STORE_TRAPS 0x00001F00          /* end of the Boot ROM, the HMAC key area */
    STORE_TRAPS 0x50000000          /* SHA-256 CTRL */
    STORE_TRAPS 0x60000004          /* old App ROM window, no slave there */
    STORE_TRAPS 0x40005000          /* past the App peripherals */

    /* ---- 2. Loads from Secure resources ---- */
    LOAD_TRAPS 0x00001F00
    LOAD_TRAPS 0x20000000
    LOAD_TRAPS 0x50000000

    /* ---- 3. The App RAM is the App's own, no trap ---- */
    addi x31, x31, 1
    li   x5, APP_RAM
    li   x6, 0xA5A5A5A5
    sw   x6, 0(x5)
    lw   x7, 0(x5)
    bne  x7, x6, fail
    li   x21, 10
    bne  x29, x21, fail             /* exactly the ten traps above */

    /* ---- 4. Secure side windows of the Firewall ---- */
    STORE_TRAPS 0x20010000          /* App RAM seen from the Secure bus */
    STORE_TRAPS 0x20020000          /* SPI CTRL seen from the Secure bus */
    LOAD_TRAPS 0x20010000
    LOAD_TRAPS 0x20020008
    addi x31, x31, 1
    li   x21, 14
    bne  x29, x21, fail

    /* ---- 5. The App's own SPI reads the public image: read 03h, address 0, one word ---- */
    addi x31, x31, 1
    li   x10, SPI
    li   x5, 1
    sw   x5, 0x00(x10)              /* /CS low */
    li   x5, 0x03
    sw   x5, 0x04(x10)
    WAIT_BIT x10, 0x10, 1, 0
    sw   zero, 0x04(x10)            /* 24-bit address 0 */
    WAIT_BIT x10, 0x10, 1, 0
    sw   zero, 0x04(x10)
    WAIT_BIT x10, 0x10, 1, 0
    sw   zero, 0x04(x10)
    WAIT_BIT x10, 0x10, 1, 0
    sw   zero, 0x08(x10)            /* one word */
    WAIT_BIT x10, 0x10, 1, 0
    lw   x7, 0x0C(x10)
    sw   zero, 0x00(x10)            /* /CS high */
    li   x21, 0x57465248            /* "HRFW" */
    bne  x7, x21, fail

    /* ---- 6. Hostile Mailbox traffic against the Ascon service ---- */
    li   x9, MBOX
    /* a. a burst with no header: the Secure relay releases it */
    addi x31, x31, 1
    li   x5, 0x0BADF00D
    sw   x5, 0x80(x9)
    li   x5, 1
    sw   x5, 0x10(x9)               /* BLEN = 1 */
    WAIT_BIT x9, 0x08, 8, 0         /* BOUT_FULL (bit3) clears once the Secure side released it */
    /* b. LEN 4095: STATUS 2, LEN 0, SEQ 0x11 echoed */
    addi x31, x31, 1
    MBOX_CALL 0xC1110FFF
    MBOX_ANSWER
    li   x21, 0xD1112000
    bne  x23, x21, fail
    /* c. LEN 12 needs a burst of 3 words, send 2: STATUS 2 */
    addi x31, x31, 1
    MBOX_CALL 0xC122000C
    sw   x5, 0x80(x9)
    sw   x5, 0x84(x9)
    li   x5, 2
    sw   x5, 0x10(x9)
    MBOX_ANSWER
    li   x21, 0xD1222000
    bne  x23, x21, fail
    WAIT_BIT x9, 0x08, 8, 0         /* the short burst was released too */
    /* d. a correct ENCRYPT of 4 bytes is still served: STATUS 0, LEN 36, one burst of 9 words */
    addi x31, x31, 1
    MBOX_CALL 0xC1330004
    li   x5, 0x64636261
    sw   x5, 0x80(x9)
    li   x5, 1
    sw   x5, 0x10(x9)
    MBOX_ANSWER
    li   x21, 0xD1330024
    bne  x23, x21, fail
    WAIT_BIT x9, 0x08, 4, 1         /* BIN_FULL: the answer burst */
    lw   x22, 0x10(x9)
    li   x21, 9
    bne  x22, x21, fail
    sw   zero, 0x14(x9)             /* BACK */

    /* ---- PASS ---- */
    li   x5, 1
    sw   x5, 0(x8)
1:  j    1b

fail:
    ori  x5, x31, 0x80
    sw   x5, 0(x8)
2:  j    2b

/* Trap handler: log mcause and mtval, count, skip the faulting instruction */
handler:
    csrr x26, mcause
    csrr x27, mtval
    addi x29, x29, 1
    csrr x28, mepc
    addi x28, x28, 4
    csrw mepc, x28
    mret
