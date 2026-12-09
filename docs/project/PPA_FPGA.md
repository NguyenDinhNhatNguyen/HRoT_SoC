# FPGA PPA report (N-30)

> Measured on 07/11/2026 (Nguyên) on the same RTL, `VERIFY_GATE = 1`, test firmware from `dv/sw/mkhex.py`, 50 MHz clock. Original reports are in `fpga/reports/`.

## Summary

| | DE2 (Cyclone II) | Artix-7 (test kit) | Kria KV260 | DE10-Standard (Cyclone V) | DE10-Nano (Cyclone V) |
| --- | --- | --- | --- | --- | --- |
| Device | `EP2C35F672C6` | `xc7a35tcpg236-1` | `xck26-sfvc784-2LV-c` | `5CSXFC6D6F31C6` | `5CSEBA6U23I7` |
| Tool | Quartus II 13.0sp1 | Vivado 2025.2 | Vivado 2025.2 | Quartus II 13.0sp1 | Quartus II 13.0sp1 |
| Clock | 50 MHz | 50 MHz | 50 MHz exactly (PL0 from the PS IOPLL) | 50 MHz | 50 MHz |
| Speed | Fmax 54.07 MHz, setup slack +1.505 ns (computed from Fmax) | WNS +3.228 ns, estimated Fmax 59.6 MHz | WNS +5.517 ns, estimated Fmax 69.0 MHz | Fmax 62.74 MHz, setup slack +2.531 ns | Fmax 58.76 MHz, setup slack +1.838 ns |
| Hold | +0.391 ns (measured 27/10) | WHS +0.018 ns | WHS +0.011 ns | +0.216 ns | +0.265 ns |
| Logic | 10,982 LE (33%) | 6,137 LUT (29.50%) | 6,045 LUT (5.16%) | 4,643 ALM (11%) | 4,674 ALM (11%) |
| Registers | 4,925 (15%) | 4,401 FF (10.58%) | 4,365 FF (1.86%) | 5,148 | 5,190 |
| Memory | 135,168 bit M4K (28%) | 2.5 BRAM tiles (5%) | 2.5 BRAM tiles (1.74%) | 135,360 bit block RAM (2%) | 135,360 bit block RAM (2%) |
| DSP or embedded multipliers | 0 / 70 9-bit multipliers | 0 | 0 | 0 / 112 DSP | 0 / 112 DSP |
| Pins used | 52 | 25 | 8 (Pmod) | 25, not assigned | 25, not assigned |
| Total power (estimated) | 271.18 mW | 0.118 W | 2.542 W (with PS) | 473.40 mW | 474.09 mW |

Vivado estimated Fmax = 1000 / (20 − WNS) MHz, because Vivado does not print Fmax directly. DE2 slack = 20 ns − 1000 / Fmax.

DE10 measured on 25/11/2026. Both builds use `fpga/intel/de10/Data_Memory.v` instead of `rtl/mem/Data_Memory.v`, because Quartus 13.0sp1 builds the generic version with flip-flops on Cyclone V, so the design does not fit the chip. The replacement was compared with the original at block level (10,180 reads, 0 mismatches), and the full SoC was not simulated. The chip timing model is Preliminary, the pins are not assigned, and the device code is not checked against the board. Fmax and slack are taken at the slowest Slow model (Standard 85 °C, Nano 100 °C). Logic is counted in ALM, so it cannot be compared directly with the LE of DE2.

## Check build on 01/12/2026

After removing Boot_Verifier and Secure DMA and raising Secure ROM and RAM to 8 KB (commit `5375ec7`). Only resources and timing at 50 MHz were measured, power was not measured again. The other tables in this file are still the numbers of the old design.

