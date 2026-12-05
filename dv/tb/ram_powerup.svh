// ram_powerup.svh: power-up value of the boot epoch record (.noinit, words 0 to 2 of the Master RAM, fw/linker.ld)
// The Secure firmware reads that record before it writes it (mbox_service_boot). With the RTL RAM the words come
// from firmware_dmem.hex (zero), like the FPGA after configuration. With `define SRAM_MACRO the RAM is the SRAM
// macro model, whose words start at X, so they are set to zero here as a real SRAM would hold some value.
// Define RAM_PU_MACRO as the path of bank 0 of the Master RAM before the include.
`ifdef SRAM_MACRO
    initial begin
        #1;
        `RAM_PU_MACRO.mem[0] = 32'h0;
        `RAM_PU_MACRO.mem[1] = 32'h0;
        `RAM_PU_MACRO.mem[2] = 32'h0;
    end
`endif
