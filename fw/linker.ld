/*
 * linker.ld -- memory map of the Master Core (Secure Boot) firmware
 *
 * The core is Harvard: instructions come from the boot ROM through the fetch port and
 * loads/stores go over the data bus. Since N-21 a load can also read the boot ROM (read-only
 * data port at 0x0000_0000), so constants stay in ROM where nothing can overwrite them (I-03).
 *
 *   ROM  0x0000_0000  16 KB  .text .rodata   -> firmware_imem.hex (16 KB since 04/12, M9. 8 KB before, N-51). The HMAC key
 *                            (fw_key.h) is .rodata here. No golden hash since 01/12: the Normal firmware
 *                            image carries its own HMAC tag (fw_image.h, P-25)
 *   RAM  0x1000_0000  8 KB   .data           -> firmware_dmem.hex. It must stay empty: the ASIC RAM is an
 *                            SRAM macro without a preload (P-21) and crt0 copies nothing, so the
 *                            ASSERT at the end of this file stops the build if .data gets a byte
 *                            .noinit first (boot epoch, 12 bytes at 0x1000_0000, never cleared), then
 *                            .bss (cleared by crt0), then the 1 KB stack right after it
 *                            (__stack_top = end of .stack, not the end of RAM)
 *
 * Confirmed with SoC_Top on 25/10 (docs/spec/SoC_Memory_Map.md, fw/hal/soc_map.h): RAM is
 * at 0x1000_0000 (8 KB since 01/12), 0x4000_0000 is the APB bus with SYSCSR at its base (it replaced the
 * old Reset Controller), 0x5000_0000 is SHA-256. The App ROM window 0x6000_0000 is gone, the flash is read through SPI.
 */
OUTPUT_ARCH(riscv)
ENTRY(_start)

MEMORY
{
    ROM (rx)  : ORIGIN = 0x00000000, LENGTH = 16K
    RAM (rw)  : ORIGIN = 0x10000000, LENGTH = 8K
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
        . = ALIGN(4);
        *(.srodata .srodata.*)
        *(.rodata .rodata.*)
    } > ROM

    /* First in RAM (0x1000_0000): crt0 does not clear it and no reset clears the RAM, so it keeps the boot
     * epoch of mbox_service.c through a reset with the power on. The testbenches with the SRAM macro model set
     * these words at power-up, the model starts them at X */
    .noinit (NOLOAD) :
    {
        . = ALIGN(4);
        KEEP(*(.noinit .noinit.*))
        . = ALIGN(4);
    } > RAM

    .data :
    {
        . = ALIGN(4);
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

/* An initialized global would work on the FPGA (RAM preloaded from firmware_dmem.hex) and fail on the
 * ASIC (SRAM macro, no preload). Use const data (it goes to the ROM) or set the value in code. */
ASSERT(SIZEOF(.data) == 0, "ERROR: .data is not empty, the ASIC RAM has no preload (see the header of linker.ld)")
