`timescale 1ns / 1ps
`default_nettype none

// IMEM: 4 KB shared instruction memory of the two-world design (SoC_Memory_Map.md). One port, rising edge,
// full words only, so it maps to one block RAM or one SRAM macro. The port belongs to one side at a time:
//   released = 0 (Normal core in reset): zeroization first, then the Secure write, otherwise the Secure read
//     (data one cycle after reg_raddr)
//   released = 1: the Normal core fetches, every Secure access answers an error
// Read-ahead: in the cycle the core is served from the RAM output, the RAM reads the next word and the served
// one moves to a hold register. So running straight on, or staying on an address, never waits, and a jump
// raises fetch_stall for one cycle (instr_stall, I-09). A fetch outside the 4 KB answers 32'h0, an illegal
// instruction, so it never wraps around to a stored word.
// rst only clears the two valid flags, the words stay. Verilog-2001 only (Genus).
// `define SRAM_MACRO (ASIC build) puts the words in one sram_2k_macro, off while rst unless zeroizing.
module IMEM (
    input  wire        clk,
    input  wire        rst,
    input  wire        released,        // the Normal core runs (~app_rst)

    // Normal side: fetch only, byte address as the core sees it (0 = first word)
    input  wire [31:0] fetch_addr,
    output wire [31:0] fetch_data,
    output wire        fetch_stall,

    // from SYSCSR
    input  wire        zero_en,         // Boot Guard zeroization
    input  wire [9:0]  zero_addr,

    // Secure side, register port of AXI4_Lite_Slave_Template. The 4 KB window is decoded outside
    input  wire        reg_wen,
    input  wire [31:0] reg_waddr,
    input  wire [31:0] reg_wdata,
    input  wire [3:0]  reg_wstrb,
    input  wire [31:0] reg_raddr,
    output wire [31:0] reg_rdata,
    output wire        werr,
    output wire        rerr
);
    assign werr = reg_wen & (released | (reg_wstrb != 4'hF));
    assign rerr = released;

    // fa_q: word address of the RAM output q. ha_q: word address of hold_q, always fa_q - 1 while hold_v
    reg         valid_q, hold_v;
    reg  [29:0] fa_q, ha_q;
    reg  [31:0] hold_q;

    wire [29:0] cur      = fetch_addr[31:2];
    wire        hit_q    = valid_q & (fa_q == cur);
    wire        hit_h    = hold_v  & (ha_q == cur);
    assign      fetch_stall = released & ~(hit_q | hit_h);
    wire        fetch_rd = released & (fetch_stall | hit_q);       // the wanted word, or the one after it
    wire [29:0] need     = hit_q ? cur + 30'd1 : cur;

    wire       wr_secure = reg_wen & ~werr;
    wire       wr        = zero_en | wr_secure;
    wire [9:0] a         = zero_en  ? zero_addr :
                           released ? need[9:0] :
                           reg_wen  ? reg_waddr[11:2] : reg_raddr[11:2];
    wire [31:0] d        = zero_en ? 32'b0 : reg_wdata;

    // Low power: the RAM rests unless something is written or a read is needed. On the fetch side each word is
    // read once, while the core stays on an address nothing is read. The macro CEN is ~en.
    wire en = wr | (released ? fetch_rd : 1'b1);
`ifdef SRAM_MACRO
    wire [31:0] q;
    sram_2k_macro u_macro (
        .CLK(clk),
        .CEN((rst & ~zero_en) | ~en),   // Boot Guard keeps zeroizing through a system reset
        .WEN(~wr),
        .A(a),
        .D(d),
        .Q(q)
    );
`else
    reg [31:0] ram [0:1023];
    reg [31:0] q;
    always @(posedge clk) begin
        if (en) begin
            if (wr)
                ram[a] <= d;
            q <= ram[a];
        end
    end
`endif

    always @(posedge clk or posedge rst) begin
        if (rst) begin
            valid_q <= 1'b0;
            hold_v  <= 1'b0;
        end else if (~released | zero_en) begin
            valid_q <= 1'b0;
            hold_v  <= 1'b0;
        end else if (fetch_rd) begin
            valid_q <= 1'b1;
            hold_v  <= hit_q;             // a read-ahead keeps the served word, a jump drops it
        end
    end
    always @(posedge clk) begin
        if (fetch_rd)
            fa_q <= need;
        if (released & hit_q) begin
            ha_q   <= cur;
            hold_q <= q;
        end
    end

    // Which of the two serves: their addresses differ by one, so one bit decides. Not used while stalled
    wire        sel_h    = hold_v & (cur[0] == ha_q[0]);
    wire        in_range = sel_h ? (ha_q[29:10] == 20'b0) : (fa_q[29:10] == 20'b0);

    assign fetch_data  = (released & in_range) ? (sel_h ? hold_q : q) : 32'b0;
    assign reg_rdata   = rerr ? 32'b0 : q;     // fetched words never show on the Secure bus

    wire unused = &{1'b0, fetch_addr[1:0], reg_waddr[31:12], reg_waddr[1:0], reg_raddr[31:12], reg_raddr[1:0]};
endmodule

`default_nettype wire
