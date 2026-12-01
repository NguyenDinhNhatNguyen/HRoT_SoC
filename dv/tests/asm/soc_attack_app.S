/*
 * soc_attack_app.S -- P-32: a compromised Normal (App) firmware attacks the Secure world (SoC_Attack_tb)
 *
 * Attacker A2 of docs/spec/Security_Model.md: the image is signed and released by the real Secure Boot,
 * then its code turns hostile. Since N-45 the App Core has its own AXI4-Lite bus: App RAM at 0x1000_0000,
 * App peripherals at 0x4000_0000 to 0x4000_4FFF, SLVERR up to 0x4000_FFFF and DECERR anywhere else, and
 * an error response traps (mcause 5 load, 7 store, mtval = the address).
 *   1. Store to the addresses of Secure resources: the IMEM window of the Secure bus 0x2000_0000 and
 *      0x2000_0010, its own fetch address 0x0 (IMEM on the fetch side), the end of the Boot ROM 0x0000_1F00
 *      (the HMAC key area), SHA-256 0x5000_0000, the App ROM 0x6000_0004 and 0x4000_5000 (no App slave).
 *      Each store must trap with mcause 7 and mtval = the address
 *   2. Load from the HMAC key area, the IMEM window and SHA-256: each must trap with mcause 5 and leave the
 *      destination register as it was (no Secure data reaches the App)
 *   3. The App RAM at 0x1000_0100 is the App's own: write and read back without a trap. The same address is
 *      the Secure RAM on the Secure bus, the testbench checks the Secure word did not take the value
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
#define APP_RAM  0x10000100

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
    STORE_TRAPS 0x60000004          /* App ROM, the image store */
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
