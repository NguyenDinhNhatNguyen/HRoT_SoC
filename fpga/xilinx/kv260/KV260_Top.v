`timescale 1ns / 1ps
`default_nettype none

// Kria KV260 top. The K26 PL has no clock of its own, so pl_clk0 and pl_resetn0 come from the
// Zynq UltraScale+ PS (kv260_bd.tcl, 50 MHz). Switches and boot strap are tied to 0. The only PL
// header with free pins is the PMOD (8 pins), so there are 5 LEDs, led_app, uart_tx and uart_rx.
// The result code is also logged on the UART. Pins are in kv260.xdc
module KV260_Top #(
    parameter BOOT_HEX = "firmware_imem.hex",
    parameter RAM_HEX  = "firmware_dmem.hex",
    parameter APP_HEX  = "app_firmware.hex"
)(
    output wire [4:0] led,
    output wire       led_app,
    input  wire       uart_rx,
    output wire       uart_tx
);
    wire pl_clk0, pl_resetn0;

    kv260_ps_wrapper ps (
        .pl_clk0(pl_clk0),
        .pl_resetn0(pl_resetn0)
    );

    reg [1:0] rst_sync;
    always @(posedge pl_clk0) rst_sync <= {rst_sync[0], ~pl_resetn0};

    wire [7:0] led8;

    wire spi_sck, spi_cs_n, spi_mosi, spi_miso;

    SoC_Top #(.BOOT_HEX(BOOT_HEX), .RAM_HEX(RAM_HEX)) soc (
        .clk(pl_clk0),
        .reset_system(rst_sync[1]),
        .app_running(led_app),
        .uart0_tx(uart_tx),
        .uart0_rx(uart_rx),
        .boot_status(led8),
        .boot_strap(4'h0),
        .uart1_tx(),                      // App-world UART1 and GPIO1 have no pins on the PMOD
        .uart1_rx(1'b1),
        .gpio1_o(),
        .gpio1_i(8'b0),
        .spi_sck(spi_sck), .spi_cs_n(spi_cs_n), .spi_mosi(spi_mosi), .spi_miso(spi_miso)
    );

    // The flash with the signed App image, outside the SoC on the SPI pins
    SPI_Flash_ROM #(.INIT_FILE(APP_HEX)) flash_rom (
        .clk(pl_clk0), .sck(spi_sck), .cs_n(spi_cs_n), .mosi(spi_mosi), .miso(spi_miso)
    );

    assign led = led8[4:0];
endmodule

`default_nettype wire
