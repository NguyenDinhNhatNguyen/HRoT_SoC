# rtl/

Verilog-2001 RTL (readable by Quartus II 13.0sp1), shared by simulation, DE2 and Xilinx. Active-high, synchronous reset.

| Folder | Files | Notes |
| --- | --- | --- |
| `core/` | 26 blocks of the 5-stage RV32I core, with Zicsr and machine trap (`Sys_Decoder`, `CSR_Unit`, `Pipe_Reg`, P-09) | Phát |
| `bus/` | `AXI4_Lite_Master`, `AXI4_Lite_Slave_Template`, `AXI4_Lite_to_APB`, `APB_Decoder` | AXI interconnect with 1 master (Master core) – 6 slaves are in `SoC_Top.v` |
| `periph/` | `SYSCSR`, `UART`, `GPIO`, `TIMER`, `WDT`, `PLIC`, `Mailbox`, `Sync_FIFO` | APB slaves, 0 wait states. The Mailbox has two APB ports (Secure and App) |
| `mem/` | `Data_Memory` (RAM), `Dual_Port_ROM` (App ROM and Boot ROM, port B is read-only through AXI). Do not add a third read port: Quartus then does not infer M4K and drops the whole Master core | Read/write on the falling edge to infer M4K/BRAM |
| `crypto/` | `SHA256_Core`, `SHA256_Wrapper` | 66 cycles per block |
| `top/` | `RISCV_Core.v`, `SoC_Top.v` | `SoC_Top` uses `` `default_nettype none `` |

Address map: [docs/spec/SoC_Memory_Map.md](../docs/spec/SoC_Memory_Map.md). Adding a new file to an existing folder needs no script change: `sim/*.do` and `fpga/<vendor>/<kit>/build.tcl` take all `*.v` in `core`, `bus`, `periph`, `mem`, `crypto`.
