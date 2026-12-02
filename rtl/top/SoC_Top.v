`timescale 1ns / 1ps
`default_nettype none   // every net must be declared: a typo is an error, not a silent 1-bit wire

// SoC top: two isolated worlds
//  - Master (Secure): Master Core + its own boot ROM + its own AXI4-Lite bus
//      0x0000_0000 : Boot ROM. The core fetches from it, and port B also serves loads (read-only),
//                    so constants such as the HMAC key can live in ROM. Writes -> SLVERR
//      0x1000_0000 : Master RAM (secure boot stack and data)
//      0x4000_0000 : AXI-to-APB bridge, one 4 KB window per peripheral:
//                    0x4000_0000 SYSCSR (APP_CTRL at offset 0: write 1 to release the App Core)
//                    0x4000_1000 UART0, 0x4000_4000 WDT, 0x4000_5000 PLIC-lite, 0x4000_6000 Mailbox
//                    (Secure side). 0x4000_2000, 0x4000_3000 and 0x4000_7000 and above are unused (SLVERR)
//      0x5000_0000 : SHA-256
//      0x6000_0000 : nothing (the old App ROM window is gone). The flash image is read through SPI only. DECERR
//      0x2000_0000 : IMEM, filled by the Master while the App Core is held. After the release: SLVERR
//      0x2001_0000 : Firewall to the App RAM, same rule as the IMEM
//      0x2002_0000 : SPI controller (flash), same rule. The App Core has it at 0x4000_4000 once it is released
//      elsewhere   : default slave answers DECERR, so the bus never hangs
//    The CPU is the only master of this bus.
//  - App: App Core fetching from the IMEM + its own RAM and APB peripherals. No path onto the Master bus
//      0x1000_0000 App RAM 4 KB, 0x4000_0000 UART1, 0x4000_1000 GPIO1, 0x4000_2000 TIMER1,
//      0x4000_3000 Mailbox (App side). Anything else answers an error and traps the App Core
//  - Bridges between the worlds: IMEM (Master writes while the App is held), Mailbox (one word each way),
//    and Boot Guard in SYSCSR (Master locks the App out and clears its RAM and IMEM)
module SoC_Top #(
    parameter BOOT_HEX = "../fw/build/firmware_imem.hex",   // secure_boot .text (fw/CMakeLists.txt)
    parameter RAM_HEX  = "../fw/build/firmware_dmem.hex",   // .rodata/.data, word 0 = 0x1000_0000
    parameter APP_HEX  = "../fw/build/app_firmware.hex",
    parameter CORE_CLOCK_GATE = 0    // 1 = stop the Secure core clock while it sleeps on WFI (P-38, ASIC_Top). 0 on FPGA
)(
    input  wire       clk,
    input  wire       reset_system,  // power-on / push-button reset
    output wire       app_running,   // high once the Master releases the App (drives an LED on the board)
    // Secure-world peripherals
    output wire       uart0_tx,
    input  wire       uart0_rx,
    output wire [7:0] boot_status,   // SYSCSR.BOOT_STATUS, to the LEDs
    input  wire [3:0] boot_strap,    // boot mode switches (read through SYSCSR)
    // App-world peripherals
    output wire       uart1_tx,
    input  wire       uart1_rx,
    output wire [7:0] gpio1_o,
    input  wire [7:0] gpio1_i
);
    // sys_rst: Secure-world reset from SYSCSR (POR, SW reset or WDT)
    wire sys_rst;

    // ---------------- Master Core ----------------
    wire [31:0] boot_addr, boot_data;
    wire [31:0] master_data_addr, master_data_wdata, master_data_rdata;
    wire        master_data_we, master_data_re;
    wire [3:0]  master_data_wstrb;
    wire        master_resp_valid;
    wire        master_data_err;      // CPU access got SLVERR or DECERR, assigned below

    // Interrupt for the Master Core (I-01, core ports since P-09): PLIC-lite -> irq_ext. No timer
    wire plic_irq;

    // Stall while MEM has a request without a response yet (combinational, no extra cycle)
    wire master_bus_stall = (master_data_we | master_data_re) & ~master_resp_valid;

    // P-38: the Secure core clock stops while it sleeps on WFI. The core already holds its whole pipeline then
    // (like bus_stall), so an instruction waiting in WB writes its register on the first edge after the wake-up.
    // A reset or a wake-up (wfi_sleep low) gives the clock back on the next edge
    wire master_sleep;
    wire master_clk_en = sys_rst | ~master_sleep;
    wire master_clk;
    generate
        if (CORE_CLOCK_GATE) begin : g_master_cg
            Clock_Gate u_cg (.clk(clk), .en(master_clk_en), .gclk(master_clk));
        end else begin : g_master_clk
            assign master_clk = clk;
        end
    endgenerate

    RISCV_Core master_core (
        .clk(master_clk),
        .rst(sys_rst),
        .bus_stall(master_bus_stall),
        .irq_timer(1'b0),
        .irq_ext(plic_irq),
        .data_err(master_data_err),     // P-24: SLVERR or DECERR on a CPU access traps (mcause 5 load, 7 store)
        .instr_addr(boot_addr),
        .instr_rdata(boot_data),
        .instr_stall(1'b0),             // R8: the Boot ROM answers in the same cycle (falling-edge read)
        .data_addr(master_data_addr),
        .data_wdata(master_data_wdata),
        .data_wstrb(master_data_wstrb),
        .data_we(master_data_we),
        .data_re(master_data_re),
        .data_rdata(master_data_rdata),
        .wfi_sleep(master_sleep), .PC_debug(), .Instr_debug(), .RegWrite_WB_debug(), .Rd_WB_debug(), .Result_WB_debug()
    );

    // ---------------- AXI4-Lite master of the Secure bus, driven by the Master Core ----------------
    wire        M_AXI_AWVALID, M_AXI_AWREADY, M_AXI_WVALID, M_AXI_WREADY;
    wire        M_AXI_BVALID, M_AXI_BREADY, M_AXI_ARVALID, M_AXI_ARREADY;
    wire        M_AXI_RVALID, M_AXI_RREADY;
    wire [31:0] M_AXI_AWADDR, M_AXI_WDATA, M_AXI_ARADDR, M_AXI_RDATA;
    wire [1:0]  M_AXI_BRESP, M_AXI_RRESP;
    wire [3:0]  M_AXI_WSTRB;
    wire        bus_err, bus_err_write;   // error responses reported to SYSCSR.BUS_ERR
    wire [1:0]  bus_err_resp;
    wire [31:0] bus_err_addr;

    wire        axi_req_valid = master_data_we | master_data_re;
    wire        axi_req_ready, axi_resp_valid;
    wire [31:0] axi_resp_rdata;

    assign master_resp_valid = axi_resp_valid;
    assign master_data_rdata = axi_resp_rdata;

    // Access fault (P-24, I-01): data_err is high in the same cycle as resp_valid when the access got SLVERR or DECERR
    assign master_data_err = bus_err & master_resp_valid;

    AXI4_Lite_Master axi_master (
        .clk(clk),
        .reset(sys_rst),
        .req_valid(axi_req_valid),
        .req_write(master_data_we),
        .req_addr(master_data_addr),
        .req_wdata(master_data_wdata),
        .req_wstrb(master_data_wstrb),
        .req_ready(axi_req_ready),
        .resp_valid(axi_resp_valid),
        .resp_rdata(axi_resp_rdata),
        .err_valid(bus_err),
        .err_write(bus_err_write),
        .err_resp(bus_err_resp),
        .err_addr(bus_err_addr),

        .M_AXI_AWVALID(M_AXI_AWVALID), .M_AXI_AWREADY(M_AXI_AWREADY), .M_AXI_AWADDR(M_AXI_AWADDR),
        .M_AXI_WVALID(M_AXI_WVALID),   .M_AXI_WREADY(M_AXI_WREADY),   .M_AXI_WDATA(M_AXI_WDATA),
        .M_AXI_WSTRB(M_AXI_WSTRB),
        .M_AXI_BVALID(M_AXI_BVALID),   .M_AXI_BREADY(M_AXI_BREADY),   .M_AXI_BRESP(M_AXI_BRESP),
        .M_AXI_ARVALID(M_AXI_ARVALID), .M_AXI_ARREADY(M_AXI_ARREADY), .M_AXI_ARADDR(M_AXI_ARADDR),
        .M_AXI_RVALID(M_AXI_RVALID),   .M_AXI_RREADY(M_AXI_RREADY),   .M_AXI_RDATA(M_AXI_RDATA),
        .M_AXI_RRESP(M_AXI_RRESP)
    );

    // ---------------- Address decode (1 master, 9 slaves) ----------------
    // Slave order: 0 = RAM, 1 = APB bridge, 2 = SHA-256, 3 = unused (the App ROM window 0x6000_0000 is gone, the flash
    // is reached only through SPI), 4 = Boot ROM port B, 5 = IMEM, 6 = Firewall (App RAM), 7 = Firewall (SPI),
    // 8 = default (DECERR)
    // Boot ROM and Master RAM are 8 KB, the IMEM and the Firewall window 4 KB. Each decodes its own size and everything above
    // answers DECERR instead of aliasing back onto the memory. SHA-256 and the APB bridge
    // keep a 64 KB window, they handle the empty part themselves
    wire [7:0] hit_w = {M_AXI_AWADDR[31:12] == 20'h20020, M_AXI_AWADDR[31:12] == 20'h20010, M_AXI_AWADDR[31:12] == 20'h20000,
                        M_AXI_AWADDR[31:13] == 19'h00000, 1'b0,
                        M_AXI_AWADDR[31:16] == 16'h5000,  M_AXI_AWADDR[31:16] == 16'h4000,
                        M_AXI_AWADDR[31:13] == 19'h08000};
    wire [7:0] hit_r = {M_AXI_ARADDR[31:12] == 20'h20020, M_AXI_ARADDR[31:12] == 20'h20010, M_AXI_ARADDR[31:12] == 20'h20000,
                        M_AXI_ARADDR[31:13] == 19'h00000, 1'b0,
                        M_AXI_ARADDR[31:16] == 16'h5000,  M_AXI_ARADDR[31:16] == 16'h4000,
                        M_AXI_ARADDR[31:13] == 19'h08000};
    wire [8:0] sel_w = {~|hit_w, hit_w};
    wire [8:0] sel_r = {~|hit_r, hit_r};

    wire [8:0]  s_awready, s_wready, s_bvalid, s_arready, s_rvalid;
    wire [31:0] s_rdata [0:8];
    wire [1:0]  s_bresp [0:8];
    wire [1:0]  s_rresp [0:8];

    // Only the selected slave drives READY/VALID, so OR-ing them is enough
    assign M_AXI_AWREADY = |s_awready;
    assign M_AXI_WREADY  = |s_wready;
    assign M_AXI_BVALID  = |s_bvalid;
    assign M_AXI_ARREADY = |s_arready;
    assign M_AXI_RVALID  = |s_rvalid;
    assign M_AXI_RDATA   = sel_r[0] ? s_rdata[0] :
                           sel_r[1] ? s_rdata[1] :
                           sel_r[2] ? s_rdata[2] :
                           sel_r[3] ? s_rdata[3] :
                           sel_r[4] ? s_rdata[4] :
                           sel_r[5] ? s_rdata[5] :
                           sel_r[6] ? s_rdata[6] :
                           sel_r[7] ? s_rdata[7] : s_rdata[8];
    // AWADDR/ARADDR stay stable until the response, so muxing on sel is safe
    assign M_AXI_BRESP   = sel_w[0] ? s_bresp[0] : sel_w[1] ? s_bresp[1] : sel_w[2] ? s_bresp[2] :
                           sel_w[3] ? s_bresp[3] : sel_w[4] ? s_bresp[4] : sel_w[5] ? s_bresp[5] : sel_w[6] ? s_bresp[6] : sel_w[7] ? s_bresp[7] : s_bresp[8];
    assign M_AXI_RRESP   = sel_r[0] ? s_rresp[0] : sel_r[1] ? s_rresp[1] : sel_r[2] ? s_rresp[2] :
                           sel_r[3] ? s_rresp[3] : sel_r[4] ? s_rresp[4] : sel_r[5] ? s_rresp[5] : sel_r[6] ? s_rresp[6] : sel_r[7] ? s_rresp[7] : s_rresp[8];

    // Register ports of the simple slaves (RAM, Boot ROM, IMEM, Firewall, default). Indexes 1 (APB), 2 (SHA)
    // and 3 (none) unused
    wire [8:0]  reg_wen;
    wire [31:0] reg_waddr [0:8];
    wire [31:0] reg_wdata [0:8];
    wire [3:0]  reg_wstrb [0:8];
    wire [31:0] reg_raddr [0:8];
    wire [31:0] reg_rdata [0:8];
    wire        imem_werr, imem_rerr;     // the IMEM and the Firewall refuse accesses by themselves
    wire        fw_werr, fw_rerr, spifw_werr, spifw_rerr;

    // APB bus (bridge on slave 1 -> APB_Decoder -> peripherals)
    localparam NUM_APB = 7;
    wire [31:0] PADDR, PWDATA, PRDATA;
    wire [3:0]  PSTRB;
    wire        PSEL, PENABLE, PWRITE, PREADY, PSLVERR;
    wire [NUM_APB-1:0]    psel_s, pready_s, pslverr_s;
    wire [32*NUM_APB-1:0] prdata_s;

    genvar k;
    generate
        for (k = 0; k < 9; k = k + 1) begin : g_slave
            if (k == 2) begin : g_sha
                // ---- Slave 2: SHA-256 ----
                SHA256_Wrapper sha256 (
                    .clk(clk), .reset(sys_rst),
                    .S_AXI_AWVALID(M_AXI_AWVALID & sel_w[k]), .S_AXI_AWREADY(s_awready[k]), .S_AXI_AWADDR(M_AXI_AWADDR),
                    .S_AXI_WVALID(M_AXI_WVALID & sel_w[k]),   .S_AXI_WREADY(s_wready[k]),   .S_AXI_WDATA(M_AXI_WDATA),
                    .S_AXI_BVALID(s_bvalid[k]),               .S_AXI_BREADY(M_AXI_BREADY),
                    .S_AXI_ARVALID(M_AXI_ARVALID & sel_r[k]), .S_AXI_ARREADY(s_arready[k]), .S_AXI_ARADDR(M_AXI_ARADDR),
                    .S_AXI_RVALID(s_rvalid[k]),               .S_AXI_RREADY(M_AXI_RREADY),  .S_AXI_RDATA(s_rdata[k]),
                    .digest_out(), .done_out(), .busy_out()
                );
                assign s_bresp[k] = 2'b00;
                assign s_rresp[k] = 2'b00;
            end else if (k == 3) begin : g_none
                // ---- Slave 3: nothing, never selected ----
                assign s_awready[k] = 1'b0;
                assign s_wready[k]  = 1'b0;
                assign s_bvalid[k]  = 1'b0;
                assign s_arready[k] = 1'b0;
                assign s_rvalid[k]  = 1'b0;
                assign s_rdata[k]   = 32'b0;
                assign s_bresp[k]   = 2'b00;
                assign s_rresp[k]   = 2'b00;
            end else if (k == 1) begin : g_apb
                // ---- Slave 1: AXI-to-APB bridge ----
                AXI4_Lite_to_APB axi2apb (
                    .clk(clk), .reset(sys_rst),
                    .S_AXI_AWVALID(M_AXI_AWVALID & sel_w[k]), .S_AXI_AWREADY(s_awready[k]), .S_AXI_AWADDR(M_AXI_AWADDR),
                    .S_AXI_WVALID(M_AXI_WVALID & sel_w[k]),   .S_AXI_WREADY(s_wready[k]),   .S_AXI_WDATA(M_AXI_WDATA),
                    .S_AXI_WSTRB(M_AXI_WSTRB),
                    .S_AXI_BVALID(s_bvalid[k]),               .S_AXI_BREADY(M_AXI_BREADY),  .S_AXI_BRESP(s_bresp[k]),
                    .S_AXI_ARVALID(M_AXI_ARVALID & sel_r[k]), .S_AXI_ARREADY(s_arready[k]), .S_AXI_ARADDR(M_AXI_ARADDR),
                    .S_AXI_RVALID(s_rvalid[k]),               .S_AXI_RREADY(M_AXI_RREADY),  .S_AXI_RDATA(s_rdata[k]),
                    .S_AXI_RRESP(s_rresp[k]),
                    .PADDR(PADDR), .PSEL(PSEL), .PENABLE(PENABLE), .PWRITE(PWRITE),
                    .PWDATA(PWDATA), .PSTRB(PSTRB), .PRDATA(PRDATA), .PREADY(PREADY), .PSLVERR(PSLVERR)
                );
            end else begin : g_reg
                // ---- Slaves 0, 4, 5, 6, 7, 8: AXI-to-register adapters ----
                // The Boot ROM answers writes with SLVERR, the default slave answers everything with DECERR
                AXI4_Lite_Slave_Template #(
                    .WRESP(k == 8 ? 2'b11 : (k == 4) ? 2'b10 : 2'b00),
                    .RRESP(k == 8 ? 2'b11 : 2'b00)
                ) axi_slave (
                    .clk(clk), .reset(sys_rst),
                    .S_AXI_AWVALID(M_AXI_AWVALID & sel_w[k]), .S_AXI_AWREADY(s_awready[k]), .S_AXI_AWADDR(M_AXI_AWADDR),
                    .S_AXI_WVALID(M_AXI_WVALID & sel_w[k]),   .S_AXI_WREADY(s_wready[k]),   .S_AXI_WDATA(M_AXI_WDATA),
                    .S_AXI_WSTRB(M_AXI_WSTRB),
                    .S_AXI_BVALID(s_bvalid[k]),               .S_AXI_BREADY(M_AXI_BREADY),  .S_AXI_BRESP(s_bresp[k]),
                    .S_AXI_ARVALID(M_AXI_ARVALID & sel_r[k]), .S_AXI_ARREADY(s_arready[k]), .S_AXI_ARADDR(M_AXI_ARADDR),
                    .S_AXI_RVALID(s_rvalid[k]),               .S_AXI_RREADY(M_AXI_RREADY),  .S_AXI_RDATA(s_rdata[k]),
                    .S_AXI_RRESP(s_rresp[k]),
                    .reg_wen(reg_wen[k]), .reg_waddr(reg_waddr[k]), .reg_wdata(reg_wdata[k]), .reg_wstrb(reg_wstrb[k]),
                    .reg_raddr(reg_raddr[k]), .reg_rdata(reg_rdata[k]),
                    .werr(k == 5 ? imem_werr : k == 6 ? fw_werr : k == 7 ? spifw_werr : 1'b0),
                    .rerr(k == 5 ? imem_rerr : k == 6 ? fw_rerr : k == 7 ? spifw_rerr : 1'b0)
                );
            end
        end
    endgenerate

    // Slave 0: Master RAM. `define SRAM_MACRO (ASIC build, P-21) swaps it for the SRAM macro wrapper.
    // The macro has no firmware preload (RAM_HEX). The Master firmware needs none: its .data is empty
    // (fw/linker.ld asserts it) and crt0 clears .bss
`ifdef SRAM_MACRO
    RAM_Macro_Axi master_ram (
        .clk(clk),
        .rst(reset_system),
        .reg_wen(reg_wen[0]),
        .reg_waddr(reg_waddr[0]),
        .reg_wdata(reg_wdata[0]),
        .reg_wstrb(reg_wstrb[0]),
        .reg_raddr(reg_raddr[0]),
        .reg_rdata(reg_rdata[0])
    );
`else
    Data_Memory #(.MEM_SIZE(2048), .INIT_FILE(RAM_HEX)) master_ram (
        .clk(clk),
        .MemWrite(reg_wen[0]),
        .MemRead(1'b1),
        .addr(reg_wen[0] ? reg_waddr[0] : reg_raddr[0]),
        .write_data(reg_wdata[0]),
        .wstrb(reg_wstrb[0]),
        .read_data(reg_rdata[0])
    );
`endif

    // Slave 4: Boot ROM. Port A feeds the Master Core's fetch, port B serves loads over AXI (read-only)
`ifdef ROM_LOGIC
    // `define ROM_LOGIC (ASIC build, P-21): the ROM is logic generated from the firmware hex (BOOT_HEX is not used)
    ROM_Logic #(.IMAGE(0)) boot_rom (
`else
    Dual_Port_ROM #(.WORDS(2048), .INIT_FILE(BOOT_HEX)) boot_rom (
`endif
        .clk(clk),
        .addrA(boot_addr),
        .dataOutA(boot_data),
        .addrB(reg_raddr[4]),
        .dataOutB(reg_rdata[4])
    );

    // Slave 8: default slave, reads 0
    assign reg_rdata[8] = 32'b0;

    // ---------------- APB peripheral bus (Secure world) ----------------
    // APB slaves: 0 = SYSCSR, 1 = UART0, 4 = WDT, 5 = PLIC-lite, 6 = Mailbox. 2, 3 and above 6: SLVERR
    APB_Decoder #(.NUM_SLV(NUM_APB)) apb_dec (
        .PADDR(PADDR), .PSEL(PSEL), .PSEL_S(psel_s),
        .PRDATA_S(prdata_s), .PREADY_S(pready_s), .PSLVERR_S(pslverr_s),
        .PRDATA(PRDATA), .PREADY(PREADY), .PSLVERR(PSLVERR)
    );

    wire app_rst;
    wire wdt_rst;
    wire zero_en;
    wire [9:0] zero_addr;

    SYSCSR syscsr (
        .clk(clk), .por_rst(reset_system), .wdt_rst_req(wdt_rst),
        .sys_rst(sys_rst), .app_rst(app_rst), .app_zero_en(zero_en), .app_zero_addr(zero_addr),
        .boot_strap(boot_strap),
        .boot_status(boot_status),
        .bus_err(bus_err), .bus_err_write(bus_err_write), .bus_err_resp(bus_err_resp), .bus_err_addr(bus_err_addr),
        .PADDR(PADDR[11:0]), .PSEL(psel_s[0]), .PENABLE(PENABLE), .PWRITE(PWRITE),
        .PWDATA(PWDATA), .PSTRB(PSTRB), .PRDATA(prdata_s[31:0]), .PREADY(pready_s[0]), .PSLVERR(pslverr_s[0])
    );

    wire uart0_irq, mbox_irq_s;

    UART uart0 (
        .clk(clk), .reset(sys_rst), .uart_tx(uart0_tx), .uart_rx(uart0_rx), .irq(uart0_irq),
        .PADDR(PADDR[11:0]), .PSEL(psel_s[1]), .PENABLE(PENABLE), .PWRITE(PWRITE),
        .PWDATA(PWDATA), .PSTRB(PSTRB), .PRDATA(prdata_s[63:32]), .PREADY(pready_s[1]), .PSLVERR(pslverr_s[1])
    );

    // APB slots 2 and 3 have no slave (GPIO0 and TIMER0 removed): SLVERR, the other windows keep their address
    assign prdata_s[127:64] = 64'b0;
    assign pready_s[3:2]    = 2'b11;
    assign pslverr_s[3:2]   = 2'b11;

    wire wdt_warn;
    WDT wdt (
        .clk(clk), .reset(sys_rst), .rst_req(wdt_rst), .warn(wdt_warn),
        .PADDR(PADDR[11:0]), .PSEL(psel_s[4]), .PENABLE(PENABLE), .PWRITE(PWRITE),
        .PWDATA(PWDATA), .PSTRB(PSTRB), .PRDATA(prdata_s[159:128]), .PREADY(pready_s[4]), .PSLVERR(pslverr_s[4])
    );

    // PLIC-lite sources: 0 UART0, 1 WDT warning (wakes the Secure core in time to kick, P-38), 2 unused,
    // 3 Mailbox (a word from the App is waiting)
    PLIC plic (
        .clk(clk), .reset(sys_rst), .src({4'b0, mbox_irq_s, 1'b0, wdt_warn, uart0_irq}), .irq(plic_irq),
        .PADDR(PADDR[11:0]), .PSEL(psel_s[5]), .PENABLE(PENABLE), .PWRITE(PWRITE),
        .PWDATA(PWDATA), .PSTRB(PSTRB), .PRDATA(prdata_s[191:160]), .PREADY(pready_s[5]), .PSLVERR(pslverr_s[5])
    );

    wire app_core_reset_n = ~app_rst;
    assign app_running    = app_core_reset_n;

    // ---------------- App Core ----------------
    wire [31:0] app_instr_addr, app_instr;
    wire [31:0] app_data_addr, app_data_wdata, app_data_rdata;
    wire        app_data_we, app_data_re;
    wire [3:0]  app_data_wstrb;
    wire [31:0] app_ram_rdata;

    wire        app_fetch_stall;     // the IMEM reads on the rising edge: a jump costs one wait cycle (I-09)
    wire        app_resp_valid;      // response of the App bus
    wire        app_data_err;        // that access got SLVERR or DECERR, assigned below

    // Stall while MEM has a request without a response yet, like the Master Core
    wire        app_bus_stall = (app_data_we | app_data_re) & ~app_resp_valid;

    // Interrupts for the App Core (I-01, core ports since P-09): TIMER1 -> irq_timer, UART1 | GPIO1 | Mailbox -> irq_ext
    wire timer1_irq, uart1_irq, gpio1_irq, mbox_irq_a;
    wire app_irq_timer = timer1_irq;
    wire app_irq_ext   = uart1_irq | gpio1_irq | mbox_irq_a;

    RISCV_Core app_core (
        .clk(clk),
        .rst(~app_core_reset_n),
        .bus_stall(app_bus_stall),
        .irq_timer(app_irq_timer),
        .irq_ext(app_irq_ext),
        .data_err(app_data_err),        // SLVERR or DECERR on a load or store traps (mcause 5, 7)
        .instr_addr(app_instr_addr),
        .instr_rdata(app_instr),
        .instr_stall(app_fetch_stall),
        .data_addr(app_data_addr),
        .data_wdata(app_data_wdata),
        .data_wstrb(app_data_wstrb),
        .data_we(app_data_we),
        .data_re(app_data_re),
        .data_rdata(app_data_rdata),
        .wfi_sleep(), .PC_debug(), .Instr_debug(), .RegWrite_WB_debug(), .Rd_WB_debug(), .Result_WB_debug()
    );

    // ---------------- AXI4-Lite bus of the App world, one master: the App Core ----------------
    //      0x1000_0000 : App RAM 4 KB
    //      0x4000_0000 : AXI-to-APB bridge: UART1, GPIO1 (0x4000_1000), TIMER1 (0x4000_2000),
    //                    Mailbox (0x4000_3000), above: SLVERR
    //      elsewhere   : DECERR
    // The whole bus is held in reset with the App Core, so a transaction cut by Boot Guard leaves nothing behind
    wire        A_AXI_AWVALID, A_AXI_AWREADY, A_AXI_WVALID, A_AXI_WREADY;
    wire        A_AXI_BVALID, A_AXI_BREADY, A_AXI_ARVALID, A_AXI_ARREADY;
    wire        A_AXI_RVALID, A_AXI_RREADY;
    wire [31:0] A_AXI_AWADDR, A_AXI_WDATA, A_AXI_ARADDR, A_AXI_RDATA;
    wire [1:0]  A_AXI_BRESP, A_AXI_RRESP;
    wire [3:0]  A_AXI_WSTRB;
    wire        app_bus_err;

    assign app_data_err = app_bus_err & app_resp_valid;

    AXI4_Lite_Master app_axi (
        .clk(clk),
        .reset(app_rst),
        .req_valid(app_data_we | app_data_re),
        .req_write(app_data_we),
        .req_addr(app_data_addr),
        .req_wdata(app_data_wdata),
        .req_wstrb(app_data_wstrb),
        .req_ready(),
        .resp_valid(app_resp_valid),
        .resp_rdata(app_data_rdata),
        .err_valid(app_bus_err),
        .err_write(), .err_resp(), .err_addr(),     // the Normal world has no BUS_ERR register

        .M_AXI_AWVALID(A_AXI_AWVALID), .M_AXI_AWREADY(A_AXI_AWREADY), .M_AXI_AWADDR(A_AXI_AWADDR),
        .M_AXI_WVALID(A_AXI_WVALID),   .M_AXI_WREADY(A_AXI_WREADY),   .M_AXI_WDATA(A_AXI_WDATA),
        .M_AXI_WSTRB(A_AXI_WSTRB),
        .M_AXI_BVALID(A_AXI_BVALID),   .M_AXI_BREADY(A_AXI_BREADY),   .M_AXI_BRESP(A_AXI_BRESP),
        .M_AXI_ARVALID(A_AXI_ARVALID), .M_AXI_ARREADY(A_AXI_ARREADY), .M_AXI_ARADDR(A_AXI_ARADDR),
        .M_AXI_RVALID(A_AXI_RVALID),   .M_AXI_RREADY(A_AXI_RREADY),   .M_AXI_RDATA(A_AXI_RDATA),
        .M_AXI_RRESP(A_AXI_RRESP)
    );

    // Slave order: 0 = RAM, 1 = APB bridge, 2 = default (DECERR)
    wire [1:0] ahit_w = {A_AXI_AWADDR[31:16] == 16'h4000, A_AXI_AWADDR[31:12] == 20'h10000};
    wire [1:0] ahit_r = {A_AXI_ARADDR[31:16] == 16'h4000, A_AXI_ARADDR[31:12] == 20'h10000};
    wire [2:0] asel_w = {~|ahit_w, ahit_w};
    wire [2:0] asel_r = {~|ahit_r, ahit_r};

    wire [2:0]  a_awready, a_wready, a_bvalid, a_arready, a_rvalid;
    wire [31:0] a_rdata [0:2];
    wire [1:0]  a_bresp [0:2];
    wire [1:0]  a_rresp [0:2];

    assign A_AXI_AWREADY = |a_awready;
    assign A_AXI_WREADY  = |a_wready;
    assign A_AXI_BVALID  = |a_bvalid;
    assign A_AXI_ARREADY = |a_arready;
    assign A_AXI_RVALID  = |a_rvalid;
    assign A_AXI_RDATA   = asel_r[0] ? a_rdata[0] : asel_r[1] ? a_rdata[1] : a_rdata[2];
    assign A_AXI_BRESP   = asel_w[0] ? a_bresp[0] : asel_w[1] ? a_bresp[1] : a_bresp[2];
    assign A_AXI_RRESP   = asel_r[0] ? a_rresp[0] : asel_r[1] ? a_rresp[1] : a_rresp[2];

    // ---- Slave 0: App RAM ----
    wire        aram_wen;
    wire [31:0] aram_waddr, aram_wdata, aram_raddr;
    wire [3:0]  aram_wstrb;

    AXI4_Lite_Slave_Template app_ram_axi (
        .clk(clk), .reset(app_rst),
        .S_AXI_AWVALID(A_AXI_AWVALID & asel_w[0]), .S_AXI_AWREADY(a_awready[0]), .S_AXI_AWADDR(A_AXI_AWADDR),
        .S_AXI_WVALID(A_AXI_WVALID & asel_w[0]),   .S_AXI_WREADY(a_wready[0]),   .S_AXI_WDATA(A_AXI_WDATA),
        .S_AXI_WSTRB(A_AXI_WSTRB),
        .S_AXI_BVALID(a_bvalid[0]),                .S_AXI_BREADY(A_AXI_BREADY),  .S_AXI_BRESP(a_bresp[0]),
        .S_AXI_ARVALID(A_AXI_ARVALID & asel_r[0]), .S_AXI_ARREADY(a_arready[0]), .S_AXI_ARADDR(A_AXI_ARADDR),
        .S_AXI_RVALID(a_rvalid[0]),                .S_AXI_RREADY(A_AXI_RREADY),  .S_AXI_RDATA(a_rdata[0]),
        .S_AXI_RRESP(a_rresp[0]),
        .reg_wen(aram_wen), .reg_waddr(aram_waddr), .reg_wdata(aram_wdata), .reg_wstrb(aram_wstrb),
        .reg_raddr(aram_raddr), .reg_rdata(app_ram_rdata),
        .werr(1'b0), .rerr(1'b0)
    );

    // Slave 6 of the Secure bus: the Firewall, the Secure core's way into this RAM while the App Core is held
    wire        fw_wen;
    wire [31:0] fw_waddr, fw_wdata, fw_raddr;
    wire [3:0]  fw_wstrb;

    Firewall firewall (
        .held(app_rst), .zero_busy(zero_en),
        .reg_wen(reg_wen[6]), .reg_waddr(reg_waddr[6]), .reg_wdata(reg_wdata[6]), .reg_wstrb(reg_wstrb[6]),
        .reg_raddr(reg_raddr[6]), .reg_rdata(reg_rdata[6]), .werr(fw_werr), .rerr(fw_rerr),
        .ram_wen(fw_wen), .ram_waddr(fw_waddr), .ram_wdata(fw_wdata), .ram_wstrb(fw_wstrb),
        .ram_raddr(fw_raddr), .ram_rdata(app_ram_rdata)
    );

    // Owner of the RAM port: Boot Guard zeroization, else the Firewall while the App Core (and so this bus) is
    // held in reset, else the App bus
    wire        aram_zero = zero_en & ~reset_system;
    wire        ram_wen   = aram_zero | fw_wen | aram_wen;
    wire [31:0] ram_waddr = aram_zero ? {20'h10000, zero_addr, 2'b00} : app_rst ? fw_waddr : aram_waddr;
    wire [31:0] ram_wdata = aram_zero ? 32'b0 : app_rst ? fw_wdata : aram_wdata;
    wire [3:0]  ram_wstrb = aram_zero ? 4'hF : app_rst ? fw_wstrb : aram_wstrb;
    wire [31:0] ram_raddr = app_rst ? fw_raddr : aram_raddr;

    // `define SRAM_MACRO (ASIC build, P-21) swaps the RAM for the SRAM macro wrapper. The instance keeps
    // its name so paths and netlist names do not change
`ifdef SRAM_MACRO
    RAM_Macro_Axi #(.BANKS(1)) app_ram (
        .clk(clk),
        .rst(reset_system),
        .reg_wen(ram_wen),
        .reg_waddr(ram_waddr),
        .reg_wdata(ram_wdata),
        .reg_wstrb(ram_wstrb),
        .reg_raddr(ram_raddr),
        .reg_rdata(app_ram_rdata)
    );
`else
    Data_Memory app_ram (
        .clk(clk),
        .MemWrite(ram_wen),
        .MemRead(1'b1),
        .addr(ram_wen ? ram_waddr : ram_raddr),
        .write_data(ram_wdata),
        .wstrb(ram_wstrb),
        .read_data(app_ram_rdata)
    );
`endif

    // ---- Slave 1: AXI-to-APB bridge and the App peripherals ----
    wire [31:0] A_PADDR, A_PWDATA, A_PRDATA;
    wire [3:0]  A_PSTRB;
    wire        A_PSEL, A_PENABLE, A_PWRITE, A_PREADY, A_PSLVERR;
    wire [4:0]  app_psel_s, app_pready_s, app_pslverr_s;
    wire [159:0] app_prdata_s;

    AXI4_Lite_to_APB app_axi2apb (
        .clk(clk), .reset(app_rst),
        .S_AXI_AWVALID(A_AXI_AWVALID & asel_w[1]), .S_AXI_AWREADY(a_awready[1]), .S_AXI_AWADDR(A_AXI_AWADDR),
        .S_AXI_WVALID(A_AXI_WVALID & asel_w[1]),   .S_AXI_WREADY(a_wready[1]),   .S_AXI_WDATA(A_AXI_WDATA),
        .S_AXI_WSTRB(A_AXI_WSTRB),
        .S_AXI_BVALID(a_bvalid[1]),                .S_AXI_BREADY(A_AXI_BREADY),  .S_AXI_BRESP(a_bresp[1]),
        .S_AXI_ARVALID(A_AXI_ARVALID & asel_r[1]), .S_AXI_ARREADY(a_arready[1]), .S_AXI_ARADDR(A_AXI_ARADDR),
        .S_AXI_RVALID(a_rvalid[1]),                .S_AXI_RREADY(A_AXI_RREADY),  .S_AXI_RDATA(a_rdata[1]),
        .S_AXI_RRESP(a_rresp[1]),
        .PADDR(A_PADDR), .PSEL(A_PSEL), .PENABLE(A_PENABLE), .PWRITE(A_PWRITE),
        .PWDATA(A_PWDATA), .PSTRB(A_PSTRB), .PRDATA(A_PRDATA), .PREADY(A_PREADY), .PSLVERR(A_PSLVERR)
    );

    APB_Decoder #(.NUM_SLV(5)) app_apb_dec (
        .PADDR(A_PADDR), .PSEL(A_PSEL), .PSEL_S(app_psel_s),
        .PRDATA_S(app_prdata_s), .PREADY_S(app_pready_s), .PSLVERR_S(app_pslverr_s),
        .PRDATA(A_PRDATA), .PREADY(A_PREADY), .PSLVERR(A_PSLVERR)
    );

    // ---- Slave 2: default slave of the App bus, DECERR, reads 0 ----
    AXI4_Lite_Slave_Template #(.WRESP(2'b11), .RRESP(2'b11)) app_default (
        .clk(clk), .reset(app_rst),
        .S_AXI_AWVALID(A_AXI_AWVALID & asel_w[2]), .S_AXI_AWREADY(a_awready[2]), .S_AXI_AWADDR(A_AXI_AWADDR),
        .S_AXI_WVALID(A_AXI_WVALID & asel_w[2]),   .S_AXI_WREADY(a_wready[2]),   .S_AXI_WDATA(A_AXI_WDATA),
        .S_AXI_WSTRB(A_AXI_WSTRB),
        .S_AXI_BVALID(a_bvalid[2]),                .S_AXI_BREADY(A_AXI_BREADY),  .S_AXI_BRESP(a_bresp[2]),
        .S_AXI_ARVALID(A_AXI_ARVALID & asel_r[2]), .S_AXI_ARREADY(a_arready[2]), .S_AXI_ARADDR(A_AXI_ARADDR),
        .S_AXI_RVALID(a_rvalid[2]),                .S_AXI_RREADY(A_AXI_RREADY),  .S_AXI_RDATA(a_rdata[2]),
        .S_AXI_RRESP(a_rresp[2]),
        .reg_wen(), .reg_waddr(), .reg_wdata(), .reg_wstrb(), .reg_raddr(), .reg_rdata(32'b0),
        .werr(1'b0), .rerr(1'b0)
    );

    UART uart1 (
        .clk(clk), .reset(app_rst), .uart_tx(uart1_tx), .uart_rx(uart1_rx), .irq(uart1_irq),
        .PADDR(A_PADDR[11:0]), .PSEL(app_psel_s[0]), .PENABLE(A_PENABLE), .PWRITE(A_PWRITE),
        .PWDATA(A_PWDATA), .PSTRB(A_PSTRB), .PRDATA(app_prdata_s[31:0]), .PREADY(app_pready_s[0]), .PSLVERR(app_pslverr_s[0])
    );

    GPIO gpio1 (
        .clk(clk), .reset(app_rst), .gpio_o(gpio1_o), .gpio_i(gpio1_i), .irq(gpio1_irq),
        .PADDR(A_PADDR[11:0]), .PSEL(app_psel_s[1]), .PENABLE(A_PENABLE), .PWRITE(A_PWRITE),
        .PWDATA(A_PWDATA), .PSTRB(A_PSTRB), .PRDATA(app_prdata_s[63:32]), .PREADY(app_pready_s[1]), .PSLVERR(app_pslverr_s[1])
    );

    TIMER timer1 (
        .clk(clk), .reset(app_rst), .irq(timer1_irq),
        .PADDR(A_PADDR[11:0]), .PSEL(app_psel_s[2]), .PENABLE(A_PENABLE), .PWRITE(A_PWRITE),
        .PWDATA(A_PWDATA), .PSTRB(A_PSTRB), .PRDATA(app_prdata_s[95:64]), .PREADY(app_pready_s[2]), .PSLVERR(app_pslverr_s[2])
    );

    // Mailbox: Secure side on APB slot 6 of the Secure bus, App side on slot 3 of the App bus
    Mailbox mailbox (
        .clk(clk), .reset(sys_rst), .irq_s(mbox_irq_s), .irq_a(mbox_irq_a),
        .s_PADDR(PADDR[11:0]), .s_PSEL(psel_s[6]), .s_PENABLE(PENABLE), .s_PWRITE(PWRITE),
        .s_PWDATA(PWDATA), .s_PSTRB(PSTRB), .s_PRDATA(prdata_s[223:192]), .s_PREADY(pready_s[6]), .s_PSLVERR(pslverr_s[6]),
        .a_PADDR(A_PADDR[11:0]), .a_PSEL(app_psel_s[3]), .a_PENABLE(A_PENABLE), .a_PWRITE(A_PWRITE),
        .a_PWDATA(A_PWDATA), .a_PSTRB(A_PSTRB), .a_PRDATA(app_prdata_s[127:96]), .a_PREADY(app_pready_s[3]), .a_PSLVERR(app_pslverr_s[3])
    );

    // Slave 5: IMEM, the App Core's instruction memory. The Secure side reads and writes it only while the
    // App Core is held in reset. Boot Guard zeroization clears it together with the App RAM
    IMEM imem (
        .clk(clk),
        .rst(reset_system | sys_rst),   // reset_system is known before the first clock, sys_rst is not
        .released(app_core_reset_n),
        .fetch_addr(app_instr_addr),
        .fetch_data(app_instr),
        .fetch_stall(app_fetch_stall),
        .zero_en(zero_en & ~reset_system),   // known before the first clock, like rst
        .zero_addr(zero_addr),
        .reg_wen(reg_wen[5]),
        .reg_waddr(reg_waddr[5]),
        .reg_wdata(reg_wdata[5]),
        .reg_wstrb(reg_wstrb[5]),
        .reg_raddr(reg_raddr[5]),
        .reg_rdata(reg_rdata[5]),
        .werr(imem_werr),
        .rerr(imem_rerr)
    );

    // ---------------- SPI: controller, owner of its registers, and the flash ----------------
    // The Secure core reaches the registers at 0x2002_0000 through a Firewall (open while the App Core is held),
    // the App Core at 0x4000_4000 once it is released. The flash is the App ROM behind SPI_Flash_Model, which uses
    // the ROM's port A. shortcut: it sits inside SoC_Top and the SPI bus has no pin, a real flash gets four pins
    wire        sp_wen;
    wire [31:0] sp_waddr, sp_wdata, sp_raddr;
    wire [3:0]  sp_wstrb;
    wire [31:0] spi_rdata;
    wire        spi_sck, spi_cs_n, spi_mosi, spi_miso;
    wire [31:0] flash_addr, flash_data;

    Firewall spi_firewall (
        .held(app_rst), .zero_busy(1'b0),
        .reg_wen(reg_wen[7]), .reg_waddr(reg_waddr[7]), .reg_wdata(reg_wdata[7]), .reg_wstrb(reg_wstrb[7]),
        .reg_raddr(reg_raddr[7]), .reg_rdata(reg_rdata[7]), .werr(spifw_werr), .rerr(spifw_rerr),
        .ram_wen(sp_wen), .ram_waddr(sp_waddr), .ram_wdata(sp_wdata), .ram_wstrb(sp_wstrb),
        .ram_raddr(sp_raddr), .ram_rdata(spi_rdata)
    );

    wire        spi_app_wr = app_psel_s[4] & A_PENABLE & A_PWRITE;
    SPI spi (
        .clk(clk), .rst(sys_rst),
        .wen(app_rst ? sp_wen : spi_app_wr),
        .waddr(app_rst ? sp_waddr[11:0] : A_PADDR[11:0]),
        .wdata(app_rst ? sp_wdata : A_PWDATA),
        .raddr(app_rst ? sp_raddr[11:0] : A_PADDR[11:0]),
        .rdata(spi_rdata),
        .sck(spi_sck), .cs_n(spi_cs_n), .mosi(spi_mosi), .miso(spi_miso)
    );
    assign app_prdata_s[159:128] = spi_rdata;
    assign app_pready_s[4]       = 1'b1;
    assign app_pslverr_s[4]      = 1'b0;

    SPI_Flash_Model flash (
        .clk(clk), .sck(spi_sck), .cs_n(spi_cs_n), .mosi(spi_mosi), .miso(spi_miso),
        .rom_addr(flash_addr), .rom_data(flash_data)
    );

    // The App ROM holds the flash image for SPI_Flash_Model (port A). Port B has no user any more: the Master Core
    // reaches the image only through SPI
`ifdef ROM_LOGIC
    ROM_Logic #(.IMAGE(1)) app_rom (
`else
    Dual_Port_ROM #(.INIT_FILE(APP_HEX)) app_rom (
`endif
        .clk(clk),
        .addrA(flash_addr),
        .dataOutA(flash_data),
        .addrB(32'b0),
        .dataOutB()
    );

endmodule

`default_nettype wire
