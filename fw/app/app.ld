/*
 * app.ld -- memory map of the App Core demo firmware (P-16)
 *
 * The App Core fetches from the IMEM, where the Secure firmware copies the code of the signed image
 * (fw/hal/fw_image.h). Its loads and stores only reach the App world APB (0x4xxx_xxxx) and the App RAM
 * (0x1000_0000, 4 KB, any other address traps). It has no data path to its code and the Secure core cannot
 * write the App RAM yet (Firewall, N-42), so the firmware must not have .rodata or initialised .data:
 * the ASSERTs below stop the build if the compiler emits any.
 *
 *   ROM  0x0000_0000  4 KB - 64  .text            -> app_firmware.hex (header, code, tag in the 4 KB App ROM)
 *   RAM  0x1000_0000  4 KB   .bss (cleared by crt0), then the 1 KB stack
 */
OUTPUT_ARCH(riscv)
ENTRY(_start)

MEMORY
{
    ROM (rx)  : ORIGIN = 0x00000000, LENGTH = 4K - 64     /* the image header and tag share the 4 KB App ROM */
    RAM (rw)  : ORIGIN = 0x10000000, LENGTH = 4K
}

__stack_size = 1K;

SECTIONS
{
    .text :
    {
        KEEP(*(.text.start))            /* crt0: _start must sit at the reset address 0x0 */
        *(.text .text.*)
    } > ROM

    .rodata :
    {
        *(.srodata .srodata.*)
        *(.rodata .rodata.*)
    } > ROM

    .data :
    {
        *(.sdata .sdata.*)
        *(.data .data.*)
    } > RAM

    .bss (NOLOAD) :
    {
        . = ALIGN(4);
        __bss_start = .;
        *(.sbss .sbss.*)
        *(.bss .bss.*)
        *(COMMON)
        . = ALIGN(4);
        __bss_end = .;
    } > RAM

    .stack (NOLOAD) :
    {
        . = ALIGN(16);
        . += __stack_size;
        __stack_top = .;
    } > RAM

    /DISCARD/ : { *(.eh_frame .eh_frame.*) *(.comment) }
}

ASSERT(SIZEOF(.rodata) == 0, "App firmware has .rodata, but the App Core cannot read its ROM as data")
ASSERT(SIZEOF(.data) == 0, "App firmware has initialised .data, but Secure Boot refuses a data section until the Firewall (N-42)")