| Kit | Device | Logic | Registers | Memory | Speed | Hold |
| --- | --- | --- | --- | --- | --- | --- |
| DE2 | `EP2C35F672C6` | 10,016 LE (30%) | 4,630 | 200,704 bit | Fmax 53.46 MHz, setup slack +1.296 ns | +0.391 ns |
| Artix-7 | `xc7a100tcsg324-1` | 5,379 LUT | 4,102 FF | 3.5 BRAM tiles | WNS +2.702 ns | +0.037 ns |
| KV260 | `xck26-sfvc784-2LV-c` | 5,302 LUT | 4,065 FF | 3.5 BRAM tiles | WNS +6.184 ns | +0.011 ns |
| DE10-Standard | `5CSXFC6D6F31C6` | 4,319 ALM | 4,821 | 200,896 bit | Fmax 59.08 MHz, setup slack +2.871 ns | +0.206 ns |
| DE10-Nano | `5CSEBA6U23I7` | 4,344 ALM | 4,815 | 200,896 bit | Fmax 53.76 MHz, setup slack +1.399 ns | +0.220 ns |

This time Artix-7 uses a different chip from the table above (35T), so they cannot be compared directly. Both DE10 builds have assigned pins (`fpga/intel/de10/de10_pins.tcl`) and use the top `DE10_Top.v`. Quartus 13.0sp1 does not produce a `.sof` file for these two chips, so loading the board needs a newer Quartus. Not tried on a board.

## Build after connecting IMEM (M1, 01/12/2026)

The Main core fetches instructions from IMEM. Same devices and measurement method as the section above.

| Kit | Logic | Registers | Memory | Speed | Hold |
| --- | --- | --- | --- | --- | --- |
| DE2 | 10,224 LE (31%) | 4,705 | 233,472 bit | Fmax 55.44 MHz, setup slack +1.596 ns | +0.391 ns |
| Artix-7 100T | 5,931 LUT | 4,475 FF | 4.5 BRAM tiles | WNS +2.791 ns | +0.026 ns |
| KV260 | 5,846 LUT | 4,439 FF | 4.5 BRAM tiles | WNS +5.278 ns | +0.016 ns |
| DE10-Standard | 4,371 ALM | 4,899 | 233,664 bit | Fmax 62.23 MHz, setup slack +2.509 ns | +0.203 ns |
| DE10-Nano | 4,410 ALM | 4,913 | 233,664 bit | Fmax 56.22 MHz, setup slack +2.213 ns | +0.303 ns |

IMEM reads on the rising edge, so each new instruction address costs 1 wait cycle. In `SoC_App_tb` (valid firmware), the Main core waits for an instruction in 202,909 of 365,782 cycles after release (55%).

## Build after IMEM reads ahead of the next instruction (01/12/2026)

In the same cycle that serves one instruction, IMEM also reads the next one and keeps the instruction being served in a register. Consecutive instructions no longer wait, and a jump waits 1 cycle.

| Kit | Logic | Registers | Memory | Speed | Hold |
| --- | --- | --- | --- | --- | --- |
| DE2 | 10,304 LE (31%) | 4,768 | 233,472 bit | Fmax 53.07 MHz, setup slack +1.157 ns | +0.391 ns |
| Artix-7 100T | 5,955 LUT | 4,538 FF | 4.5 BRAM tiles | WNS +2.926 ns | +0.021 ns |
| KV260 | 5,865 LUT | 4,502 FF | 4.5 BRAM tiles | WNS +5.085 ns | +0.012 ns |
| DE10-Standard | 4,446 ALM | 4,941 | 233,664 bit | Fmax 61.63 MHz, setup slack +2.674 ns | +0.197 ns |
| DE10-Nano | 4,452 ALM | 4,948 | 233,664 bit | Fmax 53.50 MHz, setup slack +1.307 ns | +0.238 ns |

The cycles the Main core waits for an instruction in `SoC_App_tb` (valid firmware) dropped from 202,909 of 365,782 (55%) to 51,700 of 365,780 (14%).

## Build after adding the Normal bus (M2, 01/12/2026)

The Main core has its own AXI4-Lite bus. Measured on the RTL of this commit, before merging the HMAC firmware (`020c804`), which only changed comments in the RTL.

