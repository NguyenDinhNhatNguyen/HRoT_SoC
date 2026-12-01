`timescale 1ns / 1ps
`default_nettype none

// Clock_Gate: latch-based clock gate (P-38). en is sampled while clk is low, so gclk never glitches:
// gclk = clk while the latched en is 1, held low while it is 0. Same structure as a library ICG cell,
// which synthesis can map it to. Used by SoC_Top for the Secure core when CORE_CLOCK_GATE = 1 (ASIC),
// not on FPGA where a gated clock in the fabric is a bad idea.
module Clock_Gate (
    input  wire clk,
    input  wire en,
    output wire gclk
);
    reg en_l;
    always @(clk or en)
        if (!clk)
            en_l = en;
    assign gclk = clk & en_l;
endmodule

`default_nettype wire
