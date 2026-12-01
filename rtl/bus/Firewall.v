`timescale 1ns / 1ps
`default_nettype none

// Firewall: the only way of the Secure core into the memory of the Normal world (the App RAM). It sits
// behind AXI4_Lite_Slave_Template on the Secure bus and owns the register port of the RAM while the App Core
// is held in reset. Once the App Core is released, or while Boot Guard zeroizes the RAM, every Secure access
// answers an error and reads 0. The choice is made at the memory port, so no bus transaction can be cut.
// The App Core has no path through it. Verilog-2001 only (Genus).
module Firewall (
    input  wire        held,            // the App Core is in reset (app_rst)
    input  wire        zero_busy,       // Boot Guard owns the RAM

    // Secure side, register port of AXI4_Lite_Slave_Template. The 4 KB window is decoded outside
    input  wire        reg_wen,
    input  wire [31:0] reg_waddr,
    input  wire [31:0] reg_wdata,
    input  wire [3:0]  reg_wstrb,
    input  wire [31:0] reg_raddr,
    output wire [31:0] reg_rdata,
    output wire        werr,
    output wire        rerr,

    // App RAM side, used by SoC_Top while held
    output wire        ram_wen,
    output wire [31:0] ram_waddr,
    output wire [31:0] ram_wdata,
    output wire [3:0]  ram_wstrb,
    output wire [31:0] ram_raddr,
    input  wire [31:0] ram_rdata
);
    wire open = held & ~zero_busy;

    assign ram_wen   = reg_wen & open;
    assign ram_waddr = reg_waddr;
    assign ram_wdata = reg_wdata;
    assign ram_wstrb = reg_wstrb;
    assign ram_raddr = reg_raddr;

    assign werr      = reg_wen & ~open;
    assign rerr      = ~open;
    assign reg_rdata = open ? ram_rdata : 32'b0;     // App data never shows on the Secure bus once released
endmodule

`default_nettype wire
