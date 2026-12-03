`timescale 1ns / 1ps
`default_nettype none

// SPI: master for one flash, mode 0 (SCK idles low, MOSI changes on the falling edge, MISO is sampled on the
// rising edge), MSB first, one /CS. The firmware moves the bytes, the block shifts 1 or 4 of them per start.
// Register port like the IMEM and the Firewall (the owner is chosen outside, SoC_Top):
//   0x00 CTRL    RW  bit0 CS: 1 = /CS low
//   0x04 TXDATA  W   [7:0] shift out one byte and shift one in. Ignored while BUSY
//   0x08 TXWORD  W   [31:0] four bytes, byte 0 (bits 7:0) first, four bytes in. Ignored while BUSY
//   0x0C RXDATA  R   the bytes received by the last transfer: one byte in [7:0], or the word, byte 0 in [7:0]
//   0x10 STATUS  R   bit0 BUSY
//   0x14 CLKDIV  RW  [7:0] half period of SCK is CLKDIV + 1 clk cycles, reset value 5
// shortcut: the flash model (SPI_Flash_Model, outside SoC_Top) answers 3 clk after an SCK edge and MISO is synchronized
// here (2 clk), so the half period must be 6 clk or more: CLKDIV >= 5. A real flash takes less, up to its fR
// (50 MHz for the W25Q32FV). Verilog-2001 only (Genus).
module SPI (
    input  wire        clk,
    input  wire        rst,

    input  wire        wen,
    input  wire [11:0] waddr,
    input  wire [31:0] wdata,
    input  wire [11:0] raddr,
    output reg  [31:0] rdata,

    output wire        sck,
    output wire        cs_n,
    output wire        mosi,
    input  wire        miso
);
    reg        cs_q, busy, sck_q, word_q;
    reg [7:0]  div_q, cnt;
    reg [31:0] tx_sh, rx_sh;
    reg [7:0]  tb, rb;
    reg [2:0]  bitc;
    reg [2:0]  left;
    reg [1:0]  miso_s;

    wire start_b = wen && !busy && waddr == 12'h004;
    wire start_w = wen && !busy && waddr == 12'h008;

    assign sck  = sck_q;
    assign cs_n = ~cs_q;
    assign mosi = tb[7];

    always @(posedge clk) begin
        miso_s <= {miso_s[0], miso};
        if (rst) begin
            cs_q   <= 1'b0;
            busy   <= 1'b0;
            sck_q  <= 1'b0;
            word_q <= 1'b0;
            div_q  <= 8'd5;
            cnt    <= 8'd0;
            tx_sh  <= 32'b0;
            rx_sh  <= 32'b0;
            tb     <= 8'b0;
            rb     <= 8'b0;
            bitc   <= 3'd0;
            left   <= 3'd0;
        end else begin
            if (wen && waddr == 12'h000)
                cs_q <= wdata[0];
            if (wen && waddr == 12'h014)
                div_q <= wdata[7:0];

            if (start_b || start_w) begin
                busy   <= 1'b1;
                word_q <= start_w;
                tx_sh  <= start_w ? wdata : {24'b0, wdata[7:0]};
                tb     <= wdata[7:0];
                left   <= start_w ? 3'd4 : 3'd1;
                bitc   <= 3'd0;
                cnt    <= 8'd0;
                sck_q  <= 1'b0;
            end else if (busy) begin
                if (cnt == div_q) begin
                    cnt <= 8'd0;
                    if (!sck_q) begin                   // rising edge: sample MISO
                        sck_q <= 1'b1;
                        rb    <= {rb[6:0], miso_s[1]};
                    end else begin                      // falling edge: next bit out, or the byte is done
                        sck_q <= 1'b0;
                        if (bitc == 3'd7) begin
                            rx_sh <= {rb, rx_sh[31:8]};
                            if (left == 3'd1) begin
                                busy <= 1'b0;
                            end else begin
                                left  <= left - 3'd1;
                                tb    <= tx_sh[15:8];
                                tx_sh <= {8'b0, tx_sh[31:8]};
                            end
                        end else begin
                            tb <= {tb[6:0], 1'b0};
                        end
                        bitc <= bitc + 3'd1;
                    end
                end else begin
                    cnt <= cnt + 8'd1;
                end
            end
        end
    end

    always @(*) begin
        case (raddr)
            12'h000: rdata = {31'b0, cs_q};
            12'h00C: rdata = word_q ? rx_sh : {24'b0, rx_sh[31:24]};
            12'h010: rdata = {31'b0, busy};
            12'h014: rdata = {24'b0, div_q};
            default: rdata = 32'b0;
        endcase
    end
endmodule

`default_nettype wire
