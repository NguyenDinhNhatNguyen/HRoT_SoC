# Block diagram of the 5-stage RISC-V core datapath

> Owner: Phát (P-07). Updated: 07/11/2026 (cross-checked with page 04 of the diagram set N-31), 26/10/2026 (added the CSR and trap part of P-09). RTL: `rtl/core/`, stages are assembled in `rtl/top/RISCV_Core.v`.

![Block diagram of the 5-stage datapath](img/core_datapath_5stage.webp)

## Blocks in the diagram and the matching RTL modules

| Stage | Block in the diagram | RTL module | Note |
| --- | --- | --- | --- |
| IF | PC, PC_Plus_4, Instruction_Memory | `IF_Stage` (`PC`, `PC_Plus_4`) | Instruction_Memory is outside the core, connected through `instr_addr` / `instr_rdata` (Boot ROM in `SoC_Top`) |
| IF/ID | IF_ID_Reg | `IF_ID_Reg` | Holds on stall, inserts a NOP on flush |
| ID | Control_Unit, Register_File, Extend | `ID_Stage` (`Control_Unit` = `Main_Decoder` + `ALU_decoder`, `Register_File`, `Extend`) | Register_File is written at WB, with a same-cycle write-read bypass |
| ID/EX | ID_EX_Reg | `ID_EX_Reg` | Flushed into a bubble on a branch or load-use |
| EX | ALU_Mux, ALU, Branch_Unit, PC_Target | `EX_Stage` (`ALU_Mux`, `ALU`, `Branch_Unit`, `PC_Target`) | Branch decision is made at EX (`PCSrc_EX`) |
| EX/MEM | EX_MEM_Reg | `EX_MEM_Reg` | Also carries `funct3` for byte/half load/store |
| MEM | Data_Memory | `MEM_Stage` | Data_Memory is outside the core, connected through `data_addr` / `data_wdata` / `data_wstrb` / `data_rdata` (AXI4-Lite bus in `SoC_Top`). `MEM_Stage` replicates the byte/half on store and sign-extends on load |
| MEM/WB | MEM_WB_Reg | `MEM_WB_Reg` | |
| WB | Result_Mux | `WB_Stage` (`Result_Mux`) | Selects ALU / load data / PC+4 / PCTarget |
| — | Hazard_Unit | `Hazard_Detection` | Detects load-use |
| — | Forwarding_Unit | `Forwarding_Unit` | ForwardA / ForwardB for EX, MEM has priority over WB |
| ID | (not in the diagram, P-09) | `Sys_Decoder` | Decodes SYSTEM instructions (Zicsr, ECALL, EBREAK, MRET, WFI) and detects illegal instructions. An illegal instruction has all its effects turned off (register write, memory, branch) and causes a trap only when it reaches MEM |
| IF/ID, ID/EX, EX/MEM | (not in the diagram, P-09) | `Pipe_Reg` | Side registers that carry the `valid` bit, CSR/trap information and the PC down to MEM, with the same stall/flush rules as the main pipeline registers |
| MEM | (not in the diagram, P-09) | `CSR_Unit` | Machine CSRs (`mstatus`, `misa`, `mie`, `mip`, `mtvec`, `mscratch`, `mepc`, `mcause`, `mtval`, `mhartid`…) and the trap decision on the instruction at MEM, including an access fault on `data_err` (P-24, `mcause` 5/7, `mtval` = address) |

## Pipeline control signals (per `RISCV_Core.v`)