| Kit | Logic | Registers | Memory | Speed | Hold |
| --- | --- | --- | --- | --- | --- |
| DE2 | 10,604 LE (32%) | 5,054 | 233,472 bit | Fmax 54.34 MHz, setup slack +1.597 ns | +0.391 ns |
| Artix-7 100T | 6,082 LUT | 4,846 FF | 5 BRAM tiles | WNS +2.654 ns | +0.012 ns |
| KV260 | 5,994 LUT | 4,813 FF | 5 BRAM tiles | WNS +5.698 ns | +0.012 ns |
| DE10-Standard | 4,580 ALM | 5,264 | 233,664 bit | Fmax 62.02 MHz, setup slack +3.809 ns | +0.186 ns |
| DE10-Nano | 4,588 ALM | 5,273 | 233,664 bit | Fmax 52.60 MHz, setup slack +0.988 ns | +0.234 ns |

## Build after removing GPIO0 and TIMER0 and adding BOOT_STATUS (01/12/2026)

Includes the core change for WFI (P-37, commit `aeedeb7`). The switches of Artix-7 and DE10 are now connected to GPIO1.

| Kit | Logic | Registers | Memory | Speed | Hold |
| --- | --- | --- | --- | --- | --- |
| DE2 | 10,181 LE (31%) | 4,889 | 233,472 bit | Fmax 53.95 MHz, setup slack +1.464 ns | +0.391 ns |
| Artix-7 100T | 5,916 LUT | 4,717 FF | 5 BRAM tiles | WNS +2.907 ns | +0.051 ns |
| KV260 | 5,834 LUT | 4,680 FF | 5 BRAM tiles | WNS +5.257 ns | +0.005 ns |
| DE10-Standard | 4,487 ALM | 5,129 | 233,664 bit | Fmax 62.00 MHz, setup slack +3.102 ns | +0.208 ns |
| DE10-Nano | 4,470 ALM | 5,186 | 233,664 bit | Fmax 53.89 MHz, setup slack +1.443 ns | +0.258 ns |

## Build after Firewall, SPI and mailbox buffers (M3 to M5, 02/12/2026)

Only DE2 and DE10-Nano were measured (the two kits with the tightest timing), with the same method as the sections above. The other kits are measured again in N-49. Power was not measured again.

| Kit | Step | Logic | Registers | Memory | Speed | Hold |
| --- | --- | --- | --- | --- | --- | --- |
| DE2 | Firewall (`a6833cf`) | not saved | not saved | not saved | Fmax 55.16 MHz | not saved |
| DE2 | SPI (`35b77a1`) | 10,859 LE (33%) | 5,146 | 233,472 bit | Fmax 54.67 MHz, setup slack +1.710 ns | +0.391 ns |
| DE2 | Mailbox burst (`bcc1ad1`) | 13,599 LE (41%) | 7,216 | 233,472 bit | Fmax 54.31 MHz, setup slack +1.314 ns | +0.391 ns |
| DE10-Nano | Firewall (`a6833cf`) | not saved | not saved | not saved | Fmax 58.37 MHz | not saved |
| DE10-Nano | SPI (`35b77a1`) | 4,776 ALM (11%) | 5,395 | 233,664 bit | Fmax 56.37 MHz, setup slack +2.073 ns | +0.259 ns |
| DE10-Nano | Mailbox burst (`bcc1ad1`) | 6,226 ALM (15%) | 7,414 | 233,664 bit | Fmax 59.22 MHz, setup slack +2.945 ns | +0.284 ns |

The two mailbox buffer areas (2 x 32 words, flip-flops with reset, combinational read) increase DE2 by 2,740 LE and 2,070 registers, and DE10-Nano by 1,450 ALM and 2,019 registers. If the ASIC area is too large, reduce them to 16 words (change the index and the address decoder in `Mailbox.v` together with the constant `MBOX_BURST_WORDS`, currently fixed at 32). Genus has not been run, so the area is unknown. Slack is recorded from the Quartus timing report. The DE10-Nano numbers do not match the formula 20 ns minus 1000 over Fmax from the section above, and the reason is not found.

