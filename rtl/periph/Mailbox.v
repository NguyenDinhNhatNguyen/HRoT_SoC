`timescale 1ns / 1ps

// Mailbox: the only data path between the Secure world and the running App world (the Firewall windows of
// the Secure core close when the App is released). One 32-bit word in each direction, each with a FULL
// flag, and a burst buffer of 32 words in each direction (N-47). Two APB slaves, "s" on the Secure bus and
// "a" on the App bus, both with the same register layout seen from their own side.
//
// Registers (offset), same on both sides:
//   0x00 OUT      RW  write sends a word to the other side. Ignored while OUT_FULL is set
//   0x04 IN       RO  the word sent by the other side. Reading it clears IN_FULL
//   0x08 STATUS   RO  bit0 IN_FULL (a word is waiting for me), bit1 OUT_FULL (my word is not read yet),
//                     bit2 BIN_FULL (a burst is waiting for me), bit3 BOUT_FULL (my burst is not released yet)
//   0x0C IRQ_EN   RW  bit0 raise irq while IN_FULL is set, bit1 raise irq while BIN_FULL is set
//   0x10 BLEN     RW  write n (1 to 32) sends the first n words of my TX buffer as a burst. Ignored while
//                     BOUT_FULL is set or n is not in 1 to 32. Read: n of the burst waiting for me, else 0
//   0x14 BACK     WO  any write releases the burst I received (clears BIN_FULL, so the sender may go on)
//   0x80..0xFF    WO  my TX buffer, 32 words. Writes are ignored while BOUT_FULL is set (the other side may be
//                     reading it). Reads give 0. Byte strobes are honoured
//   0x100..0x17F  RO  the other side's TX buffer (the burst waiting for me). Writes are ignored
//   other offsets: read 0, writes ignored
// The single-word path and the burst path are independent. Both flags can be set at the same time.
module Mailbox (
    input             clk, reset,
    output            irq_s,         // Secure side: a word or a burst from the App is waiting (to PLIC source 3)
    output            irq_a,         // App side: a word or a burst from the Secure world is waiting (to the App core's irq_ext, P-09)

    // APB4 slave, Secure side
    input      [11:0] s_PADDR,
    input             s_PSEL,
    input             s_PENABLE,
    input             s_PWRITE,
    input      [31:0] s_PWDATA,
    input      [3:0]  s_PSTRB,
    output reg [31:0] s_PRDATA,
    output            s_PREADY,
    output            s_PSLVERR,

    // APB4 slave, App side
    input      [11:0] a_PADDR,
    input             a_PSEL,
    input             a_PENABLE,
    input             a_PWRITE,
    input      [31:0] a_PWDATA,
    input      [3:0]  a_PSTRB,
    output reg [31:0] a_PRDATA,
    output            a_PREADY,
    output            a_PSLVERR
);
    assign s_PREADY  = 1'b1;
    assign s_PSLVERR = 1'b0;
    assign a_PREADY  = 1'b1;
    assign a_PSLVERR = 1'b0;

    wire s_wr = s_PSEL && s_PENABLE && s_PWRITE;
    wire s_rd = s_PSEL && s_PENABLE && !s_PWRITE;
    wire a_wr = a_PSEL && a_PENABLE && a_PWRITE;
    wire a_rd = a_PSEL && a_PENABLE && !a_PWRITE;

    reg [31:0] m2a_data, a2m_data;       // Secure to App, App to Secure
    reg        m2a_full, a2m_full;
    reg [1:0]  s_irq_en, a_irq_en;       // bit0: word, bit1: burst

    // Burst buffers: written by the sender while its BOUT_FULL is clear, read by the other side
    reg [31:0] m2a_buf [0:31];
    reg [31:0] a2m_buf [0:31];
    reg        m2a_bfull, a2m_bfull;
    reg [5:0]  m2a_blen, a2m_blen;
    integer    k, j;

    wire       s_tx_hit = s_PADDR[11:7] == 5'b00001;    // 0x080..0x0FF
    wire       s_rx_hit = s_PADDR[11:7] == 5'b00010;    // 0x100..0x17F
    wire       a_tx_hit = a_PADDR[11:7] == 5'b00001;
    wire       a_rx_hit = a_PADDR[11:7] == 5'b00010;
    wire [4:0] s_idx    = s_PADDR[6:2];
    wire [4:0] a_idx    = a_PADDR[6:2];
    wire       s_blen_ok = s_PWDATA[31:6] == 26'b0 && s_PWDATA[5:0] != 6'd0 && s_PWDATA[5:0] <= 6'd32;
    wire       a_blen_ok = a_PWDATA[31:6] == 26'b0 && a_PWDATA[5:0] != 6'd0 && a_PWDATA[5:0] <= 6'd32;

    always @(posedge clk) begin
        if (reset) begin
            m2a_data <= 32'b0;
            a2m_data <= 32'b0;
            m2a_full <= 1'b0;
            a2m_full <= 1'b0;
            s_irq_en <= 2'b0;
            a_irq_en <= 2'b0;
            m2a_bfull <= 1'b0;
            a2m_bfull <= 1'b0;
            m2a_blen  <= 6'b0;
            a2m_blen  <= 6'b0;
            for (j = 0; j < 32; j = j + 1) begin
                m2a_buf[j] <= 32'b0;
                a2m_buf[j] <= 32'b0;
            end
        end else begin
            // A read pops the word. A send only happens while the flag is clear, so the two never collide
            if (a_rd && a_PADDR == 12'h004)
                m2a_full <= 1'b0;
            if (s_rd && s_PADDR == 12'h004)
                a2m_full <= 1'b0;
            if (s_wr && s_PADDR == 12'h000 && !m2a_full) begin
                m2a_data <= s_PWDATA;
                m2a_full <= 1'b1;
            end
            if (a_wr && a_PADDR == 12'h000 && !a2m_full) begin
                a2m_data <= a_PWDATA;
                a2m_full <= 1'b1;
            end
            if (s_wr && s_PADDR == 12'h00C && s_PSTRB[0])
                s_irq_en <= s_PWDATA[1:0];
            if (a_wr && a_PADDR == 12'h00C && a_PSTRB[0])
                a_irq_en <= a_PWDATA[1:0];

            // Bursts. BLEN and the TX buffer look at BOUT_FULL before this edge: on the edge of the BACK that
            // releases a burst they are still ignored (the sender reads STATUS first). BACK comes first, so it
            // never clears a burst sent on the same edge while the flag was clear
            if (a_wr && a_PADDR == 12'h014)
                m2a_bfull <= 1'b0;
            if (s_wr && s_PADDR == 12'h014)
                a2m_bfull <= 1'b0;
            for (k = 0; k < 4; k = k + 1) begin
                if (s_wr && s_tx_hit && !m2a_bfull && s_PSTRB[k])
                    m2a_buf[s_idx][8*k +: 8] <= s_PWDATA[8*k +: 8];
                if (a_wr && a_tx_hit && !a2m_bfull && a_PSTRB[k])
                    a2m_buf[a_idx][8*k +: 8] <= a_PWDATA[8*k +: 8];
            end
            if (s_wr && s_PADDR == 12'h010 && !m2a_bfull && s_blen_ok) begin
                m2a_blen  <= s_PWDATA[5:0];
                m2a_bfull <= 1'b1;
            end
            if (a_wr && a_PADDR == 12'h010 && !a2m_bfull && a_blen_ok) begin
                a2m_blen  <= a_PWDATA[5:0];
                a2m_bfull <= 1'b1;
            end
        end
    end

    assign irq_s = (s_irq_en[0] & a2m_full) | (s_irq_en[1] & a2m_bfull);
    assign irq_a = (a_irq_en[0] & m2a_full) | (a_irq_en[1] & m2a_bfull);

    always @(*) begin
        case (s_PADDR)
            12'h000:
                s_PRDATA = m2a_data;
            12'h004:
                s_PRDATA = a2m_data;
            12'h008:
                s_PRDATA = {28'b0, m2a_bfull, a2m_bfull, m2a_full, a2m_full};
            12'h00C:
                s_PRDATA = {30'b0, s_irq_en};
            12'h010:
                s_PRDATA = a2m_bfull ? {26'b0, a2m_blen} : 32'b0;
            default:
                s_PRDATA = s_rx_hit ? a2m_buf[s_idx] : 32'b0;
        endcase
    end

    always @(*) begin
        case (a_PADDR)
            12'h000:
                a_PRDATA = a2m_data;
            12'h004:
                a_PRDATA = m2a_data;
            12'h008:
                a_PRDATA = {28'b0, a2m_bfull, m2a_bfull, a2m_full, m2a_full};
            12'h00C:
                a_PRDATA = {30'b0, a_irq_en};
            12'h010:
                a_PRDATA = m2a_bfull ? {26'b0, m2a_blen} : 32'b0;
            default:
                a_PRDATA = a_rx_hit ? m2a_buf[a_idx] : 32'b0;
        endcase
    end
endmodule
