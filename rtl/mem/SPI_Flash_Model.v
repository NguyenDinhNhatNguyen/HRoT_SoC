`timescale 1ns / 1ps
`default_nettype none

// SPI_Flash_Model: the serial front-end of a flash that holds its image in a ROM (the App ROM, port A). It stands in
// for the real SPI NOR flash until one is wired to the chip. Only the standard read, as in the W25Q32FV datasheet
// (Rev J, 8.2.6 Read Data 03h): /CS low, instruction 03h, a 24-bit byte address, then the bytes, MSB first, the address
// counting up for as long as the clock runs. Instruction and address are latched on the rising edge of SCK, data
// changes on the falling edge, SPI mode 0. Any other instruction: MISO stays 0. /CS high resets everything.
// It runs on the system clock, so SCK, /CS and MOSI are synchronized, MISO follows an SCK edge 3 clk later and the half period of SCK must be 6 clk or more.
// The ROM word at rom_addr must be valid 2 clk after rom_addr changes (the Dual_Port_ROM answers in half a cycle).
// shortcut: a flash this small wraps at the size of its ROM, a real one at its capacity. Verilog-2001 only (Genus).
module SPI_Flash_Model (
    input  wire        clk,
    input  wire        sck,
    input  wire        cs_n,
    input  wire        mosi,
    output wire        miso,
    output wire [31:0] rom_addr,
    input  wire [31:0] rom_data
);
    reg [2:0]  sck_s;
    reg [1:0]  cs_s, mosi_s;
    reg [31:0] sh;
    reg [5:0]  nbits;
    reg        out_en, cmd_ok, miso_q;
    reg [23:0] addr;
    reg [6:0]  ob;
    reg [2:0]  ocnt;

    wire rise = sck_s[1] & ~sck_s[2];
    wire fall = ~sck_s[1] & sck_s[2];
    wire [31:0] full = {sh[30:0], mosi_s[1]};
    wire [7:0]  cur  = rom_data >> {addr[1:0], 3'b000};

    assign rom_addr = {8'b0, addr};
    assign miso     = out_en & cmd_ok & miso_q;

    always @(posedge clk) begin
        sck_s  <= {sck_s[1:0], sck};
        cs_s   <= {cs_s[0], cs_n};
        mosi_s <= {mosi_s[0], mosi};
        if (cs_s[1]) begin
            nbits  <= 6'd0;
            out_en <= 1'b0;
            cmd_ok <= 1'b0;
            miso_q <= 1'b0;
            ocnt   <= 3'd0;
            sh     <= 32'b0;
            addr   <= 24'b0;
            ob     <= 7'b0;
        end else begin
            if (rise && !out_en) begin
                sh    <= full;
                nbits <= nbits + 6'd1;
                if (nbits == 6'd31) begin
                    out_en <= 1'b1;
                    cmd_ok <= (full[31:24] == 8'h03);
                    addr   <= full[23:0];
                    ocnt   <= 3'd0;
                end
            end
            if (fall && out_en) begin
                if (ocnt == 3'd0) begin
                    miso_q <= cur[7];
                    ob     <= cur[6:0];
                end else begin
                    miso_q <= ob[6];
                    ob     <= {ob[5:0], 1'b0};
                end
                if (ocnt == 3'd7) begin
                    ocnt <= 3'd0;
                    addr <= addr + 24'd1;
                end else begin
                    ocnt <= ocnt + 3'd1;
                end
            end
        end
    end
endmodule

`default_nettype wire
