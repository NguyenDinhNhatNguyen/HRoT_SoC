`timescale 1ns/1ps
// SoC_Fw_tb: the real Secure Boot firmware (fw/secure_boot, P-13) on the whole SoC.
//  - The firmware reads each word of the image once into Secure RAM over SPI (the header, then exactly the code,
//    data and tag, nothing past the tag), checks the HMAC tag of that copy and writes its code to the IMEM. The
//    testbench changes the App ROM right after the last read: the IMEM must not change
//  - Boot ROM = fw/build/firmware_imem.hex (make fw), RAM = firmware_dmem.hex, App ROM = sim/fw_app.hex: the
//    3-word App of dv/sw/mkhex.py signed by fw/tools/rom_image.py pack-hex (header, code, tag, P-25)
//  - default run : good image, the tag the firmware prints must be the stored tag, the IMEM must hold the code
//    then zeros, the App must be released and run
//  - +TAMPER     : one code bit flipped, the printed tag must differ, the firmware must lock the App out
//    (Boot Guard), clear its RAM and leave the IMEM empty
//  - UART0 log is taken from the APB writes to TXDATA (the firmware waits for room, so nothing is dropped)
//  - The Master must never trap (mcause stays 0) and the Master AXI bus must see no error response
//  - Since 04/11 the firmware runs the WDT (1 s): it must be on, kicked, and never have fired
//  - The release is the Secure firmware's decision (P-25, 30/11)
//  - +HEADER     : the version word of the header raised from 1 to 2 with the tag left as built (an attacker
//    relabelling an image): the tag covers the header, so the firmware must report "Tag mismatch" and lock the
//    App out like +TAMPER (P-25, attack case for P-32)
//  - +ROLLBACK   : the App ROM holds sim/fw_app_v0.hex, the same App signed with version 0 (an old release that
//    is still correctly signed). The tag printed must match the stored tag, then the firmware must report
//    "Version below the floor" and lock the App out (anti-rollback, SR-06, P-32)
//  - +BADLEN     : a hostile flash (P-32): code_len in the header raised to 4080, so the tag would lie past the
//    4 KB. The firmware must report "Bad image header" after reading only the 8 header words, compute no tag
//    and lock the App out
//  - +FAULT      : good image, but the CPU's load of the last flash word (SPI RXDATA 0x2002_000C, the last tag word) gets an access
//    fault: data_err is forced for that response (the real bus answers OKAY there), the trap handler must
//    lock the App out
// Run from sim/ (sim/run_fw.do). Ends with "SoC_Fw_tb RESULT: PASS|FAIL".
`ifdef SRAM_MACRO
`define APP_RAM dut.app_ram.u_macro0.mem  // the App RAM is the SRAM macro model (P-21)
`define IMEM    dut.imem.u_macro.mem
`else
`define APP_RAM dut.app_ram.ram
`define IMEM    dut.imem.ram
`endif
module SoC_Fw_tb;

    // Boot epoch record of the Master RAM at power-up (fw/linker.ld .noinit)