## Final PPA of the two-zone architecture (N-49, 02/12/2026)

RTL of commit `e995287` (after Firewall, SPI, mailbox burst, removing the App ROM window, flash moved out of `SoC_Top`). 50 MHz clock, test firmware from `mkhex.py`. Not tried on any board. Power was measured again only for DE2-115, DE0-Nano and the Xilinx kits. The other Intel kits keep the old numbers from the sections above.

Intel kits (Quartus II 13.0sp1, slowest Slow model):

| Kit | Device | Logic | Registers | Memory | Speed | Hold | Total power (estimated) |
| --- | --- | --- | --- | --- | --- | --- | --- |
| DE2 | `EP2C35F672C6` | 13,508 LE (41%) | 7,173 | 233,472 bit | Fmax 53.64 MHz, setup slack +1.282 ns | +0.391 ns | not measured again |
| DE10-Standard | `5CSXFC6D6F31C6` | 6,186 ALM (15%) | 7,451 | 233,664 bit | Fmax 61.10 MHz, setup slack +3.633 ns | +0.217 ns | not measured again |
| DE10-Nano | `5CSEBA6U23I7` | 6,180 ALM (15%) | 7,445 | 233,664 bit | Fmax 55.79 MHz, setup slack +2.076 ns | +0.253 ns | not measured again |
| DE2-115 | `EP4CE115F29C7` | 13,812 LE (12%) | 7,269 | 233,472 bit (6%) | Fmax 53.66 MHz, setup slack +1.365 ns | +0.391 ns | 254.95 mW |
| DE0-Nano | `EP4CE22F17C6` | 13,818 LE (62%) | 7,269 | 233,472 bit (38%) | Fmax 56.58 MHz, setup slack +2.327 ns | +0.357 ns | 222.04 mW |

Xilinx kits (Vivado 2025.2):

| Kit | Device | Logic | Registers | Memory | Speed | Hold | Total power (estimated) |
| --- | --- | --- | --- | --- | --- | --- | --- |
| Artix-7 100T | `xc7a100tcsg324-1` | 7,270 LUT (11.47%) | 7,062 FF | 5 BRAM tiles | WNS +2.514 ns | +0.036 ns | 0.131 W |
| KV260 | `xck26-sfvc784-2LV-c` | 7,187 LUT (6.14%) | 7,024 FF | 5 BRAM tiles | WNS +4.935 ns | +0.014 ns | 2.545 W (with PS) |
| Basys 3 | `xc7a35tcpg236-1` | 7,253 LUT (34.87%) | 7,041 FF | 5 BRAM tiles | WNS +1.097 ns | +0.017 ns | 0.204 W |
| Arty S7-50 | `xc7s50csga324-1` | 7,248 LUT (22.23%) | 7,041 FF | 5 BRAM tiles | WNS +2.273 ns | +0.037 ns | 0.205 W |
| ZedBoard | `xc7z020clg484-1` | 7,244 LUT (13.62%) | 7,041 FF | 5 BRAM tiles | WNS +2.580 ns | +0.034 ns | 0.240 W |

DE0-Nano has less room left than before (62% LE, 46% before M5), because of the two mailbox buffer areas. DE2-115 and DE0-Nano use `fpga/intel/de10/Data_Memory.v`, and the device code is not checked against the board. The power numbers are estimates from PowerPlay ("Low" confidence) and from Vivado, not measurements.

## DE2 after M9: 16 KB Boot ROM (09/12/2026)

RTL of commit `d0c461b` (M9: Host channel on UART1, key exchange, Boot ROM from 8 KB to 16 KB), Quartus II 13.0sp1, Slow model, 50 MHz clock. Phát measured on behalf of Nguyên. The other kits were not measured again. Reports are in `fpga/reports/de2_fit_summary.txt`, `de2_fmax.txt`, `de2_power_summary.txt`.

