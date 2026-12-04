`timescale 1ns / 1ps

// Read-only ROM, used as the Boot ROM in SoC_Top (WORDS = 4096, 16 KB) and as the 4 KB array of the flash
// stand-in SPI_Flash_ROM outside the chip (WORDS = 1024, the App ROM before M7)
// - Port A: instruction fetch of the Master Core (Boot ROM), or the reads of the flash front-end
// - Port B: read-only AXI slave on the Master bus (loads of Boot ROM constants). No user in SPI_Flash_ROM.
//   A third read port would stop
//   Quartus from mapping the ROM to M4K and the whole core behind it was optimised away
module Dual_Port_ROM #(
    parameter INIT_FILE = "../fw/build/app_firmware.hex",
    parameter WORDS     = 1024                              // 32-bit words
)(
    input             clk,
    // Port A: Master Core fetch (Boot ROM) or the flash front-end (SPI_Flash_ROM)
    input      [31:0] addrA,
    output reg [31:0] dataOutA,

    // Port B: Master Core reads (over AXI)
    input      [31:0] addrB,
    output reg [31:0] dataOutB
);
    reg [31:0] rom [0:WORDS-1];

    initial begin
        $readmemh(INIT_FILE, rom);
    end

    // Falling-edge synchronous read (same scheme as Data_Memory): maps to a dual-read-port M4K/BRAM
    // while the core still gets the instruction in the same cycle as its PC. The read path has
    // half a cycle (10 ns at 50 MHz). Addresses are byte addresses, hence the >> 2.
    always @(negedge clk) begin
        dataOutA <= rom[addrA[$clog2(WORDS)+1:2]];
        dataOutB <= rom[addrB[$clog2(WORDS)+1:2]];
    end
endmodule
