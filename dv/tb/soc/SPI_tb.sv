`timescale 1ns/1ps
// SPI_tb: the SPI controller (rtl/periph/SPI.v) against the flash front-end (rtl/mem/SPI_Flash_Model.v) in front of
// a real Dual_Port_ROM that holds sim/app.hex. Flash read, instruction 03h: 8 bits of instruction, 24 bits of address,
// then the bytes, MSB first, the address counting up (W25Q32FV datasheet 8.2.6, SPI mode 0). Checks:
//   - single bytes and 4-byte words (TXWORD, little-endian like the image) at random start addresses
//   - the byte stream runs on across word boundaries, and wraps at the end of the 4 KB array
//   - /CS high between commands, also in the middle of a read, a new command starts clean
//   - a transfer started while BUSY is ignored, a wrong instruction reads back zeros
//   - CLKDIV values 5 to 11, the smallest the on-chip flash front-end accepts is 5
// Run from sim/ after dv/sw/mkhex.py (sim/run_spi.do). Ends with "SPI_tb RESULT: PASS|FAIL".
module SPI_tb;
    reg clk = 0, rst = 1;
    always #10 clk = ~clk;

    reg         wen = 0;
    reg  [11:0] waddr = 0, raddr = 0;
    reg  [31:0] wdata = 0;
    wire [31:0] rdata;
    wire        sck, cs_n, mosi, miso;
    wire [31:0] rom_addr, rom_data;

    SPI dut (.clk(clk), .rst(rst), .wen(wen), .waddr(waddr), .wdata(wdata), .raddr(raddr), .rdata(rdata),
             .sck(sck), .cs_n(cs_n), .mosi(mosi), .miso(miso));
    SPI_Flash_Model flash (.clk(clk), .sck(sck), .cs_n(cs_n), .mosi(mosi), .miso(miso),
                           .rom_addr(rom_addr), .rom_data(rom_data));
    Dual_Port_ROM #(.INIT_FILE("app.hex"), .WORDS(1024)) rom (.clk(clk), .addrA(rom_addr), .dataOutA(rom_data),
                                                              .addrB(32'b0), .dataOutB());

    reg [31:0] img [0:1023];
    integer checks = 0, errors = 0;

    task chk(input [31:0] got, input [31:0] want, input [8*28-1:0] what);
        begin
            checks = checks + 1;
            if (got !== want) begin
                errors = errors + 1;
                if (errors <= 10) $display("FAIL %0s: got %h want %h (t=%0t)", what, got, want, $time);
            end
        end
    endtask

    function [7:0] ref_byte(input integer a);
        reg [31:0] wd;
        begin
            wd = img[(a % 4096) / 4];
            ref_byte = wd >> (8 * (a % 4));
        end
    endfunction

    task reg_wr(input [11:0] a, input [31:0] d);
        begin
            @(posedge clk); #1; waddr = a; wdata = d; wen = 1;
            @(posedge clk); #1; wen = 0;
        end
    endtask
    task reg_rd(input [11:0] a, output [31:0] d);
        begin
            raddr = a; #1; d = rdata;
        end
    endtask

    reg [31:0] r;
    task wait_idle;
        integer n;
        begin
            n = 0;
            reg_rd(12'h010, r);
            while (r[0] && n < 5000) begin
                @(posedge clk); #1; reg_rd(12'h010, r); n = n + 1;
            end
            chk(r[0], 0, "transfer ends");
        end
    endtask
    task send_byte(input [7:0] b);
        begin reg_wr(12'h004, {24'b0, b}); wait_idle; end
    endtask
    task read_byte(output [7:0] b);
        begin reg_wr(12'h004, 32'h0); wait_idle; reg_rd(12'h00C, r); b = r[7:0]; end
    endtask
    task read_word(output [31:0] wd);
        begin reg_wr(12'h008, 32'h0); wait_idle; reg_rd(12'h00C, wd); end
    endtask
    task begin_read(input [7:0] cmd, input [23:0] a);
        begin
            reg_wr(12'h000, 32'h1);
            send_byte(cmd); send_byte(a[23:16]); send_byte(a[15:8]); send_byte(a[7:0]);
        end
    endtask
    task end_read;
        begin reg_wr(12'h000, 32'h0); end
    endtask

    integer i, k, div, start, nb;
    reg [7:0]  b;
    reg [31:0] wd;
    initial begin
        $readmemh("app.hex", img);
        repeat (4) @(posedge clk);
        #1 rst = 0;
        reg_rd(12'h014, r);
        chk(r, 5, "CLKDIV resets to 5");
        chk(cs_n, 1, "no chip select after reset");

        // the first bytes of the image, one by one
        begin_read(8'h03, 24'h0);
        for (i = 0; i < 16; i = i + 1) begin read_byte(b); chk(b, ref_byte(i), "byte stream from 0"); end
        end_read;

        // words, at word and at odd byte addresses
        begin_read(8'h03, 24'h8);
        for (i = 0; i < 8; i = i + 1) begin read_word(wd); chk(wd, img[2 + i], "word stream from 8"); end
        end_read;
        begin_read(8'h03, 24'h5);
        for (i = 0; i < 4; i = i + 1) begin
            read_word(wd);
            chk(wd, {ref_byte(5 + 4*i + 3), ref_byte(5 + 4*i + 2), ref_byte(5 + 4*i + 1), ref_byte(5 + 4*i)}, "word at an odd address");
        end
        end_read;

        // the array wraps at 4 KB
        begin_read(8'h03, 24'hFFE);
        for (i = 0; i < 6; i = i + 1) begin read_byte(b); chk(b, ref_byte(4094 + i), "wrap at the end"); end
        end_read;

        // random reads at several clock dividers
        for (k = 0; k < 60; k = k + 1) begin
            div = 5 + (k % 7);
            reg_wr(12'h014, div);
            start = $urandom_range(0, 4095);
            nb = $urandom_range(1, 12);
            begin_read(8'h03, start);
            for (i = 0; i < nb; i = i + 1) begin read_byte(b); chk(b, ref_byte(start + i), "random read"); end
            end_read;
        end
        reg_wr(12'h014, 6);

        // a read cut in the middle, then a new command from the start
        begin_read(8'h03, 24'h20);
        read_byte(b); read_byte(b);
        end_read;
        begin_read(8'h03, 24'h40);
        read_byte(b); chk(b, ref_byte(64), "new command after a cut read");
        end_read;

        // a start while BUSY is ignored
        reg_wr(12'h000, 32'h1);
        reg_wr(12'h004, 32'h03);
        reg_wr(12'h004, 32'hFF);
        reg_wr(12'h008, 32'hFFFFFFFF);
        wait_idle;
        send_byte(8'h00); send_byte(8'h00); send_byte(8'h00);
        read_byte(b);
        chk(b, ref_byte(0), "BUSY start ignored");
        end_read;

        // a wrong instruction gets nothing back
        begin_read(8'h0B, 24'h0);
        for (i = 0; i < 4; i = i + 1) begin read_byte(b); chk(b, 8'h00, "unknown instruction reads 0"); end
        end_read;

        $display("checks=%0d errors=%0d", checks, errors);
        $display("SPI_tb RESULT: %s", (errors == 0 && checks > 0) ? "PASS" : "FAIL");
        $finish;
    end

    initial begin
        #200000000;
        $display("SPI_tb RESULT: FAIL (timeout)");
        $finish;
    end
endmodule
