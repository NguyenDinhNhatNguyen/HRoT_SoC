// Black boxes for the memories of SoC_Top, for the home Yosys flow (run_yosys.sh) and for
// the MEM_BB=stub trial of the Genus flow (asic/genus/synth.tcl).
// The real RTL (rtl/mem/) would map to about 131,000 flip-flops, which says nothing about the ASIC:
// Genus uses SRAM macros there. Ports and parameters follow rtl/mem/Dual_Port_ROM.v and Data_Memory.v.
// Not read together with rtl/mem/*.v. Data_Memory also gates read_data with MemRead (32 AND gates),
// which this black box leaves out.
(* blackbox *)
module Dual_Port_ROM #(
    parameter INIT_FILE = "",
    parameter WORDS     = 1024
)(
    input             clk,
    input      [31:0] addrA,
    output     [31:0] dataOutA,
    input      [31:0] addrB,
    output     [31:0] dataOutB
);
endmodule

(* blackbox *)
module Data_Memory #(
    parameter MEM_SIZE  = 1024,
    parameter INIT_FILE = ""
)(
    input             clk,
    input             MemWrite,
    input             MemRead,
    input      [31:0] addr,
    input      [31:0] write_data,
    input      [3:0]  wstrb,
    output     [31:0] read_data
);
endmodule

(* blackbox *)
module IMEM (
    input             clk,
    input             rst,
    input             released,
    input      [31:0] fetch_addr,
    output     [31:0] fetch_data,
    output            fetch_stall,
    input             zero_en,
    input      [9:0]  zero_addr,
    input             reg_wen,
    input      [31:0] reg_waddr,
    input      [31:0] reg_wdata,
    input      [3:0]  reg_wstrb,
    input      [31:0] reg_raddr,
    output     [31:0] reg_rdata,
    output            werr,
    output            rerr
);
endmodule
