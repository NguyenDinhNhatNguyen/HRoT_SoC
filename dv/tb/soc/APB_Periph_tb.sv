`timescale 1ns/1ps

// Self-checking testbench for the APB peripherals: SYSCSR (incl. BUS_ERR), GPIO, UART (TX looped back to RX),
// TIMER, WDT, PLIC-lite and Mailbox. Ends with "APB_Periph_tb RESULT: PASS|FAIL", which sim/regress.sh looks for.
module APB_Periph_tb;
    reg clk = 0, por = 1;
    always #5 clk = ~clk;

    reg  [11:0] PADDR;
    reg         PENABLE = 0, PWRITE = 0;
    reg  [31:0] PWDATA;
    reg  [3:0]  PSTRB;
    reg  [2:0]  sel = 0;                  // 1 = SYSCSR, 2 = GPIO, 3 = UART, 4 = TIMER, 5 = WDT, 6 = PLIC, 7 = Mailbox (Secure side)
    wire [31:0] rd_sys, rd_gpio, rd_uart, rd_tim, rd_wdt, rd_plic, rd_mbox, rd_mbox_a;
    wire        sys_rst, app_rst, uart_tx, gpio_irq, uart_irq, timer_irq, wdt_rst, wdt_warn;
    wire        plic_irq, mbox_irq_s, mbox_irq_a;
    reg  [7:0]  plic_src = 0;
    reg  [11:0] a_PADDR = 0;              // the Mailbox's second APB port (the App side)
    reg         a_PSEL = 0, a_PENABLE = 0, a_PWRITE = 0;
    reg  [31:0] a_PWDATA = 0;
    reg  [3:0]  a_PSTRB = 4'hF;
    wire [7:0]  gpio_o;
    reg  [7:0]  gpio_i = 0;
    reg         rx_force = 0, rx_val = 1;
    wire        uart_rx = rx_force ? rx_val : uart_tx;   // loopback, or the tb drives RX itself
    wire        zero_en;                              // Boot Guard zeroization of the App RAM
    wire [9:0]  zero_addr;
    integer     zero_cycles = 0;
    reg  [9:0]  zero_last = 0;
    always @(posedge clk) begin
        if (zero_en) begin
            zero_cycles = zero_cycles + 1;
            zero_last   = zero_addr;
        end
    end
    reg         be_pulse = 0, be_write = 0;               // fake Master bus error into SYSCSR
    reg  [1:0]  be_resp = 0;
    reg  [31:0] be_addr = 0;
    wire [7:0]  boot_st;

    SYSCSR #(.RST_HOLD(3), .ZERO_WORDS(16)) u_sys (
        .clk(clk), .por_rst(por), .wdt_rst_req(wdt_rst), .sys_rst(sys_rst), .app_rst(app_rst), .boot_strap(4'hA),
        .boot_status(boot_st),
        .app_zero_en(zero_en), .app_zero_addr(zero_addr),
        .bus_err(be_pulse), .bus_err_write(be_write), .bus_err_resp(be_resp), .bus_err_addr(be_addr),
        .PADDR(PADDR), .PSEL(sel == 1), .PENABLE(PENABLE), .PWRITE(PWRITE), .PWDATA(PWDATA), .PSTRB(PSTRB),
        .PRDATA(rd_sys), .PREADY(), .PSLVERR());
    GPIO u_gpio (
        .clk(clk), .reset(sys_rst), .gpio_o(gpio_o), .gpio_i(gpio_i), .irq(gpio_irq),
        .PADDR(PADDR), .PSEL(sel == 2), .PENABLE(PENABLE), .PWRITE(PWRITE), .PWDATA(PWDATA), .PSTRB(PSTRB),
        .PRDATA(rd_gpio), .PREADY(), .PSLVERR());
    UART u_uart (
        .clk(clk), .reset(sys_rst), .uart_tx(uart_tx), .uart_rx(uart_rx), .irq(uart_irq),
        .PADDR(PADDR), .PSEL(sel == 3), .PENABLE(PENABLE), .PWRITE(PWRITE), .PWDATA(PWDATA), .PSTRB(PSTRB),
        .PRDATA(rd_uart), .PREADY(), .PSLVERR());
    TIMER u_tim (
        .clk(clk), .reset(sys_rst), .irq(timer_irq),
        .PADDR(PADDR), .PSEL(sel == 4), .PENABLE(PENABLE), .PWRITE(PWRITE), .PWDATA(PWDATA), .PSTRB(PSTRB),
        .PRDATA(rd_tim), .PREADY(), .PSLVERR());
    WDT #(.LOAD_RST(32'd1000)) u_wdt (
        .clk(clk), .reset(sys_rst), .rst_req(wdt_rst), .warn(wdt_warn),
        .PADDR(PADDR), .PSEL(sel == 5), .PENABLE(PENABLE), .PWRITE(PWRITE), .PWDATA(PWDATA), .PSTRB(PSTRB),
        .PRDATA(rd_wdt), .PREADY(), .PSLVERR());
    PLIC u_plic (
        .clk(clk), .reset(sys_rst), .src(plic_src), .irq(plic_irq),
        .PADDR(PADDR), .PSEL(sel == 6), .PENABLE(PENABLE), .PWRITE(PWRITE), .PWDATA(PWDATA), .PSTRB(PSTRB),
        .PRDATA(rd_plic), .PREADY(), .PSLVERR());
    Mailbox u_mbox (
        .clk(clk), .reset(sys_rst), .irq_s(mbox_irq_s), .irq_a(mbox_irq_a),
        .s_PADDR(PADDR), .s_PSEL(sel == 7), .s_PENABLE(PENABLE), .s_PWRITE(PWRITE), .s_PWDATA(PWDATA), .s_PSTRB(PSTRB),
        .s_PRDATA(rd_mbox), .s_PREADY(), .s_PSLVERR(),
        .a_PADDR(a_PADDR), .a_PSEL(a_PSEL), .a_PENABLE(a_PENABLE), .a_PWRITE(a_PWRITE), .a_PWDATA(a_PWDATA), .a_PSTRB(a_PSTRB),
        .a_PRDATA(rd_mbox_a), .a_PREADY(), .a_PSLVERR());

    integer fail = 0, pass = 0;
    reg [31:0] r;

    task apb_wr(input [2:0] s, input [11:0] a, input [31:0] d);
        apb_wrs(s, a, d, 4'hF);
    endtask

    task apb_wrs(input [2:0] s, input [11:0] a, input [31:0] d, input [3:0] strb);
        begin
            @(posedge clk);
            sel     <= s;
            PADDR   <= a;
            PWDATA  <= d;
            PSTRB   <= strb;
            PWRITE  <= 1;
            PENABLE <= 0;
            @(posedge clk);
            PENABLE <= 1;
            @(posedge clk);
            sel     <= 0;
            PENABLE <= 0;
            PWRITE  <= 0;
            #1;
        end
    endtask

    task apb_rd(input [2:0] s, input [11:0] a, output [31:0] d);
        begin
            @(posedge clk);
            sel     <= s;
            PADDR   <= a;
            PWRITE  <= 0;
            PENABLE <= 0;
            PSTRB   <= 0;
            @(posedge clk);
            PENABLE <= 1;
            #1 d = (s == 1) ? rd_sys : (s == 2) ? rd_gpio : (s == 3) ? rd_uart : (s == 4) ? rd_tim :
                   (s == 5) ? rd_wdt : (s == 6) ? rd_plic : rd_mbox;
            @(posedge clk);
            sel     <= 0;
            PENABLE <= 0;
            #1;
        end
    endtask

    task bus_err_pulse(input w, input [1:0] resp, input [31:0] a);
        begin
            @(posedge clk);
            be_pulse <= 1;
            be_write <= w;
            be_resp  <= resp;
            be_addr  <= a;
            @(posedge clk);
            be_pulse <= 0;
            #1;
        end
    endtask

    // The same two accesses on the Mailbox's App-side port
    task apba_wr(input [11:0] a, input [31:0] d);
        apba_wrs(a, d, 4'hF);
    endtask

    task apba_wrs(input [11:0] a, input [31:0] d, input [3:0] strb);
        begin
            @(posedge clk);
            a_PSEL    <= 1;
            a_PADDR   <= a;
            a_PWDATA  <= d;
            a_PSTRB   <= strb;
            a_PWRITE  <= 1;
            a_PENABLE <= 0;
            @(posedge clk);
            a_PENABLE <= 1;
            @(posedge clk);
            a_PSEL    <= 0;
            a_PENABLE <= 0;
            a_PWRITE  <= 0;
            #1;
        end
    endtask

    task apba_rd(input [11:0] a, output [31:0] d);
        begin
            @(posedge clk);
            a_PSEL    <= 1;
            a_PADDR   <= a;
            a_PWRITE  <= 0;
            a_PENABLE <= 0;
            @(posedge clk);
            a_PENABLE <= 1;
            #1 d = rd_mbox_a;
            @(posedge clk);
            a_PSEL    <= 0;
            a_PENABLE <= 0;
            #1;
        end
    endtask

    task chk(input [31:0] got, input [31:0] exp, input [8*48-1:0] name);
        if (got !== exp) begin
            fail = fail + 1;
            $display("[FAIL] %0s: got %h, expected %h", name, got, exp);
        end else begin
            pass = pass + 1;
            $display("[PASS] %0s", name);
        end
    endtask

    integer i, bad;
    reg [31:0] r2;

    initial begin
        repeat (3) @(posedge clk);
        por <= 0;
        wait (!sys_rst);
        @(posedge clk);

        // ---------------- SYSCSR ----------------
        apb_rd(1, 12'h004, r);
        chk(r, 32'h48524F54, "SYSCSR CHIP_ID");
        apb_rd(1, 12'h008, r);
        chk(r, 32'h00020000, "SYSCSR VERSION");
        apb_rd(1, 12'h00C, r);
        chk(r, 32'hA, "SYSCSR BOOT_STRAP latched at reset");
        apb_rd(1, 12'h010, r);
        chk(r, 32'h1, "SYSCSR RST_CAUSE = POR");
        chk(app_rst, 1, "App held in reset after POR");
        apb_wr(1, 12'h000, 32'h1);
        chk(app_rst, 0, "APP_CTRL=1 releases the App");
        chk(boot_st, 8'h00, "BOOT_STATUS is 0 after reset");
        apb_wr(1, 12'h028, 32'h123456AB);
        chk(boot_st, 8'hAB, "BOOT_STATUS drives the low byte out");
        apb_rd(1, 12'h028, r);
        chk(r, 32'hAB, "BOOT_STATUS reads back");
        apb_wr(1, 12'h014, 32'h12345678);
        chk(sys_rst, 0, "SW_RESET with a wrong key is ignored");
        apb_wr(1, 12'h014, 32'h5A5A0001);
        chk(sys_rst, 1, "SW_RESET with the right key resets");
        wait (!sys_rst);
        @(posedge clk);
        chk(app_rst, 1, "App held in reset again after SW reset");
        chk(boot_st, 8'h00, "BOOT_STATUS cleared by the SW reset");
        apb_rd(1, 12'h010, r);
        chk(r, 32'h5, "RST_CAUSE = POR|SW, survives SW reset");
        apb_wr(1, 12'h010, 32'h5);
        apb_rd(1, 12'h010, r);
        chk(r, 32'h0, "RST_CAUSE W1C");

        // ---------------- SYSCSR bus error capture ----------------
        apb_rd(1, 12'h018, r);
        chk(r, 32'h0, "BUS_ERR clear after reset");
        bus_err_pulse(1, 2'b10, 32'h60000004);
        apb_rd(1, 12'h018, r);
        chk(r, 32'hB, "BUS_ERR records a write SLVERR");
        apb_rd(1, 12'h01C, r);
        chk(r, 32'h60000004, "BUS_ERR_ADDR holds its address");
        bus_err_pulse(0, 2'b11, 32'h70000000);
        apb_rd(1, 12'h018, r);
        chk(r, 32'h1B, "BUS_ERR keeps the first, flags overflow");
        apb_rd(1, 12'h01C, r);
        chk(r, 32'h60000004, "BUS_ERR_ADDR keeps the first address");
        apb_wr(1, 12'h018, 32'h1);
        apb_rd(1, 12'h018, r);
        chk(r, 32'h0, "BUS_ERR W1C clears it");
        bus_err_pulse(0, 2'b11, 32'h70000000);
        apb_rd(1, 12'h018, r);
        chk(r, 32'hD, "BUS_ERR records a read DECERR");

        // ---------------- SYSCSR Boot Guard ----------------
        apb_rd(1, 12'h020, r);
        chk(r, 32'h0, "GUARD open after reset");
        apb_wr(1, 12'h000, 32'h1);
        chk(app_rst, 0, "App released before the lock");
        apb_wr(1, 12'h020, 32'h1);
        chk(app_rst, 1, "LOCK holds the App in reset even with APP_RUN = 1");
        repeat (40) @(posedge clk);
        chk(zero_cycles, 16, "Zeroization visits every App RAM word once");
        chk(zero_last, 15, "Zeroization ends at the last word");
        apb_rd(1, 12'h020, r);
        chk(r, 32'h5, "GUARD reports LOCK and ZERO_DONE");
        apb_wr(1, 12'h000, 32'h1);
        chk(app_rst, 1, "APP_CTRL cannot release a locked App");
        apb_wr(1, 12'h014, 32'h5A5A0001);
        wait (!sys_rst);
        @(posedge clk);
        apb_rd(1, 12'h020, r);
        chk(r, 32'h5, "LOCK survives a software reset");
        por <= 1;
        repeat (3) @(posedge clk);
        por <= 0;
        wait (!sys_rst);
        @(posedge clk);
        apb_rd(1, 12'h020, r);
        chk(r, 32'h0, "Only POR clears the LOCK");
        chk(app_rst, 1, "App held in reset again after POR");

        // ---------------- GPIO ----------------
        apb_wr(2, 12'h000, 32'hA5);
        chk(gpio_o, 8'hA5, "GPIO DATA_OUT drives the pins");
        gpio_i = 8'h3C;
        repeat (4) @(posedge clk);
        apb_rd(2, 12'h004, r);
        chk(r, 32'h3C, "GPIO DATA_IN through the synchronizer");
        apb_rd(2, 12'h00C, r);
        chk(r, 32'h3C, "GPIO IRQ_STAT catches rising edges");
        chk(gpio_irq, 0, "GPIO irq stays low with IRQ_EN = 0");
        apb_wr(2, 12'h008, 32'h04);
        chk(gpio_irq, 1, "GPIO irq fires once pin 2 is enabled");
        apb_wr(2, 12'h00C, 32'h04);
        chk(gpio_irq, 0, "GPIO W1C clears the interrupt");
        apb_rd(2, 12'h00C, r);
        chk(r, 32'h38, "GPIO W1C clears only the written bits");

        // ---------------- UART (loopback) ----------------
        apb_wr(3, 12'h00C, 32'h1);      // 2 clk / tick -> 32 clk / bit
        apb_rd(3, 12'h008, r);
        chk(r[1], 1, "UART TX_IDLE after reset");
        apb_rd(3, 12'h004, r);
        chk(r[31], 1, "UART RXDATA bit31 flags empty");
        apb_wr(3, 12'h010, 32'h1);      // interrupt on RX_VALID
        apb_wr(3, 12'h000, 32'h55);
        apb_wr(3, 12'h000, 32'hA3);
        apb_wr(3, 12'h000, 32'h0F);
        wait (u_uart.tx_idle);
        repeat (200) @(posedge clk);
        chk(uart_irq, 1, "UART irq RX_VALID");
        apb_rd(3, 12'h004, r);
        chk(r, 32'h55, "UART loopback byte 1");
        apb_rd(3, 12'h004, r);
        chk(r, 32'hA3, "UART loopback byte 2");
        apb_rd(3, 12'h004, r);
        chk(r, 32'h0F, "UART loopback byte 3");
        apb_rd(3, 12'h008, r);
        chk(r[2], 0, "UART RX drained");
        // overrun: 9 bytes into an 8-entry RX FIFO
        for (i = 0; i < 9; i = i + 1)
            apb_wr(3, 12'h000, i);
        wait (u_uart.tx_idle);
        repeat (200) @(posedge clk);
        apb_rd(3, 12'h008, r);
        chk(r[3], 1, "UART RX_OVERRUN when the FIFO is full");
        apb_wr(3, 12'h008, 32'h8);
        apb_rd(3, 12'h008, r);
        chk(r[3], 0, "UART W1C clears OVERRUN");
        for (i = 0; i < 8; i = i + 1)
            apb_rd(3, 12'h004, r);
        // frame error: the tb holds RX low through the stop bit
        rx_force = 1;
        rx_val = 0;
        repeat (32 * 12) @(posedge clk);
        rx_val = 1;
        repeat (64) @(posedge clk);
        apb_rd(3, 12'h008, r);
        chk(r[4], 1, "UART FRAME_ERR on a zero stop bit");

        // ---------------- TIMER ----------------
        apb_rd(4, 12'h00C, r);
        chk(r, 32'hFFFFFFFF, "TIMER MTIMECMP_HI resets to all ones");
        chk(timer_irq, 0, "TIMER no interrupt after reset");
        apb_rd(4, 12'h000, r);
        apb_rd(4, 12'h000, r2);
        chk(r2 > r, 1, "TIMER mtime is counting");
        apb_wr(4, 12'h000, 32'h0);              // mtime ~ 0 (HI is still 0 this soon after reset)
        apb_wr(4, 12'h00C, 32'h0);
        apb_wr(4, 12'h008, 32'd200);
        chk(timer_irq, 0, "TIMER quiet while mtime < mtimecmp");
        repeat (250) @(posedge clk);
        chk(timer_irq, 1, "TIMER fires once mtime >= mtimecmp");
        apb_wr(4, 12'h008, 32'hFFFFFFFF);
        repeat (2) @(posedge clk);
        #1;
        chk(timer_irq, 0, "TIMER raising mtimecmp clears the irq");

        // ---------------- WDT ----------------
        apb_rd(5, 12'h004, r);
        chk(r, 32'd1000, "WDT LOAD reset");
        apb_rd(5, 12'h000, r);
        chk(r, 32'h0, "WDT disabled after reset");
        apb_wr(5, 12'h004, 32'd200);
        apb_wr(5, 12'h000, 32'h1);
        apb_wr(5, 12'h004, 32'd5);
        apb_rd(5, 12'h004, r);
        chk(r, 32'd200, "WDT LOAD locked while enabled");
        apb_wr(5, 12'h000, 32'h0);
        apb_rd(5, 12'h000, r);
        chk(r, 32'h1, "WDT cannot be disabled by software");
        repeat (20) @(posedge clk);
        apb_wr(5, 12'h00C, 32'h5A5A0002);
        apb_rd(5, 12'h008, r);
        chk(r > 32'd190, 1, "WDT KICK with the key reloads COUNT");
        apb_wr(5, 12'h00C, 32'h12345678);
        apb_rd(5, 12'h008, r2);
        chk(r2 < r, 1, "WDT KICK with a wrong key is ignored");
        // P-38: warning once COUNT <= LOAD / 2 (100 of 200), cleared by a KICK
        apb_wr(5, 12'h00C, 32'h5A5A0002);
        apb_rd(5, 12'h000, r);
        chk(r[1], 0, "WDT no warning right after a KICK");
        chk(wdt_warn, 0, "WDT warn output low after a KICK");
        repeat (110) @(posedge clk);
        apb_rd(5, 12'h000, r);
        chk(r[1], 1, "WDT warning once COUNT <= LOAD / 2");
        chk(wdt_warn, 1, "WDT warn output high");
        apb_wr(5, 12'h00C, 32'h5A5A0002);
        apb_rd(5, 12'h000, r);
        chk(r[1], 0, "WDT KICK clears the warning");
        repeat (250) @(posedge clk);
        wait (!sys_rst);
        @(posedge clk);
        apb_rd(1, 12'h010, r);
        chk(r[1], 1, "WDT timeout resets, sets RST_CAUSE.WDT");
        apb_rd(5, 12'h000, r);
        chk(r, 32'h0, "WDT disabled again after its reset");

        // ---------------- PLIC-lite ----------------
        apb_rd(6, 12'h004, r);
        chk(r, 32'h0, "PLIC ENABLE resets to 0");
        plic_src = 8'h04;
        apb_rd(6, 12'h000, r);
        chk(r, 32'h04, "PLIC PENDING follows the sources");
        chk(plic_irq, 0, "PLIC quiet while the source is disabled");
        apb_rd(6, 12'h008, r);
        chk(r, 32'h0, "PLIC CLAIM is 0 with nothing enabled");
        apb_wr(6, 12'h004, 32'h04);
        chk(plic_irq, 1, "PLIC irq once the source is enabled");
        apb_rd(6, 12'h008, r);
        chk(r, 32'h3, "PLIC CLAIM = source index + 1");
        plic_src = 8'h05;
        apb_wr(6, 12'h004, 32'h05);
        apb_rd(6, 12'h008, r);
        chk(r, 32'h1, "PLIC lowest index wins");
        apb_wr(6, 12'h004, 32'h04);
        apb_rd(6, 12'h008, r);
        chk(r, 32'h3, "PLIC masks a disabled source");
        plic_src = 8'h00;
        #1;
        chk(plic_irq, 0, "PLIC irq drops with the source");

        // ---------------- Mailbox ----------------
        apb_rd(7, 12'h008, r);
        chk(r, 32'h0, "Mailbox Secure STATUS empty after reset");
        apb_wr(7, 12'h000, 32'hCAFE0001);
        apb_rd(7, 12'h008, r);
        chk(r, 32'h2, "Mailbox Secure sees OUT_FULL");
        apba_rd(12'h008, r);
        chk(r, 32'h1, "Mailbox App sees IN_FULL");
        apb_wr(7, 12'h000, 32'h11111111);
        apba_rd(12'h004, r);
        chk(r, 32'hCAFE0001, "Mailbox ignores a send while OUT_FULL");
        apb_rd(7, 12'h008, r);
        chk(r, 32'h0, "Mailbox read by the App frees the Secure OUT");
        apba_rd(12'h008, r);
        chk(r, 32'h0, "Mailbox App IN_FULL cleared by the read");
        apba_wr(12'h000, 32'hBEEF0002);
        apba_rd(12'h008, r);
        chk(r, 32'h2, "Mailbox App sees OUT_FULL");
        apb_wr(7, 12'h00C, 32'h1);
        chk(mbox_irq_s, 1, "Mailbox Secure irq while a word waits");
        apb_rd(7, 12'h004, r);
        chk(r, 32'hBEEF0002, "Mailbox Secure reads the App word");
        chk(mbox_irq_s, 0, "Mailbox Secure irq clears after the read");
        apba_wr(12'h00C, 32'h1);
        apb_wr(7, 12'h000, 32'h12345678);
        chk(mbox_irq_a, 1, "Mailbox App irq while a word waits");
        apba_rd(12'h004, r);                       // pop it, switch the interrupts off again
        apba_wr(12'h00C, 32'h0);
        apb_wr(7, 12'h00C, 32'h0);

        // ---------------- Mailbox buffers (N-47) ----------------
        // Secure to App: 32 words at 0x80 + 4i, then BLEN (0x10) rings the bell. The App reads them at 0x100 + 4i
        apb_rd(7, 12'h080, r);
        chk(r, 32'h0, "Mailbox TX buffer reads 0");
        for (i = 0; i < 32; i = i + 1)
            apb_wr(7, 12'h080 + 4 * i, 32'hA5000000 + i * 32'h101);
        apb_wr(7, 12'h010, 32'd0);
        apb_wr(7, 12'h010, 32'd33);
        apb_rd(7, 12'h008, r);
        chk(r, 32'h0, "Mailbox burst of 0 or 33 words is refused");
        apb_wrs(7, 12'h08C, 32'h00000000, 4'b1001);   // byte strobes on the Secure side: clear bytes 0 and 3
        apb_rd(7, 12'h08C, r);
        chk(r, 32'h0, "Mailbox Secure TX buffer reads 0 too");
        apb_wr(7, 12'h010, 32'd32);
        apb_rd(7, 12'h008, r);
        chk(r, 32'h8, "Mailbox Secure sees BOUT_FULL");
        apba_rd(12'h008, r);
        chk(r, 32'h4, "Mailbox App sees BIN_FULL");
        apba_rd(12'h010, r);
        chk(r, 32'd32, "Mailbox App reads the burst length");
        apb_rd(7, 12'h010, r);
        chk(r, 32'd0, "Mailbox Secure has no burst waiting");
        bad = 0;
        for (i = 0; i < 32; i = i + 1) begin
            apba_rd(12'h100 + 4 * i, r);
            if (r !== ((i == 3) ? 32'h00000300 : 32'hA5000000 + i * 32'h101)) bad = bad + 1;
        end
        chk(bad, 0, "Mailbox App reads all 32 buffer words");
        apb_wr(7, 12'h080, 32'hDEADBEEF);          // buffer and bell are shut while the burst waits
        apb_wr(7, 12'h010, 32'd5);
        apba_rd(12'h100, r);
        chk(r, 32'hA5000000, "Mailbox buffer ignores a write while BOUT_FULL");
        apba_rd(12'h010, r);
        chk(r, 32'd32, "Mailbox ignores a second burst while BOUT_FULL");
        apba_wr(12'h100, 32'h0BADF00D);            // the App cannot write the receive window
        apba_rd(12'h100, r);
        chk(r, 32'hA5000000, "Mailbox receive window is read only");
        apba_wr(12'h00C, 32'h2);                   // IRQ_EN bit1: burst interrupt
        chk(mbox_irq_a, 1, "Mailbox App irq while a burst waits");
        apba_wr(12'h014, 32'h0);                   // BACK
        chk(mbox_irq_a, 0, "Mailbox App irq clears after BACK");
        apb_rd(7, 12'h008, r);
        chk(r, 32'h0, "Mailbox BACK frees the Secure burst");
        apba_rd(12'h010, r);
        chk(r, 32'd0, "Mailbox App has no burst after BACK");

        // The single word path works alongside a burst
        apb_wr(7, 12'h080, 32'h11111111);
        apb_wr(7, 12'h010, 32'd1);
        apb_wr(7, 12'h000, 32'h22222222);
        apb_rd(7, 12'h008, r);
        chk(r, 32'hA, "Mailbox word and burst out together");
        apba_rd(12'h004, r);
        chk(r, 32'h22222222, "Mailbox word beside a burst");
        apba_rd(12'h008, r);
        chk(r, 32'h4, "Mailbox burst stays after the word is read");
        apba_wr(12'h014, 32'h0);

        // App to Secure, 7 words, byte strobes, and a read of the own TX buffer gives 0
        apba_wr(12'h080, 32'hFFFFFFFF);
        apba_wrs(12'h080, 32'h00AB0000, 4'b0100);
        apba_rd(12'h080, r);
        chk(r, 32'h0, "Mailbox own TX buffer reads 0");
        for (i = 1; i < 7; i = i + 1)
            apba_wr(12'h080 + 4 * i, 32'h5A5A0000 + i);
        apba_wr(12'h010, 32'd7);
        apba_rd(12'h008, r);
        chk(r, 32'h8, "Mailbox App sees BOUT_FULL");
        apb_wr(7, 12'h00C, 32'h2);
        chk(mbox_irq_s, 1, "Mailbox Secure irq while a burst waits");
        apb_rd(7, 12'h010, r);
        chk(r, 32'd7, "Mailbox Secure reads the burst length");
        apb_rd(7, 12'h100, r);
        chk(r, 32'hFFABFFFF, "Mailbox byte strobes merge into the buffer");
        apb_rd(7, 12'h118, r);
        chk(r, 32'h5A5A0006, "Mailbox Secure reads the last word of 7");
        apb_wr(7, 12'h014, 32'h0);
        apba_rd(12'h008, r);
        chk(r, 32'h0, "Mailbox Secure BACK frees the App burst");
        chk(mbox_irq_s, 0, "Mailbox Secure burst irq clears after BACK");

        $display("APB_Periph_tb RESULT: %s (%0d of %0d checks passed)", fail ? "FAIL" : "PASS", pass, pass + fail);
        $finish;
    end
endmodule
