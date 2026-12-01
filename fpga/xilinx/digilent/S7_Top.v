`timescale 1ns / 1ps
`default_nettype none

// Board wrapper for the 7-series Digilent boards (Basys 3, Arty S7-50, ZedBoard): their 100 MHz clock is
// halved by an MMCM to the 50 MHz of the SoC, then DE10_Top supplies the reset synchronizer and the
// LED, switch and UART mapping. Pins are in the per-board XDC files.
module S7_Top #(
    parameter BOOT_HEX = "firmware_imem.hex",
    parameter RAM_HEX  = "firmware_dmem.hex",
    parameter APP_HEX  = "app_firmware.hex"
)(
    input  wire       clk,           // 100 MHz board clock
    input  wire       btn_rst,       // push button, active high = reset
    input  wire [3:0] sw,
    output wire [7:0] led,
    input  wire       uart_rx,
    output wire       uart_tx
);
    wire clk50_mmcm, clk50, fb, locked;

    // VCO = 100 MHz x 10 = 1000 MHz, output = 1000 / 20 = 50 MHz
    MMCME2_BASE #(.CLKIN1_PERIOD(10.0), .CLKFBOUT_MULT_F(10.0), .CLKOUT0_DIVIDE_F(20.0)) mmcm (
        .CLKIN1(clk), .CLKFBIN(fb), .CLKFBOUT(fb), .CLKOUT0(clk50_mmcm),
        .LOCKED(locked), .PWRDWN(1'b0), .RST(1'b0)
    );
    BUFG clk50_buf (.I(clk50_mmcm), .O(clk50));

    // Held in reset while the button is down or the MMCM is not locked
    DE10_Top #(.BOOT_HEX(BOOT_HEX), .RAM_HEX(RAM_HEX), .APP_HEX(APP_HEX)) board (
        .CLOCK_50(clk50),
        .KEY0(~btn_rst & locked),
        .SW(sw),
        .LED(led),
        .UART_RXD(uart_rx),
        .UART_TXD(uart_tx)
    );
endmodule

`default_nettype wire
