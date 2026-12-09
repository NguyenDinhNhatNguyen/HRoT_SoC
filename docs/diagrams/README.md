# Architecture diagrams and operation flowcharts

The file `HRoT_SoC_Diagrams.drawio` has 22 pages, open it with [draw.io](https://app.diagrams.net) or draw.io Desktop. Each page has a PNG image (2x resolution) in `png/` to insert directly into the report. Block names and wire names are in English, descriptions are in Vietnamese when needed. The labels inside the diagrams are in Vietnamese.

## Page list

| Page | Image | Content | Suggested chapter | Source |
| --- | --- | --- | --- | --- |
| 01 | `01_system_overview.png` | Overview of the Secure and Normal regions: Firewall, SPI, flash outside `SoC_Top` through 4 pins, Mailbox, IMEM, App Reset, Zeroization. | Overall architecture | `rtl/top/SoC_Top.v` |
| 02 | `02_memory_map.png` | Address map of the Secure bus, the APB slots and the Normal bus. The App ROM window `0x6000_0000` has been removed | Architecture, memory map | `docs/spec/SoC_Memory_Map.md` |
| 03 | `03_secure_bus_fabric.png` | AXI4-Lite Master, decoding of 9 slaves, APB bridge, bus error capture | Bus and interconnect | `SoC_Top.v`, `rtl/bus/` |
| 04 | `04_master_core.png` | 5-stage pipeline, Hazard, Forwarding, CSR_Unit, interrupts, `data_err`, WFI | RISC-V core | `rtl/top/RISCV_Core.v`, `rtl/core/` |
| 05 | `05_firewall.png` | Firewall: `held`, `zero_busy`, the App RAM and SPI register ports, decision table | Isolation of the two worlds | `rtl/bus/Firewall.v`, `SoC_Top.v` |
| 06 | `06_spi_and_flash.png` | SPI: registers, register master, reset on every release or hold of the Main core (Phát, 04/12), 4 pins, `SPI_Flash_ROM`, `CLKDIV` limit | Flash and boot | `rtl/periph/SPI.v`, `rtl/mem/SPI_Flash_ROM.v` |
| 07 | `07_syscsr_and_boot_guard.png` | SYSCSR: reset, RST_CAUSE, BUS_ERR, LOCK, Zeroization, BOOT_STATUS | Hardware security block | `rtl/periph/SYSCSR.v` |
| 08 | `08_secure_peripherals_and_interrupts.png` | UART0, WDT, PLIC-lite, Mailbox, interrupt path, WFI sleep | Peripherals | `rtl/periph/`, `SoC_Top.v` |
| 09 | `09_app_world.png` | Normal world: Main core, IMEM, its own AXI4-Lite bus, RAM, peripherals, SPI, interrupts | Isolation of the two cores | `SoC_Top.v` |
| 10 | `10_security_architecture.png` | Chain of trust (package read over SPI, HMAC, version, Firewall) and the protection layers, codes SR-01 to SR-18 | Security model | `docs/spec/Security_Model.md` |
| 11 | `11_secure_boot_flow.png` | Secure Boot flowchart, every error branch and the `SB_*` codes | Secure boot flow | `fw/secure_boot/secure_boot.c` |
| 12 | `12_tamper_and_lockdown_flow.png` | Corrupted boot, Boot Guard locks the Main core, erasing the App RAM and IMEM, which reset can open the lock, the tests | Flow under attack | `secure_boot.c`, `SYSCSR.v` |
| 13 | `13_mailbox_protocol_and_burst.png` | Ascon mailbox protocol: header over the one-word path, data over a 32-word burst, services of the Secure core | Mailbox and encryption | `docs/spec/Mailbox_Ascon_Protocol.md`, `rtl/periph/Mailbox.v` |
| 14 | `14_firewall_decision_and_port_owner.png` | Firewall open or closed decision and the owner order of the App RAM port | Isolation of the two worlds | `Firewall.v`, `SoC_Top.v` |
| 15 | `15_bus_transaction_and_error_flow.png` | One bus transaction, OKAY, SLVERR, DECERR, `BUS_ERR`, trap | Bus, error handling | `AXI4_Lite_Master.v`, `SoC_Top.v`, `SYSCSR.v` |
| 16 | `16_interrupt_and_trap_flow.png` | Interrupts, WFI and exceptions, trap entry, `trap_handler`, MRET | Core, firmware | `CSR_Unit.v`, `fw/startup/crt0.S` |
| 17 | `17_reset_and_power_flow.png` | POR, WDT, SW_RESET: which clears what, sleep and stopping the clock of the Secure core | Reset and power | `SYSCSR.v`, `Clock_Gate.v` |
| 18 | `18_verification_flow.png` | `make test` (40 steps), `regress.sh`, the FPGA flow for 10 kits | Verification | `sim/regress.sh`, `Makefile` |
| 19 | `19_kv260_pmod_j2.png` | Pmod J2 pins of the KV260: connector pin, net, FPGA pin, SoC port | FPGA, board loading | AMD schematic XTP682, `fpga/xilinx/kv260/kv260.xdc` |
| 20 | `20_vp_architecture.png` | Virtual Platform: the real Secure Boot firmware, `VP_Bus`, the targets, the parts not modeled | Virtual Platform | `vp/src/` |
| 21 | `21_fpga_testbed.png` | FPGA testbed: wrapper top, `SoC_Top`, `SPI_Flash_ROM`, 10 kits, loading and checking | FPGA | `fpga/`, `docs/project/PPA_FPGA.md` |
| 22 | `22_key_exchange_host_main_secure.png` | Key exchange Host - Main - Secure: HELLO, SERVER, FINISH, READY, then CMD and SEALED with the session key | Key exchange | `docs/spec/Mailbox_Ascon_Protocol.md` section 8, `fw/app/host_link.c`, `fw/secure_boot/mbox_service.c` |

## Figure conventions

| Color | Role |
| --- | --- |
| Green | RISC-V core |
| Purple | Memory (ROM, RAM) |
| Orange | SHA-256 |
| Red | Security block (Firewall, Boot Guard, error path) |
| Yellow | SYSCSR, Boot Guard, App world |
| Blue | Bus, peripherals |

Blocks are rectangular. A solid wire is a data or control path, a dashed wire is an interrupt, a return path or a minor detail. Page 01 writes "(Page NN)" under each large block to point to the detail page.

## Regenerate

The diagrams are generated by scripts in `gen/`, so when the RTL changes, edit the script and run it again:

```text
cd docs/diagrams/gen
python export.py            # rewrites the .drawio and 21 PNG images (needs draw.io Desktop)
python export.py --no-png   # writes only the .drawio
```

The environment variable `DRAWIO` sets the path to `draw.io.exe` if it differs from the default. If you edit by hand in draw.io, the next run of `export.py` will overwrite it, so edit the script or back up the hand edit first.

## Limits

- Redrawn on 04/12/2026 according to RTL `4da23c8` (with Phát's SPI reset) and firmware `secure_boot.c` at `bd8ccb7`. The flowcharts on pages 11, 12, 16 follow Phát's firmware, so check them again when he changes it.
- The figures in the diagrams (addresses, `SB_*` codes, test counts, cycle counts) come from the source files in the "Source" column, there are no new measurements. The Ascon cycle counts on page 13 come from `SoC_App_tb`.
- Spacing and position are stretched by the constants `SX`, `SY` in `gen/dlib.py` (group positions and sizes are multiplied by a factor, block sizes stay the same, blocks grow taller by themselves when the text is long). Wires use the functions `px`, `py` so that the bend points match the block edges. The layout was checked with images exported from draw.io Desktop, and pages 03, 08, 09, 13, 16 have only straight or once-bent lines.
- Not tried on any board, so pages 19 and 21 only describe the wiring and the checks.
