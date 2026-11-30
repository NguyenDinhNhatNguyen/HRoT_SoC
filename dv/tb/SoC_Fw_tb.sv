`timescale 1ns/1ps
// SoC_Fw_tb: the real Secure Boot firmware (fw/secure_boot, P-13) on the whole SoC.
//  - Since 30/11 the firmware hashes the App ROM with the CPU (Secure DMA dropped): the CPU reads each App ROM
//    word once, then APP_VER once more, and the Secure DMA (still in the RTL until N-45) must stay idle
//  - Boot ROM = fw/build/firmware_imem.hex (make fw), RAM = firmware_dmem.hex, App ROM = sim/app.hex
//    (dv/sw/mkhex.py), golden hash = sim/fw_golden.hex (fw/tools/golden.py app.hex) written into the
//    Boot ROM slot at SB_GOLDEN_ADDR (0xFE0) right after the ROM loads its image
//  - default run : good image, the firmware must print the right hash, release the App, and the App must run
//  - +TAMPER     : one App ROM bit flipped, the firmware must lock the App out (Boot Guard) and clear its RAM
//  - UART0 log is taken from the APB writes to TXDATA (the firmware waits for room, so nothing is dropped)
//  - The Master must never trap (mcause stays 0) and the Master AXI bus must see no error response
//  - Since 04/11 the firmware runs the WDT (1 s): it must be on, kicked, and never have fired
//  - VERIFY_GATE = 0: the firmware still runs Boot_Verifier: good image -> VERIFIED and KEY_LOCK, tampered -> never
//  - +FAULT      : good image, but the CPU's load of APP_VER (0x6000_0FFC, the second read of that word, after the
//    hash) gets an access fault: data_err is forced for that response (the real bus answers OKAY there), the
//    trap handler must lock the App out
// Run from sim/ (sim/run_fw.do). Ends with "SoC_Fw_tb RESULT: PASS|FAIL".
`ifdef SRAM_MACRO
`define APP_RAM dut.app_ram.u_macro.mem   // the App RAM is the SRAM macro model (P-21)
`else
`define APP_RAM dut.app_ram.ram
`endif
module SoC_Fw_tb;

    localparam MAXC      = 2000000;     // cycle limit: about 110 log characters at 115200 baud dominate
    localparam GOLD_WORD = 1016;        // 0xFE0 / 4

    reg clk = 0;
    reg rst = 1;
    always #5 clk = ~clk;

    wire [7:0] led;
    wire [7:0] gpio1_o;
    wire       uart0_tx;
    wire       uart1_tx;

    // VERIFY_GATE = 0: Boot_Verifier is being removed, the release is the firmware's decision
    SoC_Top #(.VERIFY_GATE(0), .BOOT_HEX("../fw/build/firmware_imem.hex"), .RAM_HEX("../fw/build/firmware_dmem.hex"),
              .APP_HEX("app.hex")) dut(
        .clk(clk), .reset_system(rst), .app_running(),
        .uart0_tx(uart0_tx), .uart0_rx(1'b1), .gpio0_o(led), .gpio0_i(8'h00), .boot_strap(4'h0),
        .uart1_tx(uart1_tx), .uart1_rx(1'b1), .gpio1_o(gpio1_o), .gpio1_i(8'h00));

    // +FAULT: access fault on the APP_VER load. The hash reads 0x6000_0FFC first, so only the second read faults
    // (the force takes a plain wire: iverilog evaluates an expression on the right of a force only once)
    integer fault = 0;
    reg     ver_word_read = 0;
    wire    ver_resp = dut.master_resp_valid && dut.master_data_re && dut.master_data_addr == 32'h6000_0FFC;
    wire    fault_err = ver_resp && ver_word_read;
    always @(posedge clk)
        if (ver_resp)
            ver_word_read <= 1'b1;
    initial begin
        if ($test$plusargs("FAULT")) begin
            fault = 1;
            force dut.master_core.data_err = fault_err;
        end
    end

    // Golden hash into the Boot ROM, +TAMPER after that (the ROMs load their images at time 0)
    reg [31:0] golden [0:7];
    integer    tamper = 0;
    integer    k;
    initial begin
        if ($test$plusargs("TAMPER"))
            tamper = 1;
        $readmemh("fw_golden.hex", golden);
        #1;
        for (k = 0; k < 8; k = k + 1)
            dut.boot_rom.rom[GOLD_WORD + k] = golden[k];
        if (tamper)
            dut.app_rom.rom[0] = dut.app_rom.rom[0] ^ 32'h1;
    end

    // UART0 log from the APB writes to TXDATA, plus a sliding window to spot the result lines
    reg [8*80-1:0] win = 0;
    reg [8*64-1:0] hash_txt = 0;
    integer        nchar = 0;
    integer        hash_left = 0;
    reg            seen_start = 0;
    reg            seen_released = 0;
    reg            seen_locked = 0;
    reg            seen_hash = 0;
    reg            seen_trap = 0;
    reg      [7:0] ch;
    always @(posedge clk) begin
        if (dut.uart0.PSEL && dut.uart0.PENABLE && dut.uart0.PWRITE && dut.uart0.PADDR == 12'h000) begin
            ch = dut.uart0.PWDATA[7:0];
            nchar = nchar + 1;
            win = {win[8*79-1:0], ch};
            if (hash_left > 0) begin
                hash_txt = {hash_txt[8*63-1:0], ch};
                hash_left = hash_left - 1;
            end
            if (win[8*16-1:0] == "HRoT secure boot")
                seen_start = 1;
            if (win[8*13-1:0] == "App ROM hash ") begin
                seen_hash = 1;
                hash_left = 64;
            end
            if (win[8*12-1:0] == "App released")
                seen_released = 1;
            if (win[8*14-1:0] == "App locked out")
                seen_locked = 1;
            if (win[8*20-1:0] == "Trap mcause 00000005")
                seen_trap = 1;
        end
    end

    // App ROM reads that the Master Core makes itself (responses routed to the CPU): 1024 for the hash, then
    // APP_VER once more unless the hash already failed. The Secure DMA must never start
    integer dma_busy_cycles = 0;
    integer cpu_rom_reads = 0;
    always @(posedge clk) begin
        if (dut.dma.busy)
            dma_busy_cycles = dma_busy_cycles + 1;
        if (dut.master_resp_valid && dut.master_data_re && dut.master_data_addr[31:16] == 16'h6000)
            cpu_rom_reads = cpu_rom_reads + 1;
    end

    // WDT reset requests (the firmware must keep it from firing)
    integer wdt_fired = 0;
    always @(posedge clk)
        if (dut.wdt.rst_req === 1'b1)
            wdt_fired = wdt_fired + 1;

    // Error responses on the Master AXI bus
    integer bus_errs = 0;
    always @(posedge clk) begin
        if (dut.M_AXI_BVALID && dut.M_AXI_BREADY && dut.M_AXI_BRESP[1])
            bus_errs = bus_errs + 1;
        if (dut.M_AXI_RVALID && dut.M_AXI_RREADY && dut.M_AXI_RRESP[1])
            bus_errs = bus_errs + 1;
    end

    // Golden words as the hex text the firmware prints: big-endian words H0..H7 (I-03), so word by word
    function [8*64-1:0] golden_text(input integer dummy);
        integer w;
        integer b;
        integer n;
        reg [7:0] byte_v;
        reg [3:0] nib;
        begin
            golden_text = 0;
            for (w = 0; w < 8; w = w + 1) begin
                for (b = 3; b >= 0; b = b - 1) begin
                    byte_v = golden[w] >> (8 * b);
                    for (n = 1; n >= 0; n = n - 1) begin
                        nib = byte_v >> (4 * n);
                        golden_text = {golden_text[8*63-1:0], (nib < 10) ? (8'd48 + nib) : (8'd87 + nib)};
                    end
                end
            end
        end
    endfunction

    integer cyc = 0;
    integer i;
    integer zeros;
    reg     ok;
    initial begin
        repeat (3) @(posedge clk);
        #1 rst = 0;
        while (led === 8'h00 && cyc < MAXC) begin
            @(posedge clk);
            cyc = cyc + 1;
        end
        repeat (2000) @(posedge clk);        // UART drains, the App gets to run
        zeros = 0;
        for (i = 0; i < 1024; i = i + 1)
            if (`APP_RAM[i] === 32'b0)
                zeros = zeros + 1;
        $display("%s run: firmware finished after %0d cycles, LED=%h", fault ? "Fault" : tamper ? "Tampered" : "Good", cyc, led);
        $display("UART0 %0d chars, hash printed: %0s", nchar, seen_hash ? hash_txt : "(none)");
        $display("golden                 : %0s", golden_text(0));
        $display("app_core_reset_n=%b lock=%b zero_done=%b app_ram[0]=%0d zeroed words=%0d mcause=%h bus errors=%0d",
                 dut.app_core_reset_n, dut.syscsr.lock_q, dut.syscsr.zero_done, `APP_RAM[0], zeros,
                 dut.master_core.u_CSR_Unit.mcause, bus_errs);
        $display("App ROM reads by the CPU=%0d (expected %0d), Secure DMA busy cycles=%0d (expected 0)",
                 cpu_rom_reads, tamper ? 1024 : 1025, dma_busy_cycles);
        $display("WDT en=%b count=%0d (load %0d), WDT reset requests=%0d", dut.wdt.en, dut.wdt.count, dut.wdt.load,
                 wdt_fired);
        $display("Boot_Verifier checked=%b verified=%b fail=%b key_lock=%b", dut.boot_verifier.checked,
                 dut.boot_verifier.ok_q, dut.boot_verifier.fail_q, dut.boot_verifier.key_lock);
        ok = (cyc < MAXC) && seen_start && seen_hash && bus_errs == 0
             && dut.master_core.u_CSR_Unit.mcause === (fault ? 32'd5 : 32'b0)
             && dma_busy_cycles == 0 && cpu_rom_reads == (tamper ? 1024 : 1025)
             && dut.wdt.en === 1'b1 && dut.wdt.load == 32'd50_000_000 && wdt_fired == 0;
        if (fault)
            ok = ok && led == 8'hAF && seen_trap && seen_locked && !seen_released && dut.app_core_reset_n === 1'b0
                    && dut.syscsr.lock_q === 1'b1 && dut.syscsr.zero_done === 1'b1
                    && dut.master_core.u_CSR_Unit.mtval === 32'h6000_0FFC && dut.boot_verifier.checked === 1'b0
                    && dut.boot_verifier.key_lock === 1'b1;
        else if (tamper)
            ok = ok && led == 8'hEE && seen_locked && !seen_released && dut.app_core_reset_n === 1'b0
                    && dut.boot_verifier.ok_q === 1'b0
                    && dut.syscsr.lock_q === 1'b1 && dut.syscsr.zero_done === 1'b1 && zeros == 1024
                    && hash_txt != golden_text(0);
        else
            ok = ok && led == 8'h01 && seen_released && !seen_locked && dut.app_core_reset_n === 1'b1
                    && dut.boot_verifier.ok_q === 1'b1 && dut.boot_verifier.key_lock === 1'b1
                    && dut.syscsr.lock_q === 1'b0 && `APP_RAM[0] === 42 && hash_txt == golden_text(0);
        $display("SoC_Fw_tb RESULT: %s", ok ? "PASS" : "FAIL");
        $finish;
    end

endmodule
