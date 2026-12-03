from dlib import Page


def master_core():
    p = Page("04 Master Core", 1560, 760)
    p.group("Master Core Internals (rtl/top/RISCV_Core.v, rtl/core, 26 modules). The App Core is identical", 20, 20, 1520, 720, "core")
    xs = [40 + i * 162 for i in range(9)]
    labels = [("IF Stage", "PC, PC_Plus_4", "core"), ("IF_ID_Reg", "Hold on stall, NOP on flush", "neutral"),
              ("ID Stage", "Main_Decoder, ALU_decoder, Register_File, Extend, Sys_Decoder", "core"),
              ("ID_EX_Reg", "Bubble on flush or load-use", "neutral"),
              ("EX Stage", "ALU_Mux, ALU, Branch_Unit, PC_Target", "core"), ("EX_MEM_Reg", "Carries funct3", "neutral"),
              ("MEM Stage", "Byte / half lanes, load extend", "core"), ("MEM_WB_Reg", "", "neutral"),
              ("WB Stage", "Result_Mux: ALU, Load, PC+4, PC_Target", "core")]
    pipe = [p.block(n, d, x, 200, 140, 100, k, size=11) for x, (n, d, k) in zip(xs, labels)]
    for a, b in zip(pipe, pipe[1:]):
        p.wire(a, b, "", "core")
    rom = p.block("Instruction Memory", "Boot ROM (Secure core) or IMEM (Main core), outside the core", 40, 80, 220, 56, "mem")
    p.wire(pipe[0], rom, "instr_addr", "mem", exit=("0.25", "0"), entry=("0.25", "1"))
    p.wire(rom, pipe[0], "instr_rdata", "mem", exit=("0.75", "1"), entry=("0.75", "0"))
    dp = p.block("Data Port to AXI4-Lite Master", "data_addr, data_wdata, data_wstrb, data_we, data_re, data_rdata", 1000, 80, 330, 56, "bus")
    p.wire(pipe[6], dp, "Address, Data", "bus", exit=("0.25", "0"), entry=("0.1", "1"))
    p.wire(dp, pipe[6], "Read Data", "bus", exit=("0.6", "1"), entry=("0.75", "0"))
    haz = p.block("Hazard_Detection", "Load-use and CSR-use stall", 200, 400, 210, 60, "sec")
    fwd = p.block("Forwarding_Unit", "ForwardA / ForwardB, MEM before WB", 470, 400, 220, 60, "sys")
    csr = p.block("CSR_Unit (in MEM)", "Zicsr, mstatus, mie, mip, mtvec, mscratch, mepc, mcause, mtval. Trap decision", 800, 400, 340, 70, "core")
    p.wire(haz, pipe[3], "Stall, Bubble", "sec", exit=("0.5", "0"), entry=("0.3", "1"))
    p.wire(haz, pipe[0], "Hold PC", "sec", pts=[(305, 360), (110, 360)], exit=("0.3", "0"), entry=("0.5", "1"))
    p.wire(fwd, pipe[4], "ForwardA, ForwardB", "sys", exit=("0.5", "0"), entry=("0.3", "1"))
    p.wire(pipe[6], csr, "Instruction in MEM", "core", pts=[(1082, 340), (1000, 340)], exit=("0.5", "1"), entry=("0.5", "0"))
    p.wire(csr, pipe[0], "Trap / MRET Redirect (mtvec, mepc)", "core", pts=[(970, 560), (90, 560)], exit=("0.5", "1"), entry=("0.2", "1"))
    irq = p.block("Interrupt Lines", "irq_timer, irq_ext (level, high)", 1260, 400, 230, 60, "per")
    err = p.block("Bus Response Error", "data_err: SLVERR or DECERR", 1260, 490, 230, 60, "sec")
    stall = p.block("Bus Stall", "bus_stall freezes the whole pipeline", 1260, 580, 230, 60, "bus")
    wfi = p.block("WFI sleep", "wfi_sleep: pipeline held until an enabled interrupt. The Secure core clock can stop (Page 17)", 1260, 670, 230, 60, "sys")
    p.wire(irq, csr, "MTIP, MEIP", "irq", exit=("0", "0.5"), entry=("1", "0.3"))
    p.wire(err, csr, "mcause 5 (load), 7 (store)", "bad", exit=("0", "0.5"), entry=("1", "0.8"))
    p.text("Branch and jump are resolved in EX and flush IF/ID and ID/EX. Interrupts are taken only on an instruction that does not access memory, so a load or store is never cut or replayed.", 200, 620, 760, 50, 11)
    return p
