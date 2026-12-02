/*
 * app.ld -- memory map of the App Core demo firmware (P-16)
 *
 * The App Core fetches from the IMEM, where the Secure firmware copies the code of the signed image
 * (fw/hal/fw_image.h). Its loads and stores only reach the App world APB (0x4xxx_xxxx) and the App RAM
 * (0x1000_0000, 4 KB, any other address traps). It has no data path to its code, so constants (.rodata)
 * live in the App RAM with the initialised data: both form the data section of the signed image, which the
 * Secure firmware writes to the start of the App RAM through the Firewall before the release (P-25, N-42).
 * crt0 copies nothing, it only clears .bss.
 *
 *   IMEM 0x0000_0000  .text            -> code of the image
 *   RAM  0x1000_0000  .data            -> data of the image (.rodata, .sdata, .data), at most 1 KB
 *                     .bss (cleared by crt0), then the 1 KB stack
 * The image (header 32 + code + data + tag 32 bytes) must fit the 4 KB flash: the ASSERTs below check it.
 */
OUTPUT_ARCH(riscv)
ENTRY(_start)

MEMORY
{
    ROM (rx)  : ORIGIN = 0x00000000, LENGTH = 4K - 64     /* the image header and tag share the 4 KB flash */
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

    .data :
    {
        *(.srodata .srodata.*)
        *(.rodata .rodata.*)
        *(.sdata .sdata.*)
        *(.data .data.*)
        . = ALIGN(4);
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

ASSERT(SIZEOF(.data) <= 1K, "App data section (.rodata + .data) is over 1 KB (FW_IMAGE_DATA_MAX in fw_image.h)")
ASSERT(SIZEOF(.text) + SIZEOF(.data) <= 4K - 64, "App image (header + code + data + tag) is over the 4 KB flash")
