`timescale 1ns/1ps
// SoC_Link_tb: the Host link on UART1 and the key exchange with the Secure core (M9), real firmware of both cores.
//  - The testbench plays the Host: it waits for "Link ready" on UART1, then sends frames bit by bit on uart1_rx
//    (BAUD_DIV 26: 16 * 27 = 432 clocks per bit) and reads the answers from the UART1 TX writes
//  - Values come from the Python Host model (fw/tools/kx_host.py, kx_vectors.svh): the first exchange after power-up
//    has boot epoch 0 and Ns counter 0, so Ns, Ts, the CMD frame and the SEALED answer are fixed
//  - HELLO  -> SERVER  Ns || Ts equal to the vector (the SoC proves it holds the root key)
//  - FINISH -> READY   with the vector Th (the Host proves it holds the root key)
//  - CMD    -> SEALED  the vector frame (Host nonce counter 0, plaintext 0x5A) opens, GPIO1 shows 0x5A, the answer
//                      is the sealed record { 0x5A, switches 0xA5 } equal to the vector
//  - the same CMD frame again -> ERR 7 (replay)
//  - a second HELLO gives Ns with counter 1, FINISH with the old Th -> ERR 1 (tag), then CMD -> ERR 5 (no session)
//  - an unknown frame type -> ERR 3
//  - a reset with the power on, then HELLO, FINISH, CMD of the first session sent again as recorded: Ns has epoch 1
//    (boot epoch kept in the Secure RAM), the recorded Th gets ERR 1 and the recorded CMD ERR 5 (L18)
// Run from sim/ (sim/run_fw.do with TB = SoC_Link_tb, after make fw). Ends with "SoC_Link_tb RESULT: PASS|FAIL".
module SoC_Link_tb;

    `include "kx_vectors.svh"

    localparam MAXC = 20000000;         // two boots (part C resets the SoC)
    localparam BIT  = 432;              // clocks per UART bit: 16 * (BAUD_DIV 26 + 1)

    reg clk = 0;
    reg rst = 1;
    always #5 clk = ~clk;

    wire [7:0] led0;
    wire [7:0] led1;
    wire       uart0_tx;
    wire       uart1_tx;
    reg        uart1_rx = 1'b1;

    wire spi_sck, spi_cs_n, spi_mosi, spi_miso;

    SoC_Top #(.BOOT_HEX("../fw/build/firmware_imem.hex"), .RAM_HEX("../fw/build/firmware_dmem.hex"), .CORE_CLOCK_GATE(1)) dut (
        .clk(clk), .reset_system(rst), .app_running(),
        .uart0_tx(uart0_tx), .uart0_rx(1'b1), .boot_status(led0), .boot_strap(4'h0),
        .uart1_tx(uart1_tx), .uart1_rx(uart1_rx), .gpio1_o(led1), .gpio1_i(8'hA5),
        .spi_sck(spi_sck), .spi_cs_n(spi_cs_n), .spi_mosi(spi_mosi), .spi_miso(spi_miso)
    );

    SPI_Flash_ROM #(.INIT_FILE("../fw/build/app_firmware.hex")) flash_rom (
        .clk(clk), .sck(spi_sck), .cs_n(spi_cs_n), .mosi(spi_mosi), .miso(spi_miso)
    );

    integer cyc = 0;
    always @(posedge clk) cyc = cyc + 1;

    // Every byte the App writes to its UART1 TX (one per APB write), in order
    reg [7:0] tx_q [0:1023];
    integer   tx_n = 0;
    reg [8*10-1:0] win = 0;
    integer   link_at = -1;
    always @(posedge clk) begin
        if (dut.uart1.PSEL && dut.uart1.PENABLE && dut.uart1.PWRITE && dut.uart1.PADDR == 12'h000) begin
            if (tx_n < 1024)
                tx_q[tx_n] = dut.uart1.PWDATA[7:0];
            tx_n = tx_n + 1;
            win = {win[8*9-1:0], dut.uart1.PWDATA[7:0]};
            if (win == "Link ready" && link_at < 0)
                link_at = tx_n;
        end
    end

    // Every byte the App takes out of its UART1 RX FIFO, in order (to show what arrived when a frame is refused)
    reg [7:0] rx_q [0:1023];
    integer   rx_n = 0;
    always @(posedge clk) begin
        if (dut.uart1.PSEL && dut.uart1.PENABLE && !dut.uart1.PWRITE && dut.uart1.PADDR == 12'h004
            && !dut.uart1.PRDATA[31]) begin
            if (rx_n < 1024)
                rx_q[rx_n] = dut.uart1.PRDATA[7:0];
            rx_n = rx_n + 1;
        end
    end

    integer errors = 0;
    integer checks = 0;
    task check(input cond, input string what);
        begin
            checks = checks + 1;
            if (cond !== 1'b1) begin     // X counts as a failure
                errors = errors + 1;
                $display("FAIL: %0s", what);
            end
        end
    endtask

    task send_byte(input [7:0] b);
        integer k;
        begin
            uart1_rx = 1'b0;
            repeat (BIT) @(posedge clk);
            for (k = 0; k < 8; k = k + 1) begin
                uart1_rx = b[k];
                repeat (BIT) @(posedge clk);
            end
            uart1_rx = 1'b1;
            repeat (BIT) @(posedge clk);
        end
    endtask

    // One Host frame: 0xA5, TYPE, LEN, payload (the first byte of the payload is the top byte of the vector)
    task send_frame(input [7:0] typ, input integer len, input [399:0] payload);
        integer i;
        begin
            send_byte(8'hA5);
            send_byte(typ);
            send_byte(len[7:0]);
            for (i = 0; i < len; i = i + 1)
                send_byte(payload[8*(len-1-i) +: 8]);
        end
    endtask

    // Wait for a whole frame to be written to the TX, starting at tx_q[from]. Returns the payload length in n
    integer rx_from;
    integer n;
    task wait_frame;
        begin
            while (cyc < MAXC && !(tx_n >= rx_from + 3 && tx_n >= rx_from + 3 + tx_q[rx_from + 2]))
                @(posedge clk);
            n = (tx_n >= rx_from + 3) ? tx_q[rx_from + 2] : 0;
        end
    endtask

    function [399:0] payload_of(input integer from, input integer len);
        integer i;
        begin
            payload_of = 0;
            for (i = 0; i < len; i = i + 1)
                payload_of[8*(len-1-i) +: 8] = tx_q[from + 3 + i];
        end
    endfunction

    // Expect a frame of this type and payload
    task expect_frame(input [7:0] typ, input integer len, input [399:0] payload, input string what);
        begin
            wait_frame;
            check(tx_q[rx_from] == 8'hA5 && tx_q[rx_from + 1] == typ && n == len, what);
            if (n == len)
                check(payload_of(rx_from, len) == payload, what);
            if (tx_q[rx_from + 1] != typ || n != len)
                $display("  %0s: got type %02h len %0d first payload byte %02h", what, tx_q[rx_from + 1], n, tx_q[rx_from + 3]);
            rx_from = rx_from + 3 + n;
        end
    endtask

    task err_frame(input [7:0] status, input string what);
        begin
            expect_frame(8'h8F, 1, {392'b0, status}, what);
        end
    endtask

    initial begin
        repeat (3) @(posedge clk);
        #1 rst = 0;
        while (cyc < MAXC && !(link_at >= 0 && tx_n >= link_at + 2))     // "Link ready" and its CR LF
            @(posedge clk);
        check(link_at >= 0, "App said Link ready");
        rx_from = tx_n;
        $display("Link ready after %0d cycles", cyc);

        // A. the whole key exchange and one command, values fixed by the Python model
        send_frame(8'h01, 16, {272'b0, KXV_NH});
        expect_frame(8'h81, 48, {KXV_NS, KXV_TS}, "SERVER");
        send_frame(8'h02, 32, {144'b0, KXV_TH});
        expect_frame(8'h82, 0, 400'b0, "READY");
        send_frame(8'h03, 33, {136'b0, KXV_CMD});
        expect_frame(8'h83, 34, {128'b0, KXV_SEALED}, "SEALED");
        check(led1 === 8'h5A, "GPIO1 LEDs set to 0x5A by the CMD frame");
        $display("exchange and one command done after %0d cycles", cyc);


        // B. refusals: the same frame again, a new exchange with the old Th, a command without a session
        send_frame(8'h03, 33, {136'b0, KXV_CMD});
        err_frame(8'h07, "replayed CMD");
        send_frame(8'h01, 16, {272'b0, KXV_NH});
        wait_frame;
        check(n == 48 && tx_q[rx_from + 1] == 8'h81, "second SERVER");
        check(payload_of(rx_from, 48) != {KXV_NS, KXV_TS}, "second Ns and Ts differ from the first");
        check(tx_q[rx_from + 3 + 8] == 8'h01, "second Ns has counter 1");
        rx_from = rx_from + 3 + n;
        send_frame(8'h02, 32, {144'b0, KXV_TH});
        err_frame(8'h01, "FINISH with the old Th");
        send_frame(8'h03, 33, {136'b0, KXV_CMD});
        err_frame(8'h05, "CMD with no session");
        send_frame(8'h7E, 0, 400'b0);
        err_frame(8'h03, "unknown type");

        // C. a reset with the power on (push button), then the session of part A sent again as recorded (L18).
        // The boot epoch in the Secure RAM went from 0 to 1, so Ns differs and the recorded Th is refused
        rst = 1'b1;
        repeat (5) @(posedge clk);
        #1 rst = 1'b0;
        link_at = -1;
        win = 0;
        while (cyc < MAXC && !(link_at >= 0 && tx_n >= link_at + 2))
            @(posedge clk);
        check(link_at >= 0, "App said Link ready after the reset");
        rx_from = tx_n;
        send_frame(8'h01, 16, {272'b0, KXV_NH});
        wait_frame;
        check(n == 48 && tx_q[rx_from + 1] == 8'h81, "SERVER after the reset");
        check(payload_of(rx_from, 48) != {KXV_NS, KXV_TS}, "Ns and Ts after the reset differ from the recorded ones");
        check(tx_q[rx_from + 3 + 8] == 8'h00 && tx_q[rx_from + 3 + 12] == 8'h01, "Ns after the reset: counter 0, epoch 1");
        rx_from = rx_from + 3 + n;
        send_frame(8'h02, 32, {144'b0, KXV_TH});
        err_frame(8'h01, "recorded FINISH after the reset");
        send_frame(8'h03, 33, {136'b0, KXV_CMD});
        err_frame(8'h05, "recorded CMD after the reset");
        check(led1 !== 8'h5A, "the recorded CMD did not set the LEDs after the reset");

        if (errors != 0) begin
            $display("App took %0d bytes from the RX FIFO:", rx_n);
            for (n = 0; n < rx_n && n < 160; n = n + 1)
                $write("%02h ", rx_q[n]);
            $display("");
        end
        $display("SoC_Link_tb: %0d checks, %0d errors, %0d cycles", checks, errors, cyc);
        if (cyc >= MAXC) begin
            errors = errors + 1;
            $display("FAIL: timeout");
        end
        $display("SoC_Link_tb RESULT: %s", errors == 0 ? "PASS" : "FAIL");
        $finish;
    end
endmodule
