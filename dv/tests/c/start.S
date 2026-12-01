/*
 * start.S -- start-up for the C programs of RISCV_Core_prog_tb (dv/tests/c)
 *
 * Stack at the top of the testbench data RAM, below its control words (0x3E4 and up). main() returns
 * the result, written to TOHOST (0x3FC): 1 = PASS, (n << 1) | 1 = FAIL at check n. No .data or .bss:
 * the testbench loads only the instruction ROM, the data RAM starts at zero.
 */
    .section .text.start
    .globl _start
_start:
    li   sp, 0x3E0
    call main
    li   t0, 0x3FC
    sw   a0, 0(t0)
1:  j    1b
