`timescale 1ns/1ps
// SoC_Irq_tb: interrupts of both cores on the whole SoC (P-14), with the interrupt lines wired in SoC_Top (I-01).
//  - Boot ROM = dv/tests/asm/soc_irq_master.hex, no RAM preload. The App program (soc_irq_app.hex) is loaded
//    straight into the IMEM: this test is about interrupts, its Master program does not copy the image
//  - Master: UART0 receive -> PLIC-lite -> irq_ext, then the Mailbox from the App (the Secure world has no timer)
//  - App   : TIMER1 -> irq_timer, Mailbox from the Secure world -> irq_ext
//  - The testbench sends one byte to UART0 when the Master shows 0xA1
//  - Each program shows its result on its LEDs (BOOT_STATUS, GPIO1): 0x01 = PASS, 0x80 | step = FAIL
// Run from sim/ (sim/run_fw.do with TB = SoC_Irq_tb). Ends with "SoC_Irq_tb RESULT: PASS|FAIL".
module SoC_Irq_tb;

    localparam MAXC = 200000;

    reg clk = 0;
    reg rst = 1;
    always #5 clk = ~clk;

    wire [7:0] led0;
    wire [7:0] led1;
    reg        uart0_rx = 1'b1;
    wire       uart0_tx;
    wire       uart1_tx;

    wire spi_sck, spi_cs_n, spi_mosi, spi_miso;

    SoC_Top #(.BOOT_HEX("../dv/tests/asm/soc_irq_master.hex"), .RAM_HEX("")) dut (
        .clk(clk), .reset_system(rst), .app_running(),
        .uart0_tx(uart0_tx), .uart0_rx(uart0_rx), .boot_status(led0), .boot_strap(4'h0),
        .uart1_tx(uart1_tx), .uart1_rx(1'b1), .gpio1_o(led1), .gpio1_i(8'h00),
        .spi_sck(spi_sck), .spi_cs_n(spi_cs_n), .spi_mosi(spi_mosi), .spi_miso(spi_miso)
    );

    // The flash outside the SoC on the SPI pins. This test never reads it: the Master test does not run
    // Secure Boot, and the App program is loaded into the IMEM directly below
    SPI_Flash_ROM #(.INIT_FILE("../dv/tests/asm/soc_irq_app.hex")) flash_rom (
        .clk(clk), .sck(spi_sck), .cs_n(spi_cs_n), .mosi(spi_mosi), .miso(spi_miso)
    );

    initial $readmemh("../dv/tests/asm/soc_irq_app.hex", dut.imem.ram);

    // One byte on UART0 RX (BAUD_DIV = 0: 16 clocks per bit) once the Master waits for it
    integer j;
    reg [9:0] frame = {1'b1, 8'h5A, 1'b0};
    initial begin
        wait (led0 === 8'hA1);
        for (j = 0; j < 10; j = j + 1) begin
            uart0_rx = frame[j];
            repeat (16) @(posedge clk);
        end
    end

    // Count interrupts taken by each core (trap entry with mcause bit 31). take_irq leaves out every
    // exception (ECALL, EBREAK, illegal instruction, access fault)
    integer m_irq = 0;
    integer a_irq = 0;
    always @(posedge clk) begin
        if (dut.master_core.u_CSR_Unit.take_irq)
            m_irq = m_irq + 1;
        if (dut.app_core.u_CSR_Unit.take_irq)
            a_irq = a_irq + 1;
    end

    integer cyc = 0;
    reg     ok;
    initial begin
        repeat (3) @(posedge clk);
        #1 rst = 0;
        // Done when each LED shows PASS (0x01) or a FAIL code (0x8n). 0xA1 only asks for the UART byte
        while (!((led0 === 8'h01 || led0[7:4] === 4'h8) && (led1 === 8'h01 || led1[7:4] === 4'h8)) && cyc < MAXC) begin
            @(posedge clk);
            cyc = cyc + 1;
        end
        repeat (20) @(posedge clk);
        $display("Master LED=%h  App LED=%h  after %0d cycles", led0, led1, cyc);
        $display("interrupts taken: Master %0d (expected 2), App %0d (expected 2)", m_irq, a_irq);
        $display("Master mcause=%h mepc=%h  App mcause=%h mepc=%h",
                 dut.master_core.u_CSR_Unit.mcause, {dut.master_core.u_CSR_Unit.mepc_q, 2'b00},
                 dut.app_core.u_CSR_Unit.mcause, {dut.app_core.u_CSR_Unit.mepc_q, 2'b00});
        ok = (cyc < MAXC) && led0 === 8'h01 && led1 === 8'h01 && m_irq == 2 && a_irq == 2;
        $display("SoC_Irq_tb RESULT: %s", ok ? "PASS" : "FAIL");
        $finish;
    end

endmodule
