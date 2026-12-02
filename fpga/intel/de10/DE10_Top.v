`timescale 1ns / 1ps
`default_nettype none

// Board wrapper for the Terasic DE10-Standard and DE10-Nano (Cyclone V). The SoC lives in rtl/, shared
// with the other boards. Glue only: reset synchronizer and the LED, switch and UART mapping. Only what
// both boards have is used, the pins are in de10_pins.tcl.
// Neither board wires a UART to the FPGA, so UART0 goes to the expansion header: GPIO_0[0] is TX and
// GPIO_0[1] is RX, for a 3.3 V USB-UART adapter (common ground).
module DE10_Top #(
    parameter BOOT_HEX = "firmware_imem.hex",
    parameter RAM_HEX  = "firmware_dmem.hex",
    parameter APP_HEX  = "app_firmware.hex"
)(
    input  wire       CLOCK_50,
    input  wire       KEY0,          // push button, active low = reset
    input  wire [3:0] SW,
    output wire [7:0] LED,
    input  wire       UART_RXD,
    output wire       UART_TXD
);
    // KEY0 is asynchronous: pass it through a 2-flop synchronizer
    reg [1:0] rst_sync;
    always @(posedge CLOCK_50) rst_sync <= {rst_sync[0], ~KEY0};

    wire       app_running;
    wire [7:0] led;
    wire [7:0] gpio1_o;

    wire spi_sck, spi_cs_n, spi_mosi, spi_miso;

    SoC_Top #(.BOOT_HEX(BOOT_HEX), .RAM_HEX(RAM_HEX)) soc (
        .clk(CLOCK_50),
        .reset_system(rst_sync[1]),
        .app_running(app_running),
        .uart0_tx(UART_TXD),
        .uart0_rx(UART_RXD),
        .boot_status(led),
        .boot_strap(4'h0),
        .uart1_tx(),                      // App-world UART1 has no pins
        .uart1_rx(1'b1),
        .gpio1_o(gpio1_o),
        .gpio1_i({4'b0, SW}),
        .spi_sck(spi_sck), .spi_cs_n(spi_cs_n), .spi_mosi(spi_mosi), .spi_miso(spi_miso)
    );

    // The flash with the signed App image, outside the SoC on the SPI pins
    SPI_Flash_ROM #(.INIT_FILE(APP_HEX)) flash_rom (
        .clk(CLOCK_50), .sck(spi_sck), .cs_n(spi_cs_n), .mosi(spi_mosi), .miso(spi_miso)
    );

    // LED[4:0] result code (BOOT_STATUS), LED[6:5] App GPIO1, LED[7] on = App Core released
    assign LED = {app_running, gpio1_o[1:0], led[4:0]};
endmodule

`default_nettype wire
