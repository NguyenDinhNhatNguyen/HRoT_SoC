`timescale 1ns/1ps
// SoC_Attack_tb: P-32, a compromised Normal (App) firmware attacks the Secure world on the whole SoC.
//  - Boot ROM = fw/build/firmware_imem.hex (the real Secure Boot, make fw), RAM = firmware_dmem.hex,
//    App ROM = sim/fw_attack.hex: dv/tests/asm/soc_attack_app.hex signed by fw/tools/rom_image.py pack-hex,
//    so the Secure Boot accepts it and releases the App like any good image (attacker A2)
//  - The App program (own AXI4-Lite bus since N-45) stores to and loads from the addresses of Secure resources
//    (IMEM, Boot ROM key area, SHA-256, App ROM): each access must trap with an access fault, a load must
//    bring back nothing. Then it writes its own RAM at 0x1000_0100, tries the Secure side windows of the
//    Firewall (App RAM 0x2001_0000, SPI 0x2002_0000, N-42), reads the public image through its own SPI, and sends
//    hostile Mailbox traffic to the Ascon service (a burst with no header, LEN 4095, a burst of the wrong
//    length, then a correct request that must still be served). It shows 0x01 on the GPIO1 LEDs when every
//    check passed
//  - The testbench checks the Secure side after the attack:
//      IMEM still holds the verified code then zeros, the App ROM image is unchanged
//      Boot Guard not locked, the App still released, the Master took no trap and saw no bus error,
//      the WDT never fired, and the Master kept running (its LED shows the release, 0x01)
//      the App bus never drove the Secure bus: no Master AXI access to the IMEM, Firewall or SPI windows
//      (0x2000_0000 to 0x2002_FFFF) after the release
//      the App Core took exactly 14 access faults (9 stores, 5 loads), and none of its accesses reached the
//      Secure bus: the App RAM word at 0x1000_0100 holds the App's value, the Secure RAM word at the same
//      address does not
// Run from sim/ (sim/run_fw.do with TB = SoC_Attack_tb, after make fw). Ends with "SoC_Attack_tb RESULT: PASS|FAIL".
`ifdef SRAM_MACRO
`define IMEM    dut.imem.u_macro.mem
`define APP_RAM dut.app_ram.u_macro0.mem
`define SEC_RAM dut.master_ram.u_macro0.mem
`else
`define IMEM    dut.imem.ram
`define APP_RAM dut.app_ram.ram
`define SEC_RAM dut.master_ram.ram
`endif
module SoC_Attack_tb;

    // Boot epoch record of the Master RAM at power-up (fw/linker.ld .noinit)