| Kit | Logic | Registers | Memory | Speed | Hold | Total power (estimated) |
| --- | --- | --- | --- | --- | --- | --- |
| DE2 | 13,517 LE (41%) | 7,174 | 299,008 bit (62%) | Fmax 53.88 MHz, setup slack +1.279 ns | +0.391 ns | 328.59 mW |

Compared with the N-49 table (02/12): memory grows by 65,536 bit (exactly the 8 KB of added ROM), logic grows by 9 LE, and Fmax is almost unchanged. `RISCV_Core:master_core` is still in `hrot_de2.map.rpt`. Other Intel kits of the same family: DE0-Nano (608,256 bit) and DE2-115 still have enough memory, and DE1 already did not fit.

## Build with added new boards (01/12/2026)

RTL of commit `3db5f46`, Vivado 2025.2 (lin64), test firmware from `mkhex.py`, SoC clock 50 MHz. Not tried on any board.

Basys 3, Arty S7-50 and ZedBoard use `fpga/xilinx/digilent/` (MMCM from 100 MHz down to 50 MHz, pins assigned, produces a `.bit` file).

| Kit | Device | Logic | Registers | Memory | Speed | Hold | Total power (estimated) |
| --- | --- | --- | --- | --- | --- | --- | --- |
| Basys 3 | `xc7a35tcpg236-1` | 5,899 LUT (28.36%) | 4,696 FF | 5 BRAM tiles | WNS +2.500 ns | +0.028 ns | 0.204 W |
| Arty S7-50 | `xc7s50csga324-1` | 5,901 LUT (18.10%) | 4,696 FF | 5 BRAM tiles | WNS +1.866 ns | +0.016 ns | 0.205 W |
| ZedBoard | `xc7z020clg484-1` | 5,898 LUT (11.09%) | 4,696 FF | 5 BRAM tiles | WNS +2.255 ns | +0.029 ns | 0.240 W |

Measurement command, run after `make hex`, the three hex paths are absolute paths:

- Digilent board, in `fpga/xilinx/digilent`: `vivado -mode batch -source build.tcl -tclargs <basys3, arty_s7_50 hoặc zedboard> <boot.hex> <zero.hex> <app.hex>`

Original reports: `fpga/reports/<kit>_*.rpt`.

## DE2-115 and DE0-Nano (01/12/2026)

PPA only: the DE2 flow (top `DE2_Top`, Quartus II 13.0sp1) with the device code changed, no pin assignment, no programming file, not tried on a board, and the device code is not checked against the board. RTL of commit `e533a1c`, test firmware from `mkhex.py`, 50 MHz clock.

| Kit | Device | Logic | Registers | Memory | Speed | Hold | Total power (estimated) |
| --- | --- | --- | --- | --- | --- | --- | --- |
| DE2-115 | `EP4CE115F29C7` | 10,128 LE (9%) | 4,985 | 233,472 bit (6%) | Fmax 52.93 MHz, setup slack +1.106 ns | +0.140 ns | 235.25 mW |
| DE0-Nano | `EP4CE22F17C6` | 10,161 LE (46%) | 4,985 | 233,472 bit (38%) | Fmax 55.68 MHz, setup slack +2.039 ns | +0.175 ns | 197.27 mW |

DE2-115 and DE0-Nano use `fpga/intel/de10/Data_Memory.v` instead of `rtl/mem/Data_Memory.v`, because Quartus 13.0sp1 builds the generic version with flip-flops on Cyclone IV E (134,349 LE, more than the DE2-115 chip). Power is a PowerPlay estimate with "Low" confidence.

## Estimated power

These are estimates with the default toggle rate, not measurements, and the confidence reported by the tool itself is low. Use them only to compare designs with each other, not as the real power of the chip.

