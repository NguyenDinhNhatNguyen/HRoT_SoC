/*
 * ascon_core_test.c -- Ascon-AEAD128 (fw/hal/ascon_aead.c, P-36) on the RTL core (RISCV_Core_prog_tb)
 *
 * Builds the HAL code for rv32i like the Secure firmware and runs it on the real pipeline:
 *  - encrypt record 1089 of the Ascon known-answer file (Key 00..0F, Nonce 10..1F, 32 bytes of AD 30..4F,
 *    32 bytes of text 20..3F) and compare ciphertext || tag with the file
 *  - decrypt it back, then decrypt with one tag bit changed: must be refused with the text cleared
 *  - MARK (0x3E4) = 1, 2, 3 around encrypt and decrypt: the testbench prints the cycle of each store,
 *    which gives the cost of Ascon on the core (Dev_Guide, P-38)
 * The data RAM of the testbench is not preloaded and the core cannot load from its ROM, so the program
 * has no .rodata: the expected words are written by code (volatile stores) and the inputs by loops.
 *
 * Rebuild the .hex (needs riscv64-unknown-elf-gcc), from dv/tests/c:
 *   riscv64-unknown-elf-gcc -march=rv32i -mabi=ilp32 -Os -ffreestanding -nostdlib -fno-tree-loop-distribute-patterns -fno-reorder-functions \
 *       -I../../../fw/hal -Ttext=0 -o ascon_core_test.elf start.S ascon_core_test.c ../../../fw/hal/ascon_aead.c
 *   riscv64-unknown-elf-objcopy -O verilog --verilog-data-width=4 -j .text ascon_core_test.elf ascon_core_test.hex
 * Check with riscv64-unknown-elf-size -A that .rodata, .data and .bss are absent or empty.
 */
#include <stdint.h>
#include "ascon_aead.h"

#define MARK  (*(volatile uint32_t *)0x3E4u)

/* Record 1089: ciphertext (32 bytes) || tag (16 bytes) as little-endian words */
static void expected(volatile uint32_t *e)
{
    e[0]  = 0x46D034CBu;
    e[1]  = 0xBF6DA660u;
    e[2]  = 0x66859CBEu;
    e[3]  = 0xAAB8F501u;
    e[4]  = 0xB599A451u;
    e[5]  = 0xFBF7C85Au;
    e[6]  = 0x1A33BCEFu;
    e[7]  = 0xCDE93E61u;
    e[8]  = 0x501719FDu;
    e[9]  = 0x1C217FA4u;
    e[10] = 0x28ED150Au;
    e[11] = 0xAA7C3D17u;
}

static uint32_t word(const uint8_t *p)
{
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

int main(void)
{
    uint8_t key[16];
    uint8_t nonce[16];
    uint8_t ad[32];
    uint8_t pt[32];
    uint8_t ct[48];
    uint8_t back[32];
    uint32_t exp[12];
    uint32_t i;

    for (i = 0u; i < 16u; i++) {
        key[i] = (uint8_t)i;
        nonce[i] = (uint8_t)(0x10u + i);
    }
    for (i = 0u; i < 32u; i++) {
        pt[i] = (uint8_t)(0x20u + i);
        ad[i] = (uint8_t)(0x30u + i);
    }
    expected(exp);

    MARK = 1u;
    if (ascon_aead128_encrypt(ct, ct + 32, pt, 32u, ad, 32u, nonce, key) != ASCON_OK)
        return (1 << 1) | 1;
    MARK = 2u;
    for (i = 0u; i < 12u; i++)
        if (word(ct + 4u * i) != exp[i])
            return (2 << 1) | 1;

    if (ascon_aead128_decrypt(back, ct, 32u, ct + 32, ad, 32u, nonce, key) != ASCON_OK)
        return (3 << 1) | 1;
    MARK = 3u;
    for (i = 0u; i < 32u; i++)
        if (back[i] != pt[i])
            return (4 << 1) | 1;

    ct[40] ^= 0x01u;                        /* one tag bit */
    if (ascon_aead128_decrypt(back, ct, 32u, ct + 32, ad, 32u, nonce, key) != ASCON_ERR_TAG)
        return (5 << 1) | 1;
    for (i = 0u; i < 32u; i++)
        if (back[i] != 0u)
            return (6 << 1) | 1;
    return 1;
}
