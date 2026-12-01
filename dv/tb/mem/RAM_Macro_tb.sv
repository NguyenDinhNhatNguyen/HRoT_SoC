`timescale 1ns / 1ps
// RAM_Macro_tb: random test of the SRAM macro wrapper RAM_Macro_Axi behind the real AXI4_Lite_Slave_Template,
// both sizes side by side: 8 KB (two macros, Master RAM) and 4 KB (one macro, App RAM). Random reads, full and
// partial writes with 0 to 3 idle cycles between transactions. A transaction starts the cycle after the
// previous B or R handshake, the fastest a master allows. Also checks that the read-modify-write cycle never
// meets a new write strobe
// Run from sim/: vsim -c -do run_ram.do. Ends with "RAM_Macro_tb RESULT: PASS|FAIL".
module RAM_Macro_tb;

    reg clk = 1'b0;
    always #5 clk = ~clk;
    reg rst = 1'b1;

    integer errors = 0;
    integer checks = 0;

    task automatic expect32(input [31:0] got, input [31:0] exp, input string what);
        checks = checks + 1;
        if (got !== exp) begin
            errors = errors + 1;
            if (errors <= 10) $display("FAIL: %0s got %h expected %h (t=%0t)", what, got, exp, $time);
        end
    endtask

    function automatic [31:0] merge(input [31:0] old, input [31:0] nw, input [3:0] s);
        merge = {s[3] ? nw[31:24] : old[31:24], s[2] ? nw[23:16] : old[23:16],
                 s[1] ? nw[15:8]  : old[15:8],  s[0] ? nw[7:0]   : old[7:0]};
    endfunction

    // ------------------------------------------------------------------ 8 KB wrapper
    reg         awvalid = 0, wvalid = 0, bready = 1, arvalid = 0, rready = 1;
    reg  [31:0] awaddr = 0, wdata = 0, araddr = 0;
    reg  [3:0]  wstrb = 0;
    wire        awready, wready, bvalid, arready, rvalid;
    wire [1:0]  bresp, rresp;
    wire [31:0] rdata;
    wire        reg_wen;
    wire [31:0] reg_waddr, reg_wdata, reg_raddr, reg_rdata;
    wire [3:0]  reg_wstrb;
    reg  [31:0] ref_a [0:2047];

    AXI4_Lite_Slave_Template u_axi (
        .clk(clk), .reset(rst),
        .S_AXI_AWVALID(awvalid), .S_AXI_AWREADY(awready), .S_AXI_AWADDR(awaddr),
        .S_AXI_WVALID(wvalid),   .S_AXI_WREADY(wready),   .S_AXI_WDATA(wdata), .S_AXI_WSTRB(wstrb),
        .S_AXI_BVALID(bvalid),   .S_AXI_BREADY(bready),   .S_AXI_BRESP(bresp),
        .S_AXI_ARVALID(arvalid), .S_AXI_ARREADY(arready), .S_AXI_ARADDR(araddr),
        .S_AXI_RVALID(rvalid),   .S_AXI_RREADY(rready),   .S_AXI_RDATA(rdata), .S_AXI_RRESP(rresp),
        .reg_wen(reg_wen), .reg_waddr(reg_waddr), .reg_wdata(reg_wdata), .reg_wstrb(reg_wstrb),
        .reg_raddr(reg_raddr), .reg_rdata(reg_rdata), .werr(1'b0), .rerr(1'b0));

    RAM_Macro_Axi u_ram (.clk(clk), .rst(rst), .reg_wen(reg_wen), .reg_waddr(reg_waddr),
                         .reg_wdata(reg_wdata), .reg_wstrb(reg_wstrb), .reg_raddr(reg_raddr),
                         .reg_rdata(reg_rdata));

    // The 4 KB wrapper sees the same transactions, its word address wraps at 1024
    wire [31:0] rdata4;
    wire        reg_wen4;
    wire [31:0] reg_waddr4, reg_wdata4, reg_raddr4, reg_rdata4;
    wire [3:0]  reg_wstrb4;
    reg  [31:0] ref_b [0:1023];

    AXI4_Lite_Slave_Template u_axi4 (
        .clk(clk), .reset(rst),
        .S_AXI_AWVALID(awvalid), .S_AXI_AWREADY(), .S_AXI_AWADDR(awaddr),
        .S_AXI_WVALID(wvalid),   .S_AXI_WREADY(),  .S_AXI_WDATA(wdata), .S_AXI_WSTRB(wstrb),
        .S_AXI_BVALID(),         .S_AXI_BREADY(bready), .S_AXI_BRESP(),
        .S_AXI_ARVALID(arvalid), .S_AXI_ARREADY(), .S_AXI_ARADDR(araddr),
        .S_AXI_RVALID(),         .S_AXI_RREADY(rready), .S_AXI_RDATA(rdata4), .S_AXI_RRESP(),
        .reg_wen(reg_wen4), .reg_waddr(reg_waddr4), .reg_wdata(reg_wdata4), .reg_wstrb(reg_wstrb4),
        .reg_raddr(reg_raddr4), .reg_rdata(reg_rdata4), .werr(1'b0), .rerr(1'b0));

    RAM_Macro_Axi #(.BANKS(1)) u_ram4 (.clk(clk), .rst(rst), .reg_wen(reg_wen4), .reg_waddr(reg_waddr4),
                                       .reg_wdata(reg_wdata4), .reg_wstrb(reg_wstrb4), .reg_raddr(reg_raddr4),
                                       .reg_rdata(reg_rdata4));

    // The write cycle of a read-modify-write (pend_q) must never meet a new write strobe
    always @(posedge clk) if (!rst && u_ram.pend_q && reg_wen) begin
        errors = errors + 1;
        $display("FAIL: new write strobe in the cycle of a read-modify-write (t=%0t)", $time);
    end

    // Called at a rising edge plus 1 ns, returns at the edge that ends the B handshake
    task automatic axi_write(input [10:0] w, input [31:0] d, input [3:0] s);
        begin
            awvalid = 1; awaddr = {19'h0, w, 2'b00}; wvalid = 1; wdata = d; wstrb = s;
            do @(posedge clk); while (!(awready && wready));
            // AXI leaves the payload undefined once VALID is low, so the wrapper must keep its own copy
            #1; awvalid = 0; wvalid = 0; awaddr = $urandom; wdata = $urandom; wstrb = $urandom;
            do @(posedge clk); while (!bvalid);
            ref_a[w] = merge(ref_a[w], d, s);
            ref_b[w[9:0]] = merge(ref_b[w[9:0]], d, s);
        end
    endtask

    task automatic axi_read(input [10:0] w);
        begin
            arvalid = 1; araddr = {19'h0, w, 2'b00};
            do @(posedge clk); while (!arready);
            #1; arvalid = 0; araddr = $urandom;
            do @(posedge clk); while (!rvalid);
            expect32(rdata, ref_a[w], "axi read data");
            expect32(rdata4, ref_b[w[9:0]], "4 KB wrapper read data");
        end
    endtask

    // ------------------------------------------------------------------ test
    integer i, n, r, nops;
    reg [10:0] wa;
    reg [3:0]  ws;
    initial begin
        for (i = 0; i < 1024; i = i + 1) ref_b[i] = 32'h0;
        for (i = 0; i < 2048; i = i + 1) ref_a[i] = 32'h0;
        repeat (3) @(posedge clk);
        #1 rst = 1'b0;
        @(posedge clk); #1;

        // The macros start unknown: write zero everywhere first
        #1;
        for (i = 0; i < 2048; i = i + 1) begin axi_write(i[10:0], 32'h0, 4'hF); #1; end
        for (n = 0; n < 6000; n = n + 1) begin
            wa = (n < 4000) ? $urandom_range(0, 31) + ($urandom_range(0, 1) ? 1024 : 0) : $urandom_range(0, 2047);
            r  = $urandom_range(0, 99);
            if (r < 40)      axi_read(wa);
            else if (r < 60) axi_write(wa, $urandom, 4'hF);
            else begin
                ws = $urandom_range(1, 14);
                axi_write(wa, $urandom, ws);
            end
            #1;
            repeat ($urandom_range(0, 3)) begin @(posedge clk); #1; end
        end
        // Write then read the same word with no gap, partial and full
        axi_write(11'd7, 32'hDEADBEEF, 4'hF); #1;
        axi_write(11'd7, 32'h000000AA, 4'h1); #1;
        axi_read(11'd7); #1;
        expect32(ref_a[7], 32'hDEADBEAA, "axi SB reference");
        // the two banks do not alias: word 5 and word 1029 keep their own value, also for partial writes
        axi_write(11'd5, 32'h11111111, 4'hF); #1;
        axi_write(11'd1029, 32'h22222222, 4'hF); #1;
        axi_write(11'd1029, 32'h000000AB, 4'h1); #1;
        axi_read(11'd5); #1;
        axi_read(11'd1029); #1;
        expect32(ref_a[1029], 32'h222222AB, "axi upper bank SB reference");
        for (i = 0; i < 2048; i = i + 1) begin axi_read(i[10:0]); #1; end

        $display("RAM_Macro_tb: %0d checks, %0d errors", checks, errors);
        if (errors == 0) $display("RAM_Macro_tb RESULT: PASS");
        else             $display("RAM_Macro_tb RESULT: FAIL");
        $finish;
    end

    initial begin
        #200000000;
        $display("RAM_Macro_tb RESULT: FAIL (timeout)");
        $finish;
    end
endmodule