`define RAM_PU_MACRO dut.master_ram.u_macro0
    `include "ram_powerup.svh"

    localparam MAXC      = 2000000;     // cycle limit: about 110 log characters at 115200 baud dominate
    localparam HDR_WORDS = 8;           // fw_image.h header, 32 bytes

    reg clk = 0;
    reg rst = 1;
    always #5 clk = ~clk;

    wire [7:0] led;
    wire [7:0] gpio1_o;
    wire       uart0_tx;
    wire       uart1_tx;

    wire spi_sck, spi_cs_n, spi_mosi, spi_miso;

    SoC_Top #(.BOOT_HEX("../fw/build/firmware_imem.hex"), .RAM_HEX("../fw/build/firmware_dmem.hex")) dut (
        .clk(clk), .reset_system(rst), .app_running(),
        .uart0_tx(uart0_tx), .uart0_rx(1'b1), .boot_status(led), .boot_strap(4'h0),
        .uart1_tx(uart1_tx), .uart1_rx(1'b1), .gpio1_o(gpio1_o), .gpio1_i(8'h00),
        .spi_sck(spi_sck), .spi_cs_n(spi_cs_n), .spi_mosi(spi_mosi), .spi_miso(spi_miso)
    );

    // The flash with the signed App image, outside the SoC on the SPI pins
    SPI_Flash_ROM #(.INIT_FILE("fw_app.hex")) flash_rom (
        .clk(clk), .sck(spi_sck), .cs_n(spi_cs_n), .mosi(spi_mosi), .miso(spi_miso)
    );

    // +FAULT: access fault on the load of the last flash word (the last SPI RXDATA read, the last tag word)
    // (the force takes a plain wire: iverilog evaluates an expression on the right of a force only once)
    integer fault = 0;
    integer    cpu_rom_reads = 0;
    integer    img_words = 1024;                // header + code + data + tag, set from the header at time 1
    wire    fault_err = dut.master_resp_valid && dut.master_data_re && dut.master_data_addr == 32'h2002_000C
                              && cpu_rom_reads == img_words - 1;
    initial begin
        if ($test$plusargs("FAULT")) begin
            fault = 1;
            force dut.master_core.data_err = fault_err;
        end
    end

    // +TAMPER: one bit of the first code word. +HEADER: version word 2 of the header set to 2.
    // Both after the ROMs load their images at time 0
    integer    tamper = 0;
    integer    header = 0;
    integer    rollback = 0;
    integer    badlen = 0;
    initial begin
        if ($test$plusargs("BADLEN"))
            badlen = 1;
        if ($test$plusargs("TAMPER"))
            tamper = 1;
        if ($test$plusargs("HEADER"))
            header = 1;
        if ($test$plusargs("ROLLBACK"))
            rollback = 1;
        #1;
        if (rollback)
            $readmemh("fw_app_v0.hex", flash_rom.app_rom.rom);
        if (tamper)
            flash_rom.app_rom.rom[HDR_WORDS] = flash_rom.app_rom.rom[HDR_WORDS] ^ 32'h1;
        if (header)
            flash_rom.app_rom.rom[2] = 32'd2;
        img_words = HDR_WORDS + (flash_rom.app_rom.rom[3] + flash_rom.app_rom.rom[4]) / 4 + 8;
        if (badlen) begin
            flash_rom.app_rom.rom[3] = 32'd4080;
            img_words = HDR_WORDS;             // only the header may be read
        end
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
    reg            seen_mismatch = 0;
    reg            seen_floor = 0;
    reg            seen_badhdr = 0;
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
            if (win[8*8-1:0] == "App tag ") begin
                seen_hash = 1;
                hash_left = 64;
            end
            if (win[8*12-1:0] == "App released")
                seen_released = 1;
            if (win[8*14-1:0] == "App locked out")
                seen_locked = 1;
            if (win[8*20-1:0] == "Trap mcause 00000005")
                seen_trap = 1;
            if (win[8*12-1:0] == "Tag mismatch")
                seen_mismatch = 1;
            if (win[8*23-1:0] == "Version below the floor")
                seen_floor = 1;
            if (win[8*16-1:0] == "Bad image header")
                seen_badhdr = 1;
        end
    end

    // Flash words that the Master Core reads through the SPI RXDATA register (N-53): each word of the image
    // exactly once, none past the tag. After the last one the testbench changes the App ROM: the IMEM must still
    // get the words that were read
    reg [31:0] image [0:1023];
    integer    w_i;
    always @(posedge clk) begin
        if (dut.master_resp_valid && dut.master_data_re && dut.master_data_addr == 32'h2002_000C) begin
            cpu_rom_reads = cpu_rom_reads + 1;
            if (cpu_rom_reads == img_words) begin
                for (w_i = 0; w_i < 1024; w_i = w_i + 1)
                    image[w_i] = flash_rom.app_rom.rom[w_i];
                #1;
                flash_rom.app_rom.rom[1] = ~flash_rom.app_rom.rom[1];
            end
        end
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

    // Stored tag as the hex text the firmware prints for the tag it computed: the tag bytes in memory order,
    // so the bytes of each little-endian word from bits [7:0] up
    function [8*64-1:0] tag_text(input integer dummy);
        integer w;
        integer b;
        integer n;
        integer base;
        reg [7:0] byte_v;
        reg [3:0] nib;
        begin
            tag_text = 0;
            base = HDR_WORDS + image[3] / 4;
            for (w = 0; w < 8; w = w + 1) begin
                for (b = 0; b < 4; b = b + 1) begin
                    byte_v = image[base + w] >> (8 * b);
                    for (n = 1; n >= 0; n = n - 1) begin
                        nib = byte_v >> (4 * n);
                        tag_text = {tag_text[8*63-1:0], (nib < 10) ? (8'd48 + nib) : (8'd87 + nib)};
                    end
                end
            end
        end
    endfunction

    integer cyc = 0;
    integer i;
    integer zeros, izeros, isame;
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
        izeros = 0;
        isame = 0;
        for (i = 0; i < 1024; i = i + 1) begin
            if (`APP_RAM[i] === 32'b0)
                zeros = zeros + 1;
            if (`IMEM[i] === 32'b0)
                izeros = izeros + 1;
            if (`IMEM[i] === (i < image[3] / 4 ? image[HDR_WORDS + i] : 32'b0))
                isame = isame + 1;
        end
        $display("IMEM words equal to the verified code then zeros=%0d, zeroed=%0d", isame, izeros);
        $display("%s run: firmware finished after %0d cycles, LED=%h", fault ? "Fault" : tamper ? "Tampered" : header ? "Header" :
                 rollback ? "Rollback" : badlen ? "Bad length" : "Good", cyc,
                 led);
        $display("UART0 %0d chars, tag printed: %0s", nchar, seen_hash ? hash_txt : "(none)");
        $display("stored tag            : %0s", tag_text(0));
        $display("app_core_reset_n=%b lock=%b zero_done=%b app_ram[0]=%0d zeroed words=%0d mcause=%h bus errors=%0d",
                 dut.app_core_reset_n, dut.syscsr.lock_q, dut.syscsr.zero_done, `APP_RAM[0], zeros,
                 dut.master_core.u_CSR_Unit.mcause, bus_errs);
        $display("Flash words read by the CPU=%0d (expected %0d, the image)", cpu_rom_reads, img_words);
        $display("WDT en=%b count=%0d (load %0d), WDT reset requests=%0d", dut.wdt.en, dut.wdt.count, dut.wdt.load,
                 wdt_fired);
        ok = (cyc < MAXC) && seen_start && (fault || badlen || seen_hash) && bus_errs == 0
             && dut.master_core.u_CSR_Unit.mcause === (fault ? 32'd5 : 32'b0)
             && cpu_rom_reads == img_words && img_words < 1024 && (badlen || img_words > HDR_WORDS)
             && dut.wdt.en === 1'b1 && dut.wdt.load == 32'd50_000_000 && wdt_fired == 0;
        if (fault)
            ok = ok && led == 8'hAF && seen_trap && seen_locked && !seen_released && dut.app_core_reset_n === 1'b0
                    && dut.syscsr.lock_q === 1'b1 && dut.syscsr.zero_done === 1'b1 && izeros == 1024
                    && dut.master_core.u_CSR_Unit.mtval === 32'h2002_000C;
        else if (badlen)
            ok = ok && led == 8'hEE && seen_badhdr && !seen_hash && seen_locked && !seen_released
                    && dut.app_core_reset_n === 1'b0 && dut.syscsr.lock_q === 1'b1 && dut.syscsr.zero_done === 1'b1
                    && izeros == 1024;
        else if (rollback)
            ok = ok && led == 8'hEE && seen_floor && !seen_mismatch && seen_locked && !seen_released
                    && dut.app_core_reset_n === 1'b0 && dut.syscsr.lock_q === 1'b1 && izeros == 1024
                    && hash_txt == tag_text(0) && image[2] == 32'd0;
        else if (tamper || header)
            ok = ok && led == 8'hEE && seen_mismatch && seen_locked && !seen_released && dut.app_core_reset_n === 1'b0
                    && dut.syscsr.lock_q === 1'b1 && dut.syscsr.zero_done === 1'b1 && zeros == 1024
                    && izeros == 1024 && hash_txt != tag_text(0);
        else
            ok = ok && led == 8'h01 && seen_released && !seen_locked && dut.app_core_reset_n === 1'b1
                    && dut.syscsr.lock_q === 1'b0 && `APP_RAM[0] === 42 && `APP_RAM[2] === 4 && hash_txt == tag_text(0)
                    && isame == 1024;
        $display("SoC_Fw_tb RESULT: %s", ok ? "PASS" : "FAIL");
        $finish;
    end

endmodule
