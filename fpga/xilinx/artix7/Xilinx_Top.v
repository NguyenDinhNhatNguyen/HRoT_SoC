`timescale 1ns / 1ps
`default_nettype none

// Generic board wrapper for a Xilinx part (Artix-7 trial build, and the core of the KV260 top). The SoC itself lives in rtl/, shared with the DE2.
// Once the kit is picked, change the ports here and in constraints.xdc, never rtl/.
module Xilinx_Top #(
    parameter BOOT_HEX = "firmware_imem.hex",
    parameter RAM_HEX  = "firmware_dmem.hex",
    parameter APP_HEX  = "app_firmware.hex"
)(
    input  wire       clk,           // board clock (period set in constraints.xdc)
    input  wire       btn_rst,       // reset button, active high
    input  wire [7:0] sw,
    input  wire [3:0] sw_boot,
    output wire [7:0] led,
    output wire       led_app,
    input  wire       uart_rx,
    output wire       uart_tx
);
    reg [1:0] rst_sync;
    always @(posedge clk) rst_sync <= {rst_sync[0], btn_rst};

    wire spi_sck, spi_cs_n, spi_mosi, spi_miso;

    SoC_Top #(.BOOT_HEX(BOOT_HEX), .RAM_HEX(RAM_HEX)) soc (
        .clk(clk),
        .reset_system(rst_sync[1]),
        .app_running(led_app),
        .uart0_tx(uart_tx),
        .uart0_rx(uart_rx),
        .boot_status(led),
        .boot_strap(sw_boot),
        .uart1_tx(),                      // App-world UART1 and GPIO1 have no pins until the kit is chosen
        .uart1_rx(1'b1),
        .gpio1_o(),
        .gpio1_i(sw),
        .spi_sck(spi_sck), .spi_cs_n(spi_cs_n), .spi_mosi(spi_mosi), .spi_miso(spi_miso)
    );

    // The flash with the signed App image, outside the SoC on the SPI pins
    SPI_Flash_ROM #(.INIT_FILE(APP_HEX)) flash_rom (
        .clk(clk), .sck(spi_sck), .cs_n(spi_cs_n), .mosi(spi_mosi), .miso(spi_miso)
    );
endmodule

`default_nettype wire
