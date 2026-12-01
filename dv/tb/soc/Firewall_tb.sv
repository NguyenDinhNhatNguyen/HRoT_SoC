`timescale 1ns/1ps
// Firewall_tb: the Secure core reaches the App RAM only while the App Core is held and not being zeroized.
// Open: writes and reads pass through unchanged. Closed: no write strobe reaches the RAM, werr and rerr,
// reads return 0. Run from sim/ (sim/run_firewall.do). Ends with "Firewall_tb RESULT: PASS|FAIL".
module Firewall_tb;
    reg         held = 0, zero_busy = 0, reg_wen = 0;
    reg  [31:0] reg_waddr = 0, reg_wdata = 0, reg_raddr = 0, ram_rdata = 0;
    reg  [3:0]  reg_wstrb = 0;
    wire [31:0] reg_rdata, ram_waddr, ram_wdata, ram_raddr;
    wire [3:0]  ram_wstrb;
    wire        werr, rerr, ram_wen;

    Firewall dut (.held(held), .zero_busy(zero_busy),
        .reg_wen(reg_wen), .reg_waddr(reg_waddr), .reg_wdata(reg_wdata), .reg_wstrb(reg_wstrb),
        .reg_raddr(reg_raddr), .reg_rdata(reg_rdata), .werr(werr), .rerr(rerr),
        .ram_wen(ram_wen), .ram_waddr(ram_waddr), .ram_wdata(ram_wdata), .ram_wstrb(ram_wstrb),
        .ram_raddr(ram_raddr), .ram_rdata(ram_rdata));

    integer checks = 0, errors = 0, n;
    reg     open_;
    task chk(input [31:0] got, input [31:0] want, input [8*24-1:0] what);
        begin
            checks = checks + 1;
            if (got !== want) begin
                errors = errors + 1;
                if (errors <= 10) $display("FAIL %0s: got %h want %h (held=%b busy=%b)", what, got, want, held, zero_busy);
            end
        end
    endtask

    initial begin
        for (n = 0; n < 4000; n = n + 1) begin
            {held, zero_busy, reg_wen} = $urandom;
            reg_waddr = $urandom; reg_wdata = $urandom; reg_raddr = $urandom; ram_rdata = $urandom;
            reg_wstrb = $urandom;
            #1;
            open_ = held & ~zero_busy;
            chk(ram_wen, reg_wen & open_, "ram write strobe");
            chk(werr, reg_wen & ~open_, "write error");
            chk(rerr, !open_, "read error");
            chk(reg_rdata, open_ ? ram_rdata : 32'b0, "read data");
            chk(ram_waddr, reg_waddr, "write address");
            chk(ram_wdata, reg_wdata, "write data");
            chk(ram_wstrb, reg_wstrb, "byte strobes");
            chk(ram_raddr, reg_raddr, "read address");
            #1;
        end
        $display("checks=%0d errors=%0d", checks, errors);
        $display("Firewall_tb RESULT: %s", (errors == 0 && checks > 0) ? "PASS" : "FAIL");
        $finish;
    end
endmodule
