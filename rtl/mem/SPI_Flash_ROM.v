`timescale 1ns / 1ps
`default_nettype none

// SPI_Flash_ROM: a stand-in for the SPI NOR flash that holds the signed App image. The serial front-end
// (SPI_Flash_Model) answers the standard read 03h and takes its bytes from the App ROM (port A). It sits outside
// SoC_Top, on the four SPI pins, in every FPGA top and testbench. `define ROM_LOGIC makes the ROM logic (ASIC).
// Port B of the ROM has no user. Verilog-2001 only (Genus).
module SPI_Flash_ROM #(
    parameter INIT_FILE = "../fw/build/app_firmware.hex"
)(
    input  wire clk,
    input  wire sck,
    input  wire cs_n,
    input  wire mosi,
    output wire miso
);
    wire [31:0] flash_addr, flash_data;

    SPI_Flash_Model flash (
        .clk(clk), .sck(sck), .cs_n(cs_n), .mosi(mosi), .miso(miso),
        .rom_addr(flash_addr), .rom_data(flash_data)
    );

`ifdef ROM_LOGIC
    ROM_Logic #(.IMAGE(1)) app_rom (
`else
    Dual_Port_ROM #(.INIT_FILE(INIT_FILE)) app_rom (
`endif
        .clk(clk),
        .addrA(flash_addr),
        .dataOutA(flash_data),
        .addrB(32'b0),
        .dataOutB()
    );
endmodule

`default_nettype wire
