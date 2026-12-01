`timescale 1ns / 1ps

// IMEM_tb: the shared instruction memory of the two-world design (SoC_Memory_Map.md), written before
// rtl/mem/IMEM.v. It fixes the block's interface and checks:
//   - held (Normal core in reset): the Secure side writes whole words and reads them back
//   - byte and halfword writes are refused
//   - released: the Normal side fetches the stored words, the Secure side gets errors only
//   - the memory reads on the rising edge and reads the next word ahead: running straight on or staying on
//     an address never waits, a jump waits exactly one cycle
//   - a fetch outside the 4 KB answers an all-zero word, it does not wrap around
//   - Boot Guard zeroization clears every word
`ifdef SRAM_MACRO
`define IMEM_MEM dut.u_macro.mem            // the IMEM is the SRAM macro model (N-46)
`else
`define IMEM_MEM dut.ram
`endif
module IMEM_tb;
    localparam [31:0] BASE  = 32'h7000_0000;
    localparam        WORDS = 1024;

    logic        clk = 0, rst = 1;
    logic [31:0] fetch_addr = 0;
    logic        released = 0, zero_en = 0;
    logic [9:0]  zero_addr = 0;
    logic        reg_wen = 0;
    logic [31:0] reg_waddr = BASE, reg_wdata = 0, reg_raddr = BASE;
    logic [3:0]  reg_wstrb = 4'hF;
    wire  [31:0] fetch_data, reg_rdata;
    wire         fetch_stall, werr, rerr;

    int checks = 0, errors = 0;
    logic [31:0] ref_mem [0:WORDS-1];

    always #5 clk = ~clk;

    IMEM dut (
        .clk(clk), .rst(rst), .released(released),
        .fetch_addr(fetch_addr), .fetch_data(fetch_data), .fetch_stall(fetch_stall),
        .zero_en(zero_en), .zero_addr(zero_addr),
        .reg_wen(reg_wen), .reg_waddr(reg_waddr), .reg_wdata(reg_wdata), .reg_wstrb(reg_wstrb),
        .reg_raddr(reg_raddr), .reg_rdata(reg_rdata), .werr(werr), .rerr(rerr)
    );

    task automatic chk(input logic [31:0] got, input logic [31:0] want, input string what);
        checks++;
        if (got !== want) begin
            errors++;
            $display("  FAIL %s: got %h, want %h", what, got, want);
        end
    endtask

    // Inputs change right after a rising edge, the memory works on the next one
    task automatic write(input int word, input logic [31:0] data, input logic [3:0] strb, input logic want_err,
                         input string what);
        @(posedge clk); #1;
        reg_waddr = BASE + word * 4; reg_wdata = data; reg_wstrb = strb; reg_wen = 1;
        #1 chk(werr, want_err, what);
        @(posedge clk); #1;
        reg_wen = 0;
    endtask

    task automatic read_secure(input int word, input logic [31:0] want, input string what);
        @(posedge clk); #1;
        reg_raddr = BASE + word * 4;
        @(posedge clk); #1;
        chk(rerr, 1'b0, {what, " (no error)"});
        chk(reg_rdata, want, what);
    endtask

    // A jump: an address that is neither the one just served nor the one after it
    task automatic fetch(input int word, input logic [31:0] want, input string what);
        @(posedge clk); #1;
        fetch_addr = word * 4;
        #1 chk(fetch_stall, 1'b1, {what, " (jump stalls)"});
        @(posedge clk); #1;
        chk(fetch_stall, 1'b0, {what, " (ready after one cycle)"});
        chk(fetch_data, want, what);
    endtask

    // The next word, or the same address again: served in the cycle the core asks
    task automatic step(input int word, input logic [31:0] want, input string what);
        @(posedge clk); #1;
        fetch_addr = word * 4;
        #1 chk(fetch_stall, 1'b0, {what, " (no wait)"});
        chk(fetch_data, want, what);
    endtask

    initial begin
        repeat (3) @(posedge clk);
        #1 rst = 0;

        // ---- held: the Secure side writes whole words and reads them ----
        for (int i = 0; i < WORDS; i++) begin
            ref_mem[i] = $urandom;
            write(i, ref_mem[i], 4'hF, 1'b0, "word write while held accepted");
        end
        write(5, 32'hDEAD_BEEF, 4'h1, 1'b1, "byte write refused");
        write(6, 32'hDEAD_BEEF, 4'hC, 1'b1, "halfword write refused");
        read_secure(5, ref_mem[5], "byte write changed nothing");
        read_secure(6, ref_mem[6], "halfword write changed nothing");
        for (int i = 0; i < WORDS; i += 7)
            read_secure(i, ref_mem[i], "read while held");

        // ---- released: fetch only ----
        @(posedge clk); #1 released = 1;
        for (int i = 1; i < WORDS; i += 7)
            fetch(i, ref_mem[i], "fetch");               // ends on the last word of the IMEM
        fetch(0, ref_mem[0], "fetch of the first word");
        // straight-line code never waits, also when the core stays on an address for a few cycles
        for (int i = 1; i < 40; i++) begin
            step(i, ref_mem[i], "straight line");
            repeat (i % 4) step(i, ref_mem[i], "core stalled on the address");
        end
        fetch(10, ref_mem[10], "jump back");
        step(11, ref_mem[11], "straight line after a jump");
        fetch(10, ref_mem[10], "jump back to the word just left");
        fetch(500, ref_mem[500], "jump forward");
        fetch(502, ref_mem[502], "skip of one word is a jump");
        fetch(0, ref_mem[0], "back to the first word");
        // low power: a held address does not read the RAM again (backdoor change must stay invisible)
        `IMEM_MEM[0] = ~ref_mem[0];
        repeat (3) @(posedge clk);
        #1 chk(fetch_stall, 1'b0, "held address does not stall");
        chk(fetch_data, ref_mem[0], "held address does not read the RAM again");
        `IMEM_MEM[0] = ref_mem[0];
        // the next word was read ahead and the RAM rests afterwards: a later backdoor change stays invisible
        `IMEM_MEM[1] = ~ref_mem[1];
        repeat (3) @(posedge clk);
        step(1, ref_mem[1], "next word comes from the read-ahead");
        `IMEM_MEM[1] = ref_mem[1];
        // random walk: whatever the address does, a served word is the stored word, and a held address
        // waits at most one cycle
        begin
            automatic int at = 1, waited = 0;
            int kind;
            for (int n = 0; n < 20000; n++) begin
                @(posedge clk); #1;
                kind = $urandom_range(0, 9);
                if (!fetch_stall) begin
                    if (kind < 5)       at = (at + 1) % WORDS;
                    else if (kind == 5) at = $urandom_range(0, WORDS - 1);
                    else if (kind == 6) at = (at > 0) ? at - 1 : 0;
                end else if (kind == 9) at = $urandom_range(0, WORDS - 1);      // redirect while waiting
                if (fetch_addr == at * 4 && fetch_stall) waited++; else waited = 0;
                fetch_addr = at * 4;
                #1;
                if (!fetch_stall) chk(fetch_data, ref_mem[at], "random walk");
                if (waited > 1)   chk(1, 0, "an address waited more than one cycle");
            end
        end
        // past the end in a straight line: zero words, never word 0
        fetch(WORDS - 2, ref_mem[WORDS - 2], "next to last word");
        step(WORDS - 1, ref_mem[WORDS - 1], "last word");
        step(WORDS, 32'h0, "runs one word past the end");
        // outside the 4 KB: an all-zero word (illegal instruction), never an alias of word 0
        fetch(5, ref_mem[5], "back inside");
        fetch(WORDS, 32'h0, "fetch one word past the end");
        fetch(0, ref_mem[0], "fetch back inside");
        fetch(32'h1000_0000, 32'h0, "fetch with only a high address bit set");
        chk(reg_rdata, 32'h0, "no data on the Secure read port after release");
        @(posedge clk); #1 reg_raddr = BASE;
        @(posedge clk); #1 chk(rerr, 1'b1, "read after release refused");
        write(8, 32'h1234_5678, 4'hF, 1'b1, "write after release refused");
        // ---- a system reset holds the Normal core again, the words are still there ----
        @(posedge clk); #1 released = 0;
        read_secure(8, ref_mem[8], "write after release changed nothing");

        // new words written while held are fetched after the next release, nothing stale from the read-ahead
        @(posedge clk); #1 released = 1;
        fetch(3, ref_mem[3], "fetch before the second hold");
        step(3, ref_mem[3], "same address");
        @(posedge clk); #1 released = 0;
        ref_mem[3] = ~ref_mem[3];
        ref_mem[4] = ~ref_mem[4];
        write(3, ref_mem[3], 4'hF, 1'b0, "rewrite word 3");
        write(4, ref_mem[4], 4'hF, 1'b0, "rewrite word 4");
        @(posedge clk); #1 released = 1; fetch_addr = 3 * 4;
        #1 chk(fetch_stall, 1'b1, "first fetch after a release waits");
        @(posedge clk); #1 chk(fetch_data, ref_mem[3], "new word 3");
        step(4, ref_mem[4], "new word 4");
        @(posedge clk); #1 released = 0;

        // ---- Boot Guard zeroization ----
        for (int i = 0; i < WORDS; i++) begin
            @(posedge clk); #1;
            zero_addr = i; zero_en = 1;
        end
        @(posedge clk); #1 zero_en = 0;
        for (int i = 0; i < WORDS; i++)
            read_secure(i, 32'h0, "zeroized word");

        $display("checks=%0d errors=%0d", checks, errors);
        $display("IMEM_tb RESULT: %s", (errors == 0 && checks > 0) ? "PASS" : "FAIL");
        $finish;
    end
endmodule
