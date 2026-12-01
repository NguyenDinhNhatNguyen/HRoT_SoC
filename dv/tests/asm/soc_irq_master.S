/*
 * soc_irq_master.S -- P-14: interrupts of the Master Core on the whole SoC (Boot ROM of SoC_Irq_tb)
 *
 *   1. UART0 receive -> PLIC-lite source 0 -> irq_ext: the testbench sends a byte when the LEDs show 0xA1,
 *      mcause 0x8000000B, CLAIM = 1, PENDING gone once the handler has read the byte
 *   2. Mailbox: send 0x1234 to the App, release the App Core, the App answers 0x1235, which arrives
 *      through PLIC-lite source 3 (CLAIM = 4)
 * Result in SYSCSR.BOOT_STATUS (the LEDs): 0x01 = PASS, 0x80 | n = FAIL at step n.
 *
 * Registers: x31 step, x29 last mcause, x25 last CLAIM, x22 mailbox word, x21 UART byte.
 * x27 and x28 belong to the handler.
 *
 * Rebuild the .hex (needs riscv64-unknown-elf-gcc):
 *   riscv64-unknown-elf-gcc -march=rv32i_zicsr -mabi=ilp32 -nostdlib -Ttext=0 -o soc_irq_master.elf soc_irq_master.S
 *   riscv64-unknown-elf-objcopy -O verilog --verilog-data-width=4 -j .text soc_irq_master.elf soc_irq_master.hex
 */
#define SYSCSR 0x40000000
#define UART0  0x40001000
#define PLIC   0x40005000
#define MBOX   0x40006000

/* Wait until reg != 0, at most n turns of the loop, else fail */
.macro WAIT_NZ reg, n
    li   x30, \n
91: bnez \reg, 92f
    addi x30, x30, -1
    bnez x30, 91b
    j    fail
92:
.endm

    .text
    .globl _start
_start:
    li   x31, 0
    la   x5, handler
    csrw mtvec, x5
    li   x8, SYSCSR + 0x28          /* BOOT_STATUS */
    li   x9, UART0
    li   x18, PLIC
    li   x19, MBOX

    /* ---- 1. External: UART0 receive through PLIC-lite source 0 ---- */
    li   x31, 1
    sw   x0, 0xC(x9)                /* BAUD_DIV 0: 16 clocks per bit */
    li   x5, 1
    sw   x5, 0x10(x9)               /* UART0 IRQ_EN: RX_VALID */
    sw   x5, 4(x18)                 /* PLIC ENABLE source 0 */
    li   x5, 0x800
    csrw mie, x5
    li   x29, 0
    li   x25, 0
    csrsi mstatus, 8
    li   x5, 0xA1
    sw   x5, 0(x8)                  /* LED 0xA1: the testbench sends the byte */
    WAIT_NZ x29, 20000
    li   x5, 0x8000000B
    bne  x29, x5, fail
    li   x5, 1
    bne  x25, x5, fail              /* CLAIM = 1 + source 0 */
    lw   x6, 0(x18)
    andi x6, x6, 1
    bnez x6, fail                   /* the line dropped once the byte was read */
    li   x5, 0x5A
    bne  x21, x5, fail

    /* ---- 2. Mailbox both ways with the App Core ---- */
    li   x31, 2
    csrci mstatus, 8
    li   x5, 1
    sw   x5, 0xC(x19)               /* Secure mailbox IRQ_EN */
    li   x5, 8
    sw   x5, 4(x18)                 /* PLIC ENABLE source 3 only */
    li   x5, 0x800
    csrw mie, x5
    li   x29, 0
    li   x22, 0
    li   x5, 0x1234
    sw   x5, 0(x19)                 /* word for the App, waits in its IN */
    li   x6, SYSCSR
    li   x5, 1
    sw   x5, 0(x6)                  /* APP_CTRL: release the App Core */
    csrsi mstatus, 8
    WAIT_NZ x29, 200000
    li   x5, 0x8000000B
    bne  x29, x5, fail
    li   x5, 4
    bne  x25, x5, fail              /* CLAIM = 1 + source 3 */
    li   x5, 0x1235
    bne  x22, x5, fail

    /* ---- PASS ---- */
    csrci mstatus, 8
    li   x5, 1
    sw   x5, 0(x8)
7:  j    7b

fail:
    csrci mstatus, 8
    ori  x5, x31, 0x80
    sw   x5, 0(x8)
8:  j    8b

/* Handler: only interrupts are expected. Clears the source, reads a register back so the line
 * has dropped before MRET, records mcause */
handler:
    csrr x28, mcause
    bgez x28, fail                  /* an exception here is a failure */
    lw   x25, 8(x18)                /* CLAIM */
    li   x27, 1
    beq  x25, x27, h_uart
    li   x27, 4
    beq  x25, x27, h_mbox
    j    fail
h_uart:
    lw   x21, 4(x9)                 /* RXDATA: reading pops the byte */
    j    h_done
h_mbox:
    lw   x22, 4(x19)                /* IN: reading clears IN_FULL */
h_done:
    lw   x27, 0(x18)                /* read back over the bus: the source has dropped by now */
    mv   x29, x28
    mret