| Kit | Dynamic | Static | Other | Notes |
| --- | --- | --- | --- | --- |
| DE2 | 146.53 mW | 80.46 mW | I/O 44.19 mW | PowerPlay, vectorless, default toggle 12.5%. Ambient temperature 25 °C, computed junction temperature 26.6 °C. "Low" confidence |
| Artix-7 | 0.047 W | 0.070 W | | Vivado `report_power`. All dynamic power is in `soc`. "Low" confidence (I/O lacks activity information, internal nodes "Medium") |
| KV260 | 2.220 W | 0.322 W | | PS8 takes 2.208 W. The PL part of `soc` is only 0.011 W (Master core 0.003 W, SHA-256 0.003 W, App core 0.001 W). "Low" confidence |
| DE10-Standard | 52.06 mW | 410.07 mW | I/O 11.28 mW | PowerPlay, default toggle. Timing and power models are Preliminary, Quartus reports that HPS power is not counted. "Low" confidence |
| DE10-Nano | 52.04 mW | 410.80 mW | I/O 11.25 mW | Same as DE10-Standard |

The total power of KV260 is set by the PS processor (Zynq UltraScale+) and does not depend on the SoC of this project. When comparing with the ASIC, take only the `soc` part (0.011 W on KV260, 0.047 W dynamic on Artix-7). These two numbers differ because the two FPGA families differ in voltage, technology and how the tool estimates, so they cannot be compared directly with each other.

## How to measure again

| Step | Command | Where to get the numbers |
| --- | --- | --- |
| DE2 | `make de2` | `fpga/intel/de2/build/output_files/hrot_de2.fit.summary` (LE, registers, memory, pins), `hrot_de2.sta.rpt` (Fmax), `hrot_de2.pow.rpt` (power) |
| Artix-7 | `make xilinx` | `fpga/xilinx/artix7/build/utilization.rpt`, `timing_summary.rpt`, `power.rpt` |
| KV260 | `make kv260` | `fpga/xilinx/kv260/build/utilization.rpt`, `timing_summary.rpt`, `power.rpt` |
| DE10 | in `fpga/intel/de10`: `quartus_sh -t build.tcl <standard hoặc nano> <boot.hex> <zero.hex> <app.hex>` after `make hex` | `fpga/intel/de10/build/<bản>/output_files/hrot_de10.fit.summary`, `hrot_de10.sta.rpt`, `hrot_de10.pow.summary` |

Quick check after each DE2 measurement: memory must be 299,008 bit (from M9 on 04/12, 16 KB Boot ROM, measured 09/12. From M1 to M8 it is 233,472 bit) and `RISCV_Core:master_core` must be in `hrot_de2.map.rpt`. The 07/11 measurement passed both.

Virtex-7 is not measured: this machine has no Virtex-7 chip in Vivado. When a license is available, run the Artix-7 `build.tcl` with `-tclargs <device code>`.

GUI screenshots are in `docs/diagrams/gui/`: the first five configurations, then Basys 3 (`24_` to `27_`), Arty S7-50 (`28_` to `31_`) and ZedBoard (`32_` to `35_`).

## SDC for ASIC handover

The SDC skeleton is in `asic/SoC_Top.sdc`. The ASIC clock period and I/O delay are set by Phát (P-20, P-21) according to the PDK, and the file reports an error if the two variables `CLK_PERIOD_NS` and `IO_DELAY_NS` are not set. From 09/11 there is also a chip-level top `asic/ASIC_Top.v` (reset synchronizer) and `asic/ASIC_Top.sdc`. From 12/11 `ASIC_Top.sdc` needs only `CLK_PERIOD_NS`, and the input and output delays take 24% and 20% of the period. The first Genus numbers (12/11, 20 to 8 ns) are in `asic/README.md`.

## Not done yet

- There is no real power measured on a board. It needs a kit and a current meter, and is not in the current scope.
- The DE2 power numbers are not compared with the Altera spreadsheet (EPE).
