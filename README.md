# HRoT_SoC

**Project 2 / Đồ án 2 (CE206).** The submitted version is the tag `do-an-2-final`.

Asymmetric dual-core RISC-V SoC with physical isolation and secure boot (Hardware Root of Trust & Secure Boot).
Two separate zones: the **Secure** zone (Secure core, Secure ROM, Secure RAM, SHA-256, WDT, debug UART) holds the keys and decides
whether the **Main** core (Normal zone: IMEM, RAM, UART1, GPIO1, TIMER1) may run.

## Features

- **Secure Boot:** the Secure core reads the firmware package of the Main core (`fw/hal/fw_image.h`: header, instructions, tag) from flash over SPI into Secure RAM, checks
  the HMAC-SHA256 with the key in Secure ROM (using the hardware SHA-256) and checks the version, copies the instructions into IMEM and the data
  (`.rodata`, `.data` of the App) into App RAM through the Firewall, then releases the Main core.
  If the firmware is wrong, Boot Guard holds the Main core in reset until power is cycled and clears its RAM and IMEM.
- **Isolation:** the Main core has its own AXI4-Lite bus, and an access to a wrong address traps. It fetches instructions only from IMEM, cannot write IMEM
  and cannot reach the Secure bus. The Secure core touches App RAM and SPI only through the Firewall, while the Main core is still held in reset.
- **Mailbox encryption:** the Main core asks the Secure core to encrypt or decrypt with Ascon-AEAD128 (NIST SP 800-232), the key stays only on the
  Secure side (`docs/spec/Mailbox_Ascon_Protocol.md`).
- **Host channel:** an external machine talks to the Main core over UART1, and the Main core forwards to the Secure core through the mailbox. The two sides
  handshake with HMAC-SHA256 using a shared root key, the Ascon session key stays only in the Secure core, and an old command packet is rejected. The boot epoch
  is kept in Secure RAM, so a recorded session cannot be replayed after the SoC resets (`Mailbox_Ascon_Protocol.md` section 8,
  dummy Host `fw/tools/kx_host.py`).
- **Power reduction:** the Secure core sleeps with WFI while waiting and can stop its clock (`CORE_CLOCK_GATE`, enabled in the ASIC build). The early warning flag
  of the WDT wakes it in time to kick the WDT.
- **Verification:** unit TBs, UVM, self-checking programs for the core, host tests for the firmware, whole-SoC TBs with real firmware and the
  attack tests (modified firmware or data, modified header, wrong length, an old firmware with a correct signature, a Main core that is taken over and attacks
  the Secure addresses, the Firewall, SPI and the Ascon service, replay of a Host session after reset), SystemC Virtual Platform, coverage.

## Setup

Runs in WSL2 (Ubuntu). Required tools:

| Tool | Used for | Notes |
| --- | --- | --- |
| `riscv64-unknown-elf-gcc` (multilib rv32i/ilp32), `cmake`, `python3` | `make fw`, host tests | CSR instructions need `-march=rv32i_zicsr` |
| SystemC 2.3.3 or 2.3.4 | `make vp`, the VP step of `make test` | set `SYSTEMC_HOME`. The shell of `make` does not read `~/.bashrc`, so pass it directly on the command line |
| QuestaSim (Windows) | `make test`, `make cov`, `make sim-*` | path of `vsim.exe` through the variable `QUESTA` |
| Quartus II 13.0sp1, Vivado 2025.2 (Windows) | FPGA build | variables `QUARTUS`, `VIVADO` |
| Cadence Genus, Innovus, Tempus, Conformal, Xcelium | ASIC flow | only on the school server |

The default values of `QUESTA`, `QUARTUS`, `VIVADO` are at the top of the `Makefile`. Example of running the regression:

```bash
make fw
SYSTEMC_HOME=/usr/local/systemc-2.3.4 QUESTA=<path to vsim.exe> make test
```

## Commands

| Command | Purpose |
| --- | --- |
| `make test` | Full regression with QuestaSim + SystemC (40 steps: unit TBs, core, UVM, host tests of the firmware, APB peripherals, SPI, Firewall, IMEM, SRAM wrapper, SoC secure boot, real firmware of both cores, attack tests, interrupts, ASIC top `ASIC_Top`, VP). Logs in `build/logs/` |
| `make cov` | Coverage on QuestaSim (code coverage and covergroups of the core, SHA-256, APB), report in `build/cov/` |
| `make -C fw/hal/test test` | Host tests of the firmware: drivers, Secure Boot, HMAC, Ascon, mailbox protocol, ROM image, SHA-256 HAL (add `crosscheck`, `rv32`) |
| `make sim-unit` | 11 unit testbenches of the core |
| `make sim-core TB=RISCV_Core_tb` | Core simulation (default `RISCV_Core_prog_tb`: ISA, trap, Ascon on the core, 4 stall and clock modes) |
| `make sim-uvm TEST=<test> SEED=<n>` | UVM AXI4-Lite (default `axi4_lite_full_test`) |
| `make sim-soc` / `make sim-ip` | Simulation of the whole SoC / APB peripherals (SYSCSR, UART, GPIO, TIMER, WDT, PLIC, Mailbox) |
| `make sim-ram` / `make rom-images` + `make sim-rom` | SRAM wrapper of the ASIC build / ROM built as logic from the firmware hex file |
| `make vp` | SystemC Virtual Platform running the HAL and the real Secure Boot firmware (valid firmware and modified firmware) |
| `make fw` | Build the Secure and App firmware (`fw/build/firmware_imem.hex`, `firmware_dmem.hex`, `app_firmware.hex` is the signed App package) |
| `make de2`, `make xilinx PART=<part>`, `make kv260` | FPGA build for DE2, trial Artix-7, Kria KV260. The DE10, Basys 3, Arty S7-50 and ZedBoard kits are built with scripts in their own folders (see `fpga/README.md`) |
| `make asic-yosys` | Preliminary ASIC numbers of `SoC_Top` with Yosys + NanGate45 in docker |
| `make asic-genus`, `asic-genus-sweep`, `asic-lec`, `asic-gls`, `asic-innovus`, `asic-sta` | ASIC flow of `ASIC_Top` with GPDK45, runs only on the school server (see `asic/README.md`) |