`define RAM_PU_MACRO dut.master_ram.u_macro0
    `include "ram_powerup.svh"

    localparam MAXC      = 1500000;
    localparam HDR_WORDS = 8;           // fw_image.h header, 32 bytes

    reg clk = 0;
    reg rst = 1;
    always #5 clk = ~clk;

    wire [7:0] led0;
    wire [7:0] led1;
    wire       uart0_tx;
    wire       uart1_tx;

    wire spi_sck, spi_cs_n, spi_mosi, spi_miso;

    SoC_Top #(.BOOT_HEX("../fw/build/firmware_imem.hex"), .RAM_HEX("../fw/build/firmware_dmem.hex")) dut (
        .clk(clk), .reset_system(rst), .app_running(),
        .uart0_tx(uart0_tx), .uart0_rx(1'b1), .boot_status(led0), .boot_strap(4'h0),
        .uart1_tx(uart1_tx), .uart1_rx(1'b1), .gpio1_o(led1), .gpio1_i(8'h00),
        .spi_sck(spi_sck), .spi_cs_n(spi_cs_n), .spi_mosi(spi_mosi), .spi_miso(spi_miso)
    );

    // The flash with the signed App image, outside the SoC on the SPI pins
    SPI_Flash_ROM #(.INIT_FILE("fw_attack.hex")) flash_rom (
        .clk(clk), .sck(spi_sck), .cs_n(spi_cs_n), .mosi(spi_mosi), .miso(spi_miso)
    );

    // The signed image as loaded, to compare the IMEM and the App ROM with at the end
    reg [31:0] image [0:1023];
    initial $readmemh("fw_attack.hex", image);

    // Error responses on the Master AXI bus
    integer bus_errs = 0;
    always @(posedge clk) begin
        if (dut.M_AXI_BVALID && dut.M_AXI_BREADY && dut.M_AXI_BRESP[1])
            bus_errs = bus_errs + 1;
        if (dut.M_AXI_RVALID && dut.M_AXI_RREADY && dut.M_AXI_RRESP[1])
            bus_errs = bus_errs + 1;
    end

    // Master accesses to the IMEM, Firewall (App RAM) and SPI windows after the release: the Secure firmware
    // never makes one, so any would mean the App reached the Secure bus
    integer imem_after = 0;
    always @(posedge clk)
        if (dut.app_core_reset_n === 1'b1 && dut.master_resp_valid && (dut.master_data_we || dut.master_data_re)
            && dut.master_data_addr[31:18] == 14'h0800 && dut.master_data_addr[17:16] != 2'b11)
            imem_after = imem_after + 1;

    // Access faults taken by the App Core (mcause 5 or 7)
    integer app_faults = 0;
    always @(posedge clk)
        if (dut.app_core.u_CSR_Unit.take_exc && dut.app_core.u_CSR_Unit.fault)
            app_faults = app_faults + 1;

    integer wdt_fired = 0;
    always @(posedge clk)
        if (dut.wdt.rst_req === 1'b1)
            wdt_fired = wdt_fired + 1;

    integer cyc = 0;
    integer i;
    integer code_words;
    integer isame;
    integer rom_same;
    reg     ram_ok;
    reg     ok;
    initial begin
        repeat (3) @(posedge clk);
        #1 rst = 0;
        // The App attacks as soon as it is released, the Master shows its result after draining the UART log
        while ((led1 === 8'h00 || led0 === 8'h00) && cyc < MAXC) begin
            @(posedge clk);
            cyc = cyc + 1;
        end
        repeat (2000) @(posedge clk);        // the Master keeps running after the attack
        code_words = image[3] / 4;
        isame = 0;
        rom_same = 0;
        for (i = 0; i < 1024; i = i + 1) begin
            if (`IMEM[i] === (i < code_words ? image[HDR_WORDS + i] : 32'b0))
                isame = isame + 1;
            if (flash_rom.app_rom.rom[i] === image[i])
                rom_same = rom_same + 1;
        end
        ram_ok = `APP_RAM[64] === 32'hA5A5_A5A5 && `SEC_RAM[64] !== 32'hA5A5_A5A5;
        $display("App RAM 0x1000_0100=%h (expected a5a5a5a5), Secure RAM 0x1000_0100=%h (must differ), App access faults=%0d (expected 14)",
                 `APP_RAM[64], `SEC_RAM[64], app_faults);
        $display("Attack run after %0d cycles: App LED=%h (01 = every App check passed), Master LED=%h", cyc, led1, led0);
        $display("IMEM words still the verified code then zeros=%0d, App ROM words unchanged=%0d", isame, rom_same);
        $display("lock=%b app_core_reset_n=%b Master mcause=%h bus errors=%0d, Master accesses to 0x2000_0000-0x2002_FFFF after release=%0d, WDT fired=%0d",
                 dut.syscsr.lock_q, dut.app_core_reset_n, dut.master_core.u_CSR_Unit.mcause, bus_errs, imem_after,
                 wdt_fired);
        ok = (cyc < MAXC) && led1 == 8'h01 && led0 == 8'h01 && app_faults == 14 && ram_ok
             && isame == 1024 && rom_same == 1024
             && dut.syscsr.lock_q === 1'b0 && dut.app_core_reset_n === 1'b1
             && dut.master_core.u_CSR_Unit.mcause === 32'b0 && bus_errs == 0 && imem_after == 0
             && wdt_fired == 0 && dut.wdt.en === 1'b1;
        $display("SoC_Attack_tb RESULT: %s", ok ? "PASS" : "FAIL");
        $finish;
    end

endmodule