| Signal | Source | Effect |
| --- | --- | --- |
| `LoadUseStall` | `Hazard_Detection` (load at EX, the instruction at ID reads that same register) | Holds the PC and IF/ID, inserts a bubble into ID/EX |
| `PCSrc_EX` | `Branch_Unit` (taken branch, JAL, JALR) | PC jumps to `PCTarget_EX`, flushes IF/ID and ID/EX |
| `bus_stall` | Outside the core (`SoC_Top`: `(data_we \| data_re) & ~resp_valid`) | Freezes the whole pipeline: PC, IF/ID, ID/EX, EX/MEM, MEM/WB |
| `instr_stall` | Outside the core (R8, 07/11). `SoC_Top` ties it to 0 because the ROM returns data within the same cycle | `instr_rdata` is not valid yet: like a load-use stall, the PC and IF/ID hold, ID/EX gets a bubble, EX/MEM/WB keep running. A redirect still has priority |
| `ForwardA`, `ForwardB` | `Forwarding_Unit` | Select the EX operand from the register, MEM (`ForwardResult_MEM`) or WB (`Result_WB`) |
| `trap_redirect` | `CSR_Unit` (trap or MRET at MEM, only when not `bus_stall`) | PC jumps to `mtvec` (trap) or `mepc` (MRET), flushes IF/ID, ID/EX and turns the instruction leaving EX into a bubble. Has priority over `PCSrc_EX` |
| `trap_kill` | `CSR_Unit` (trap) | Cancels the instruction at MEM: no register write. An interrupt is taken only on a valid instruction that does not access memory, so no bus transaction is cut or repeated |
| `wfi_sleep` | `CSR_Unit` (WFI at MEM, no interrupt that is both pending and enabled in `mie` yet, P-37) | Together with `bus_stall` forms `core_stall`, holds the whole pipeline as when the bus waits. Also the output port of `RISCV_Core` for stopping the clock (P-38) |
| `LoadUseStall` for CSR instructions | `Hazard_Detection` with `MemRead_EX \| csr_op_EX` | A CSR instruction has its result at MEM like a load instruction, and a dependent instruction right after it waits 1 cycle |

## Where the diagram differs from the RTL (proposals for redrawing)

The diagram is correct at block level. The following points are simplified compared with the RTL, so fix them in the drawing for the final report (Weeks 14–16):

1. **Source of stall/flush:** the diagram has the Hazard_Unit control all pipeline registers. In the RTL, `Hazard_Detection` only produces `LoadUseStall`. The flush on a branch comes from `Branch_Unit` (`PCSrc_EX`), and the freezing of EX/MEM and MEM/WB comes from `bus_stall` outside the core.
2. **Missing feedback paths:** EX → IF (`PCTarget_EX`, `PCSrc_EX`), WB → Register_File (`Result_WB`, `Rd_WB`, `RegWrite_WB`), and the forwarded data from EX/MEM and MEM/WB back to EX.
3. **Memory:** Instruction_Memory and Data_Memory are drawn inside the IF and MEM stages. In the RTL these two blocks are outside the core (Boot ROM and the AXI4-Lite bus of `SoC_Top`), so draw them at the edge of the stage, connected through the core ports.
4. **Leftover label:** the arrow MEM → MEM_WB_Reg still has the text "Text".
5. **Inputs of the Hazard_Unit and Forwarding_Unit** (`MemRead_EX`, `Rd_EX`, `Rs1/Rs2`, `Rd_MEM`, `Rd_WB`, `RegWrite_*`) are not drawn.
6. **The P-09 part (26/10):** `Sys_Decoder`, `CSR_Unit`, the side `Pipe_Reg` registers, the `irq_timer`/`irq_ext` ports and the `trap_redirect` path back to IF are not in the figure. The `data_err` port into `CSR_Unit` (P-24, 04/11) is not there either.

Since 05/11 there is a new drawing at block level: page 04 of the diagram set (`docs/diagrams/png/04_master_core.png`, drawn by Nguyên for N-31, generated from `docs/diagrams/gen/pg_arch2.py`). This page has resolved point 1 (Hazard_Detection only holds the PC and inserts a bubble, `bus_stall` is drawn separately), point 3 (the instruction memory and the data port are outside the core), point 4 and point 6 (Sys_Decoder, CSR_Unit, `irq_timer`/`irq_ext`, the redirect of trap and MRET, `data_err`), and only the side `Pipe_Reg` registers are not drawn yet. For points 2 and 5 (the feedback paths EX → IF, WB → Register_File, the forwarded data, the inputs of Hazard_Detection and Forwarding_Unit), page 04 only states them in text. The report uses page 04 for the block-level figure, and a new drawing is needed only if a signal-level figure is wanted.