Conventions: work only on the `main` branch, run `make test` before pushing. The official RTL simulation uses QuestaSim
(the Makefile calls Questa, Quartus and Vivado on Windows through WSL interop). Each testbench prints one summary line in English
(`... RESULT: PASS|FAIL`, `SUMMARY ...`, `TEST PASSED`) for `sim/regress.sh` to read. The keys in `fw/secure_boot/fw_key.h` and
`mbox_key.h` are only test keys because the repo is public.

## Structure

```text
HRoT_SoC/
├── rtl/            RTL shared by simulation, FPGA and ASIC (see rtl/README.md)
│   ├── core/       5-stage RV32I core, with Zicsr, machine trap, WFI
│   ├── bus/        AXI4-Lite master/slave, AXI→APB bridge, APB decoder, Firewall
│   ├── periph/     SYSCSR, UART, GPIO, TIMER, WDT, PLIC-lite, Mailbox, SPI, FIFO, clock gate
│   ├── mem/        Boot ROM, RAM, dual-port ROM, `SPI_Flash_ROM` (SPI flash model holding the App package, placed outside `SoC_Top`), IMEM, SRAM wrapper and logic ROM for ASIC
│   ├── crypto/     SHA-256 core and AXI wrapper
│   └── top/        RISCV_Core.v, SoC_Top.v
├── dv/             verification (see dv/README.md)
│   ├── tb/         core and whole-SoC testbenches, tb/soc/ APB peripherals, tb/mem/ memories
│   ├── agents/ env/ tests/   UVM environments for AXI4-Lite, SHA-256 and APB
│   ├── tests/asm/ tests/c/   self-checking programs for the core and SoC (assembly, C)
│   ├── models/     SRAM macro models for simulation
│   └── sw/         mkhex.py: hand-written test firmware for SoC_Top_tb and FPGA
├── fw/             firmware (see docs/guides/Dev_Guide.md)
│   ├── hal/        HAL for SHA-256, HMAC, Ascon, UART/GPIO/Mailbox/WDT/SPI drivers, mailbox framing, host tests (hal/test/)
│   ├── secure_boot/  Secure Boot and mailbox service of the Secure core, test keys
│   ├── app/        demo firmware of the Main core
│   ├── startup/    crt0
│   └── tools/      signing the App package, building the Boot ROM image, logic ROM
├── vp/             SystemC/TLM-2.0 Virtual Platform (see vp/README.md)
├── sim/            Questa scripts, regress.sh, cov.sh, run_vp.sh
├── fpga/           pin wrapper tops, constraints, build scripts and FPGA reports (see fpga/README.md)
├── asic/           chip-level top ASIC_Top, SDC, Yosys and Cadence flows (see asic/README.md)
└── docs/           documents (see docs/README.md)
```

## Documents to read first

- [docs/guides/Dev_Guide.md](docs/guides/Dev_Guide.md): task split, conventions, how to run
- [docs/spec/SoC_Memory_Map.md](docs/spec/SoC_Memory_Map.md): address and register map, boot sequence
- [docs/spec/Security_Model.md](docs/spec/Security_Model.md): security model, requirements and traceability to tests
- [docs/spec/Mailbox_Ascon_Protocol.md](docs/spec/Mailbox_Ascon_Protocol.md): mailbox protocol for Ascon
- [docs/diagrams/](docs/diagrams/README.md): set of architecture diagrams and flowcharts (draw.io). The labels inside the diagrams are in Vietnamese.

## Known limits and open items

- Security limits L1 to L18 are listed in [docs/spec/Security_Model.md](docs/spec/Security_Model.md). The main ones: the HMAC key is a test key kept in the Boot ROM, a power loss resets the boot epoch on the FPGA (nonce reuse, L16 and L18), and there is no glitch or physical attack protection.
- Clock tree skew of the ASIC run is 122 ps, above the 80 ps target (C-02). Timing signoff still passes. This is accepted as a known limit.
- `asic/pnr/run_all.tcl` can end the route with negative setup slack. The 09/12/2026 run needed one manual ECO, see [docs/project/ASIC_Flow.md](docs/project/ASIC_Flow.md).
- The Mailbox buffers hold 32 words. Reduce them to 16 words only if the ASIC area is too large.
- The Secure core sleeps with WFI. Waking the Main core on a UART1 RX interrupt is not done.
- The Host link over a real serial port is not tested. `DE2_Top.v` leaves UART1 unconnected because the board has one RS-232 port.
- Power numbers of the FPGA are PowerPlay estimates, not measurements.
- Task IDs such as P-37 or N-30 in comments and documents refer to the task list of the project, kept in the git history.

Progress and the interfaces between the two people are tracked in the Google Sheet "Tiến độ Kiến trúc hai vùng" (Two-Zone Architecture Progress) (link in `docs/README.md`).
