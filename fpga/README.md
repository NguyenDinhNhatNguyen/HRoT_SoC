# fpga/

All vendors use the same RTL in `rtl/`. Only the pin-wrapping top and the constraints differ. The two toolchains use separate `build/` folders, so they can run in parallel without conflicts.

| Folder | Content | Command |
| --- | --- | --- |
| `intel/de2/` | `DE2_Top.v`, `constraints.sdc`, `de2_pins.tcl`, `build.tcl` — Terasic DE2 (Cyclone II EP2C35F672C6), Quartus II 13.0sp1 | `make de2` |
| `intel/de10/` | `DE10_Top.v`, `de10_pins.tcl`, `constraints.sdc`, `build.tcl`, `Data_Memory.v` (RAM version that lets Quartus build block RAM on Cyclone V) — DE10-Standard (5CSXFC6D6F31C6), DE10-Nano (5CSEBA6U23I7), Quartus II 13.0sp1. Pins are assigned, Quartus 13.0sp1 does not produce a `.sof` for these two chips, not tried on a board | in that folder: `quartus_sh -t build.tcl <standard\|nano> [boot_hex] [ram_hex] [app_hex]` |
| `xilinx/artix7/` | `Xilinx_Top.v`, `constraints.xdc`, `build.tcl` — Artix-7 xc7a35t to try out the Vivado flow (no board), Vivado 2025.2 | `make xilinx PART=<part>` |
| `xilinx/kv260/` | `KV260_Top.v`, `kv260_bd.tcl`, `kv260.xdc`, `build_kv260.tcl`, `firmware/` — Kria KV260 (xck26-sfvc784-2LV-c), clock from the PS, PMOD pins from the AMD XDC, produces `kv260.bit`. See `xilinx/kv260/README.md` | `make kv260` |
| `xilinx/digilent/` | `S7_Top.v`, `build.tcl`, `basys3.xdc`, `arty_s7_50.xdc`, `zedboard.xdc` — Basys 3, Arty S7-50, ZedBoard, Vivado 2025.2, MMCM 100 → 50 MHz, produces `.bit` (not tried on a board). UART0: the USB-UART port of the board, except ZedBoard, which uses Pmod JA1 (TX), JA2 (RX) | in that folder: `vivado -mode batch -source build.tcl -tclargs <board> <boot.hex> <zero.hex> <app.hex>` |
| `reports/` | Saved reports: `de2_*.txt`, `de10std_*.txt`, `de10nano_*.txt` (fit, timing, power), `artix7_*.rpt`, `kv260_*.rpt`, `basys3_*.rpt`, `arty_s7_50_*.rpt`, `zedboard_*.rpt` (utilization, timing, power) | copied by hand from `<vendor>/<kit>/build/` |

By default, `make de2`, `make xilinx` and `make kv260` load the test firmware from `dv/sw/mkhex.py` (UART 115200 baud @ 50 MHz), while the DE10 `build.tcl` takes the real firmware in `fw/build/` by default. To load the real firmware on DE2 (`APP_HEX` is the signed App package `fw/build/app_firmware.hex`):
`make de2 BOOT_HEX=fw/build/firmware_imem.hex RAM_HEX=fw/build/firmware_dmem.hex APP_HEX=...`.

On DE2, `LEDR[7:0]` is `SYSCSR.BOOT_STATUS`, GPIO1 of the App world is `LEDG[8:1]` and `SW[13:8]`, and `LEDG0` lights up when the App is released. UART1 has no pins (DE2 has only one RS-232 port). On Artix-7 (no board), the switches connect to the GPIO1 inputs, and UART1 and the GPIO1 outputs have no pins. On DE10, `LED[4:0]` are the low 5 bits of `BOOT_STATUS`, `LED[6:5]` are the low 2 bits of GPIO1, `LED[7]` lights up when the App is released, the switches connect to the GPIO1 inputs, and UART1 has no pins. KV260 has only 8 Pmod pins, so UART0 and 5 LEDs use them, and GPIO1 and UART1 are not connected.

Latest measurements (02/12/2026, N-49, commit `e995287`, after the Firewall, SPI, mailbox buffer, removal of the App ROM window and moving the flash outside `SoC_Top`): DE2 13,508 LE, Fmax 53.64 MHz. DE10-Standard 6,186 ALM, 61.10 MHz. DE10-Nano 6,180 ALM, 55.79 MHz. Artix-7 100T WNS +2.514 ns, KV260 +4.935 ns, WNS of Basys 3, Arty S7-50 and ZedBoard: +1.097 ns, +2.273 ns and +2.580 ns. DE2-115 53.66 MHz and DE0-Nano 56.58 MHz are PPA-only measurements made with the DE2 flow and the device part number changed. All meet 50 MHz timing, not tried on a board. After M9 (16 KB Boot ROM), only DE2 was measured again on 09/12: 13,517 LE, 299,008 memory bits, Fmax 53.88 MHz, the other kits were not measured again. Each FPGA top also has an extra `SPI_Flash_ROM` as a fake flash, no real flash is connected yet. The full table, with estimated power, is in `docs/project/PPA_FPGA.md`. Testbed diagram: `docs/diagrams/png/21_fpga_testbed.png`.

`de2_pins.tcl` was cross-checked on 25/10/2026 (N-18): 52/52 pins match the pin table in the DE2 User Manual v1.3. Terasic has released manual 1.6, so check the pin table in that version before loading a board.

One folder per vendor, with one subfolder per kit inside. To add a new kit: create `<vendor>/<kit>/` with the pin-wrapping top, the constraint file and `build.tcl` (take `$root` as `../../..`), then add a target to the `Makefile`.
