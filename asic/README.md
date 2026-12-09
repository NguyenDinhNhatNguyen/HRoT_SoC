# asic/

Starting point for the ASIC flow (Genus, Innovus) of Phát (P-20, P-21).

| File | Content |
| --- | --- |
| `SoC_Top.sdc` | SDC skeleton for `SoC_Top`: one clock `clk`, false path for the asynchronous inputs, `set_output_delay` for the outputs |
| `ASIC_Top.v`, `ASIC_Top.sdc` | Chip-level top wrapping `SoC_Top` (Phát, 09/11): reset synchronizer with asynchronous assert and 2-flop synchronous release from pin `rst_pad_n`, as `DE2_Top` does on the FPGA. The accompanying SDC times the internal `reset_system` (after the synchronizer), scaled as in Lab 01 since 12/11 and needing only the variable `CLK_PERIOD_NS`. Test: `dv/tb/ASIC_Top_tb.sv` (`set TB ASIC_Top_tb; do run_fw.do`), part of `make test` since 11/11 |
| `run_yosys.sh`, `yosys/` | Trial run of Yosys + NanGate45 for `SoC_Top` in docker to get preliminary numbers (`make asic-yosys`). The memories are black boxes (`yosys/mem_bb.v`) |
| `genus/` | Genus flow for `ASIC_Top` with GPDK45, runs only on the school server (`make asic-genus`, Phát, 12/11). `sweep.sh` sweeps the period, `save.sh` copies the Genus, sweep and GLS reports. See section "Running Genus on the school server" |
| `gls/`, `macro_info.sh` | Gate-level simulation with Xcelium (`make asic-gls`), reading the SRAM macro data (`make asic-macro-info`) (Phát, 13/11, running on the server since 18/11). Since 16/11 `gls/run.sh` also accepts the `SRAM=1 ROM=1` netlist |
| `rtl/mem/RAM_Macro_*.v`, `dv/models/sram_macro_model.v` | SRAM wrappers on the `sram_2k_macro` macro (Nguyên, 16/11, phase 1): at first two 4 KB RAMs, since 01/12 an 8 KB Secure RAM (2 macros), a 4 KB App RAM and a 4 KB IMEM, 4 macros in total. Enabled with `make asic-genus SRAM=1 ROM=1` and `make asic-lec SRAM=1 ROM=1`, off by default. The macro model is for simulation only (`make sim-ram`, `make test`). The ROM is logic generated from hex files (`make rom-images`, `rtl/mem/ROM_Logic.v`, enabled with `ROM=1`), Phase 2, 16/11. Since M7 only the Boot ROM is on chip (16 KB since M9), the App ROM is an off-chip flash. Details in `docs/project/ASIC_Flow.md` |
| `lec/`, `pnr/`, `sta/`, `save_reports.sh` | Draft scripts for LEC (Conformal), Innovus and Tempus (Nguyên, 15/11), based on the flow already run for RV32i-SoC, run on HRoT_SoC on 18/11, 25/11 and 04/12. Steps, acceptance gates and open items in `docs/project/ASIC_Flow.md` |

`SoC_Top.sdc` does not hard-code the clock period and the I/O delay: the two variables `CLK_PERIOD_NS` and `IO_DELAY_NS` must be set before `source`, otherwise the SDC reports an error. The ports are taken from `rtl/top/SoC_Top.v`. The Genus and Innovus flows use `ASIC_Top.sdc`, which needs only `CLK_PERIOD_NS` (`synth.tcl` sets it from the variable `PERIOD`), with the I/O delay scaled to the period as in Lab 01 (input 24%, output 20%, see section "Running Genus on the school server"). The chosen period is 11 ns: a sweep from 12 to 6 ns on 18/11, then selected with the 10% margin rule, used for the runs of 25/11, 04/12 and 09/12 (P-33). The initial proposed value of 20 ns (09/11) was only for the first trial run. The inputs are treated as asynchronous following the FPGA constraints (`fpga/intel/de2/constraints.sdc`), to be rechecked once the ASIC pad ring exists, especially `reset_system` (the FPGA top synchronizes it before it enters `SoC_Top`).

The FPGA measurements for comparison are in `docs/project/PPA_FPGA.md`.

## Rules for running the ASIC flow

This repo is public, so the GPDK45 PDK files and every file built from them (`.gds`, `.spef`, netlist) must never go into the repo.

| Rule | Detail |
| --- | --- |
| Commit text reports only | Timing, area and DRC reports as `.rpt` or `.txt` |
| Do not commit files built from the PDK | Cell libraries (`.lib`, `.lef`, `.tf`, `.captbl`), netlists, `.spef`, `.sdf`, `.gds`, `.def`. `.gitignore` blocks these extensions in the whole repo, plus the folder `PDK_GPDK45/` (since 12/11). Do not use `git add -f` |
| The GPDK45 library stays on the school server | Do not copy it to a personal machine or the repo. The path is set by the variable `PDK_DIR` (default `~/PDK_GPDK45`) |
| Genus, Innovus, Tempus run only on the school server | The Docker image `hpretl/iic-osic-tools` on Nguyên's machine is an open-source toolset (Yosys, OpenROAD, OpenSTA) and has no Cadence tools |
| Yosys numbers with NanGate45 are preliminary only | State clearly that they are from Yosys and an open library, and do not use them in place of Genus numbers in the official report |

## Preliminary Yosys + NanGate45 numbers (07/11/2026)

Run with `make asic-yosys` in WSL, needs the container `hpretl/iic-osic-tools` to be running (Yosys 0.70, OpenSTA 3.1.0). The NanGate45 library is at `~/eda/designs/nangate45/` (sha256 checked, not copied into the repo). The text results are in `asic/out_yosys/` (ignored by `.gitignore`).

| Metric | Value |
| --- | --- |
| Cell count (including flip-flops and 4 black boxes) | 41,060 |
| Logic area (excluding memories) | 72,012 µm² |
| Flip-flops | 7,004 (`DFF_X1` 6,386, `DFFR_X1` 618) |
| Memories (black box) | 4 blocks of 4 KB, 16 KB in total, no area |
| Slowest flop-to-flop path | 4.022 ns minimum period, F_max 249 MHz (20 ns clock, slack +15.978 ns) |
| Input to flop, flop to output | 0.114 ns, 3.739 ns |

Two consecutive runs give the same area and flop count.

The slowest path starts from an internal reset flop with fanout 893 and a slew of 1.43 ns, which means the reset tree is not buffered yet. Genus and Innovus will buffer this tree (`ASIC_Top.sdc` has `set_max_fanout` for that), so the real F_max may be higher. The reset path of type recovery also measures slack +17.505 ns, no violation.

Limits, a trend only:

- NanGate45 is an open library, not GPDK45, and Yosys differs from Genus.
- The memories are black boxes: no memory area, paths through the memories are not timed, and `Data_Memory` loses the 32 AND gates of `MemRead`. The real ASIC area must add the SRAM macros.
- Minimal SDC: I/O delay is 0, there is no `set_max_transition` or `set_max_fanout`, no wires are set, the clock is ideal.
- 7,004 flip-flops is more than the 4,925 registers of Quartus on the DE2. Most are the register file: one `Register_File` gives 1,024 flip-flops in Yosys (measured separately, `$_DFFE_PP_`), two cores give 2,048. Quartus puts the register file into M4K, so the DE2 memory is 135,168 bit = 131,072 bit of the 4 memories plus 4,096 bit (2 cores, each with 2 copies for 2 read ports). The difference is 7,004 − 4,925 = 2,079. The remaining 31 flip-flops come from the different conditions (checked by Phát on 09/11): Quartus synthesizes `DE2_Top`, where `gpio1_i[7:6]` is tied to 0 and `uart1_rx` is tied to 1, so the synchronizer flops and the flops behind them become constants and are removed, while the Yosys number above is for `SoC_Top` with the pins left free. Synthesizing `DE2_Top` with Yosys gives 6,921 flip-flops, minus the 2,048 of the register file leaves 4,873, which is 52 fewer than Quartus (about 1%), because the two tools merge and duplicate registers differently.
- Yosys reports `check` with no combinational loop, no multi-driver pin or undriven pin (0 issues), no inferred latch, and only one warning: the SHA-256 memory `W` (16 × 32 bit) becomes registers.
- No equivalence check of the netlist against the RTL. Flip-flop names are lost after synthesis so an automatic comparison cannot match them, and the netlist needs a behavioral model of the NanGate45 cells to simulate. This is left to LEC (Conformal) on the school server.

## School SRAM macro

Pins of `sram_2k_macro`: `CLK`, `CEN`, `WEN`, `A[9:0]`, `D[31:0]`, `Q[31:0]`. One address port, which means a single-port read-write memory (1RW) 1,024 words of 32 bit deep (4 KB). 16 KB is 4 macros.

| `SoC_Top` memory | Ports needed | Mapping to the macro |
| --- | --- | --- |
| `master_ram`, `app_ram` (`Data_Memory`) | 1 read-write port, with `wstrb` | Fits one macro, needs a wrapper for the byte enable (the macro has no matching pin) |
| `boot_rom` (`Dual_Port_ROM`) | 2 simultaneous read ports (A: instruction fetch, B: AXI). The App ROM is no longer on chip since 02/12 (M7): it is an off-chip flash, connected through 4 SPI pins (`spi_sck`, `spi_cs_n`, `spi_mosi`, `spi_miso`), and the testbench has `SPI_Flash_ROM` | A macro has only one port, so it needs two macros with the same content, or time-shared access (a design change) |

The area, the access time and the blocking metal layers of the macro are not known yet: these numbers are in the `.lib` and `.lef` on the server. The macro gives `Q` in the next cycle, unlike the current falling-edge read memory. Phát confirmed on 09/11: the core already tolerates this delay per I-09, no further fix is needed. At the instruction port the uncore holds `instr_stall = 1` during the wait cycle for `Q`, at the data port it holds `bus_stall = 1`. The rest belongs to the uncore: the byte enable wrapper for the RAM, and for the two-port ROM either two macros with the same content or one time-shared macro (the core waits with `instr_stall` while the AXI port is reading, Boot_Verifier was removed 01/12).

## Running Genus on the school server (P-20)

Written 12/11/2026 for HRoT_SoC only (top `ASIC_Top`, SDC `ASIC_Top.sdc`, results in `asic/`). School server, Genus 21.10, PDK at `~/PDK_GPDK45`. First run on the server on 12/11/2026, results in section "Genus results" below.

| File | Content |
| --- | --- |
| `genus/config.tcl` | PDK paths. Default `~/PDK_GPDK45`, changed with the environment variable `PDK_DIR`. Bans `BUFX2`, `CLKBUFX2` (cells twice as tall) |
| `genus/synth.tcl` | Synthesis of `ASIC_Top`: pre-synthesis checks, `syn_generic`, `syn_map`, `syn_opt` (effort medium), reports. Bans scan flops (`SDFF*`, `SEDFF*`, `SMDFF*`), keeps every flop so LEC matches 1:1, `ideal_seq_async_pins false` to buffer the reset tree |
| `ASIC_Top.sdc` | Constraints shared by Genus, Innovus, Tempus |

Conditions (scaled as in Lab 01):

| Item | Value |
| --- | --- |
| Clock | `PERIOD` (default 11 ns since 18/11, 20 ns before), duty 50% |
| Clock uncertainty, transition | Setup 0.15 ns, hold 0.08 ns, transition 0.08 ns |
| Input delay | Max 24% of the period, min 0.3 ns for `uart*_rx`, `gpio*_i`. `rst_pad_n` and `boot_strap` are false paths, input delay 0 |
| Output delay | Max 20% of the period, min 0.2 ns |
| Input transition, output load | 0.1 ns, 0.05 pF |
| Design rule | `set_max_transition 0.5`, `set_max_fanout 32` |
| Clock gating | On by default (`CG=1`, `lp_clock_gating_min_flops 4`). `CG=0` for the comparison build |
| Library | `slow_vdd1v0_basiccells.lib` (setup corner). Genus checks only setup, hold and recovery, removal is left to Tempus |

By default the memories are black boxes (`rtl/mem` is not read): 4 in the 12/11 run, 3 since M7 (`master_ram`, `app_ram`, `boot_rom`, the App ROM became an off-chip flash). Since 16/11 there are SRAM wrappers for the two RAMs and logic ROMs for the two ROMs (Nguyên, `dbbefa9`, `5dbb80c`): `make asic-genus SRAM=1 ROM=1` also reads `sram_2k_macro.lib`, there is no black box any more, and `synth.tcl` checks the exact number of `sram_2k_macro` instances (2 at that time, 4 since 01/12: the 8 KB Secure RAM became 2 macros, plus IMEM N-46). This has run on the server since 18/11.

Steps in MobaXterm (SSH into the server):

```bash
git clone https://github.com/NguyenDinhNhatNguyen/HRoT_SoC.git ~/HRoT_SoC   # first time
cd ~/HRoT_SoC && git pull --rebase origin main                              # later times, no merge
which genus && ls ~/PDK_GPDK45/lib/slow_vdd1v0_basiccells.lib               # check the tool and the PDK
make asic-genus > genus_run.txt 2>&1 &                                      # run in the background
grep -E 'Genus done|ERROR|WARNING' genus_run.txt                            # watch the progress
```

| Command | What it does | Result |
| --- | --- | --- |
| `make asic-genus` | Genus, with clock gating, 20 ns | `asic/out_genus/` (netlist, SDC, SDF, `reports/`), log at `asic/run_genus/genus.log` |
| `make asic-genus PERIOD=10` | Changes the period, the I/O delay changes with it | As above, overwritten |
| `make asic-genus CG=0` | No clock gating, to compare power | As above, overwritten. A comparison build is already in the sweep |
| `make asic-genus SRAM=1 ROM=1` | The RAMs on the `sram_2k_macro` macro, the Boot ROM as logic. Needs `make rom-images` first (3 hex files in `fw/build/`, `python3`). `SRAM=1` or `ROM=1` alone also works | As above, overwritten. `summary.txt` must show `memories_black_box=0`, `macros=4` (2 before 01/12). Running on the server since 18/11 |
| `make asic-genus MEM_BB=stub` | Try declaring the pin directions of the 3 memories with `yosys/mem_bb.v` | Accepted only if `summary.txt` still shows `flops=7069` and `assigns=0`. Not actually run yet |
| `make asic-genus-sweep` | Sweeps 20, 12, 10, 8, 7, 6 ns and then one `CG=0` run at 20 ns, one after another (about 70 minutes). Change the list: `PERIODS="10 9 8"`. With `SRAM=1 ROM=1` added it sweeps the netlist without black boxes, the run name has the suffix `_sram_rom` so it does not overwrite the earlier sweep | `asic/out_sweep/<run>/`, table in `asic/out_sweep/summary.md` (or `summary_sram_rom.md`) |
| `make asic-lec` | Conformal compares the RTL with the netlist (`lec/run_lec.sh` by Nguyên), the memories are black boxes on both sides. `DRY_RUN=1` only generates the dofile. For the `SRAM=1 ROM=1` netlist run `make asic-lec SRAM=1 ROM=1` | `asic/out_lec/lec.txt`, reports in `asic/out_lec/reports/`. Save with `make asic-lec-save` |
| `make asic-gls` | Xcelium runs `ASIC_Top_tb` on the netlist (`gls/run.sh`), no SDF. If the memories are still black boxes it uses the RTL model and needs the 3 hex files of `make fw` in `fw/build/` (built at home, copied up by SFTP). For the `SRAM=1 ROM=1` netlist the script detects it by itself and uses the school macro model (`~/PDK_GPDK45/lib/sram_2k_macro.v`, changed with `GLS_MACRO`), and if it is not found it uses the team model and states this on the first line of `gls_summary.txt` | `asic/out_gls/xrun.log`, summary in `gls_summary.txt` |
| `make asic-lec G2G=1` | The Genus netlist (golden) against the Innovus post-route netlist `asic/out_innovus/ASIC_Top_pnr.v` (revised), `sram_2k_macro` is a black box on both sides. Run 04/12: PASS | `asic/out_lec_pnr/lec.txt`, reports in `asic/out_lec_pnr/reports/` |
| `make asic-gls SDF=asic/out_innovus/ASIC_Top.sdf` | GLS on the post-route netlist with delays: it takes `ASIC_Top_pnr.v` by itself, attaches the SDF (slow corner, `MAXIMUM`), turns on the timing checks, clock 11 ns (`GLS_HALF=5.5`), `ASIC_Top_tb` checks after the 3 ns edge. The default cell model is the timing version of the full library (`GSCLIB_DIR`, changed with `GLS_LIB`). `SAIF=1` records the switching activity for `make asic-power` with `dumpsaif`, so run it separately without SDF on `NETLIST=asic/out_innovus/ASIC_Top_pnr.v` (still at 11 ns, written to `asic/out_gls`). `TCHECKS=0` turns off the timing checks, only to find the cause of a failure. Run 04/12: PASS, 0 violations | `asic/out_gls_sdf/xrun.log`, `gls_summary.txt` (adds the number of SDF messages and the number of timing violations), `ASIC_Top.saif` |
| `make asic-power` | Step 10: post-layout power with Voltus in Innovus (`pnr/power.tcl`), reading the database `asic/run_innovus/DBS` and the SPEF. One vectorless pass (inputs toggle 0.2 per 11 ns cycle, changed with `ACT`, `PERIOD`) and one pass from the GLS SAIF if present. No IR drop yet. Run 04/12: 2.625 mW vectorless, 1.539 mW from SAIF | `asic/out_power/vectorless/`, `asic/out_power/saif/` (`power.rpt`, `power_hier.rpt`), steps in `steps.txt` |
| `make asic-macro-info` | Prints the size, pins and area of the macro `sram_2k_macro` | `asic/reports/sram_macro_info.txt`, the access time is only printed on screen |
| `make asic-genus-save` | Copies the text reports of Genus, the sweep and GLS into `asic/reports/` (`genus/`, `genus_sweep/`). Drops `gates.rpt`, renames the machine name to `server` | Commit this folder. The netlist and SDF stay in `asic/out_*` (ignored by `.gitignore`) |

If the PDK is elsewhere, `export PDK_DIR=<path>` before running.

Acceptance criteria, reports in `asic/out_genus/reports/`:

| Report | Pass when |
| --- | --- |
| `audit/pre_syn_unresolved.rpt` | Only 3 unresolved instances: `master_ram`, `app_ram`, `boot_rom` (black boxes). Anything beyond these 3 is an error (since 02/12 there is no `app_rom`, see M7) |
| `audit/pre_syn_design_lint.rpt` | 0 latch, 0 loop, 0 multi-driven |
| `audit/pre_syn_timing_intent.rpt` | 0 unconstrained endpoint, except the pins of the 3 black boxes |
| `audit/post_syn_design_lint.rpt` | 0 floating input, no assign left |
| `synthesis/timing.rpt`, `summary.txt` (`wns_ps`) | Slack >= 0 at 20 ns |
| `synthesis/design_rules.rpt` | 0 max_transition, 0 max_capacitance, 0 max_fanout (reset tree buffered) |
| `synthesis/clock_gating.rpt` (`CG=1` build) | Most flops are gated |
| `synthesis/power.rpt` | Compare the `CG=0` and `CG=1` builds |
| `summary.txt` | `memories_black_box=3` (4 before M7), `scan_flops=0`, `latches=0` |

Notes about Genus on the server: Genus reads Verilog-2001, so do not declare `localparam` inside `generate` (the current RTL has none). Genus does not overwrite the log but creates `genus.log1`, `genus.log2` (`make` already deletes the old log). Do not use `git add -f`.

Limits of the default run: the memories are black boxes, so the report has no memory area and paths through the memories are not timed, as in the Yosys run. The full numbers come from the `SRAM=1 ROM=1` run (wrapper available since 16/11, running on the server since 18/11). In that run the macro `.lib` has only the typical corner while the standard cells are at the slow corner, so timing through the macro is more optimistic than reality.

## P-33 run order (written 04/12/2026)

Fully run on 04/12/2026, results in section "Results of the 04/12/2026 run (P-33)". Rerun on 09/12/2026 with the 16 KB Boot ROM and the hex package `hrot_fw_hex_0912`, see section "Results of the 09/12/2026 rerun". The rerun used the commands of the table below, except step 10: the GLS with SDF ran without `SAIF=1`, and the SAIF came from a separate zero-delay run (`SAIF=1 NETLIST=asic/out_innovus/ASIC_Top_pnr.v make asic-gls`, about 1 hour).

Rerun of the whole flow on the RTL after M7 and the fixes of 03/12 (commit `223976a`), then do the three missing steps: LEC after route, GLS with SDF, power. The `SRAM=1 ROM=1` netlist now has 4 macros (Secure RAM 2, App RAM 1, IMEM 1) and 4 SPI pins, and the App ROM has left the chip. The three new scripts were only dry-run at home (fake `xrun`, `lec`, Innovus commands), not yet run with the Cadence tools. Long commands run with `nohup ... < /dev/null &`, monitored with `ps`, do not run two Genus or two Innovus at the same time.

| Step | Command | Time | Pass when |
| --- | --- | --- | --- |
| 1 | `cd ~/HRoT_SoC && git pull --rebase origin main && git log --oneline -1` | 2 minutes | The latest GitHub commit is shown |
| 2 | Copy the 4 files in `D:\Downloads\hrot_fw_hex_0412` to the server: 3 hex files into `fw/build/`, `rom_images.v` into `build/rom/`. Check with `sha256sum -c SHA256SUMS.txt` before splitting them into the two folders | 5 minutes | 4 files `OK` |
| 3 | `nohup make asic-genus SRAM=1 ROM=1 > genus_p33.txt 2>&1 < /dev/null &` | 20 minutes | `period_ns=11.0`, `macros=4`, `memories_black_box=0`, `assigns=0`, `scan_flops=0`, `wns_ps` positive. Record the area, compare with 85,597 µm² of 25/11. Yosys at home (04/12) gives about 25% more logic than 07/11, the Mailbox alone about 19% of the total |
| 4 | Check clock gating: `grep -i -E "TLAT\|ICG\|latch" asic/out_genus/reports/*.rpt \| head` | 5 minutes | The Secure core clock goes through the library ICG cell, or record the cell Genus uses for `Clock_Gate.v` (latch and AND) |
| 5 | `nohup make asic-lec SRAM=1 ROM=1 > lec_p33.txt 2>&1 < /dev/null &`, then `nohup make asic-gls > gls_p33.txt 2>&1 < /dev/null &` | 30 minutes | LEC 0 non-equivalent, 0 abort, black box only `sram_2k_macro`. GLS `ASIC_Top_tb RESULT: PASS`, first line 0 black boxes, 4 macros |
| 6 | `nohup make asic-sta > sta_pre.txt 2>&1 < /dev/null &` | 10 minutes | Setup positive. Check that the 4 SPI pins are not on the critical path |
| 7 | `nohup make asic-innovus > innovus_p33.txt 2>&1 < /dev/null &` | 1 to 3 hours | As step 6 of the 18/11 table below. First time placing 4 macros, check `pd_checks.rpt` (density outside the macros 50 to 70%) and the skew |
| 8 | `nohup make asic-sta SPEF=$PWD/asic/out_innovus/ASIC_Top.spef NETLIST=$PWD/asic/out_innovus/ASIC_Top_pnr.v > sta_spef.txt 2>&1 < /dev/null &` | 15 minutes | Setup, hold, recovery, removal are all non-negative, with the clock gating check present |
| 9 | `nohup make asic-lec G2G=1 > lec_g2g.txt 2>&1 < /dev/null &` (new) | 15 to 30 minutes | 0 non-equivalent, 0 abort, black box only `sram_2k_macro` |
| 10 | `nohup make asic-gls SDF=asic/out_innovus/ASIC_Top.sdf SAIF=1 > gls_sdf.txt 2>&1 < /dev/null &` (new, can run in parallel with step 9) | 1 to several hours, two boots of about 1.6 million cycles | `ASIC_Top_tb RESULT: PASS`, `SDF annotation messages` close to 0 (read `asic/out_gls_sdf/sdf_annotate.log` if many), `timing violations: 0`, `ASIC_Top.saif` present. Violations only at the first flops of the synchronizers (UART RX, SPI MISO, reset) are caused by the testbench changing inputs off the clock: record the flop names, run `TCHECKS=0` as well to confirm the rest PASS |
| 11 | `nohup make asic-power > power.txt 2>&1 < /dev/null &` (new, after step 10) | 15 minutes | `asic/out_power/vectorless/power.rpt` and `asic/out_power/saif/power.rpt` present, `steps.txt` has no `FAIL` at `restoreDesign`, `spefIn`, `read_activity_file` |
| 12 | Save: `make asic-genus-save asic-pnr-save asic-sta-save`, LEC into `asic/reports/lec_macro` and `asic/reports/lec_pnr` (`bash asic/save_reports.sh asic/out_lec_pnr/reports asic/reports/lec_pnr`), power `bash asic/save_reports.sh asic/out_power asic/reports/power`, `gls_summary.txt` of `out_gls_sdf`. Remove the user name and machine name with `sed` as in the 18/11 table, check that there are no PDK files, commit, export the patch | 20 minutes | Only `.rpt`, `.txt`, no netlist, SPEF, SDF, SAIF, GDS, DEF |

If Genus gives an area too large compared with the 413 × 410 µm core of the 25/11 run (density after placement above 70%), tell Nguyên to consider reducing the Mailbox buffer to 16 words: Yosys at home gives 16,746 µm² for a 32-word Mailbox and 8,740 µm² for 16 words (NanGate45, a trend only).

## Results of the 04/12/2026 run (P-33)

All 12 steps of section "P-33 run order" were run on the RTL after M7 (commit `a054c9e`), `SRAM=1 ROM=1` netlist at 11 ns: 4 macros (Secure RAM 2, App RAM 1, IMEM 1), the Boot ROM is logic, the App ROM is an off-chip flash. Genus 21.10, Conformal, Xcelium 24.03, Innovus 21.19, Tempus, GPDK45. Reports in `asic/reports/genus_macro/`, `lec_macro/`, `lec_pnr/`, `innovus/`, `sta/`, `power/` (commit `94b07d4`). Phát keeps the 4-step layout images separately, they are not in the repo.

| Step | Result |
| --- | --- |
| Genus 11 ns | 4 macros, 0 black box, 0 `assign`, 0 scan flop, 9,427 flops (99.05% gated), 494 ICG cells `TLATNTSCAX2`, 1 latch `TLATNXL` (of `Clock_Gate.v`, Genus does not merge it into an ICG), WNS +1.085 ns |
| Genus area | 142,106 µm² total, about 32,000 µm² of it the 4 macros, logic about 110,100 µm² (+29% against 85,597 µm² of 25/11). Boot ROM 17,467 µm² (2 ports), SHA-256 16,206 µm², Main core 18,884 µm². The Mailbox and App RAM are flattened into `soc` so they have no separate number |
| LEC RTL vs netlist | PASS, 9,381 equivalent points (including 4 latches), black box only `sram_2k_macro` |
| GLS Genus netlist | PASS 8/8, boot 800,564 cycles, exactly equal to the RTL simulation at home |
| Tempus before layout | Setup +1.164 ns, hold −0.192 ns, recovery +9.690 ns, removal −0.004 ns (no clock tree yet). The closest path is `PC[31]` of the two cores, the 4 SPI pins are not among the 10 worst paths |
| Floorplan | `UTIL 0.60` widens the core by itself: die 518.8 × 515.7 µm, core 488.8 × 485.6 µm. Macros at the 4 left corners: IMEM and App RAM at the bottom, the two Secure RAM banks on top |
| Innovus | 1 hour 8 minutes, 0 errors. Standard cells 146,596 µm², density outside the macros 71.4%. Added 1,100 `DLY` cells (hold fix), 2,455 `CLKBUF`/`CLKINV` (clock tree to 9,299 flops), 8,994 `BUFX`. Total wire 1.35 m |
| CTS | Skew 116 ps at the setup corner (target 80 ps, 97.6% of the sinks inside the window), 42 ps at the hold corner. Clock tree delay 0.52 to 0.63 ns |
| First route | Setup +0.047 ns, hold +0.020 ns. `verify_drc` 2 Metal1 spacing errors in the Boot ROM, box-based `ecoRoute` leaves 1. Connectivity 14 errors on `VSS`: 7 Metal1 segments connecting the tie-low pins are open (`IMPVFC-92`, `IMPVFC-94`), suspected to come from `editTrim`. Antenna 0 |
| Post-route fix | One `ecoRoute` on the database `route_drcfix` (temporary script, result in `innovus/run_0412/fix_route.txt`, together with the `*_final`, `fix_*` and `summary_main.txt` reports of 04/12, moved into this subfolder on 09/12 so they do not mix with the reports of the rerun): 0 DRC, 0 connectivity, 0 antenna, setup +0.045 ns, hold +0.020 ns. Netlist, SPEF, SDF rewritten. Since 04/12 `run_all.tcl` runs `ecoRoute` right after `editTrim` |
| **Tempus signoff (SPEF)** | **Setup +0.014 ns, hold +0.020 ns, recovery +9.001 ns, removal +0.106 ns. Pass at 11 ns, no ECO needed** |
| Clock gating (Tempus) | The AND gate of `Clock_Gate.v`: setup and hold 1/1 pass, so keep the separate latch and AND. 494 ICGs: pin `E` 494/494 pass, pin `SE` 494 not checked (tied to 0 because there is no scan) |
| Unconstrained points | About 1,000 (limit of the report): pin `SE` of the ICGs at the two corners, and `rst_sync`, `syscsr_strap_q` because of `set_false_path` from `rst_pad_n`, `boot_strap` |
| LEC after route (`G2G=1`) | PASS, 9,317 equivalent points, black box only `sram_2k_macro` |
| **GLS with SDF** | **PASS 8/8, 0 timing violations, boot 800,564 cycles, clock 11 ns, 19 minutes.** Needs the cell model with timing of the full library (`GLS_LIB`, default since 04/12). 488 `SDFNSB` warnings from the macros (the macro model has no timing), 500 `SDFNET` warnings because the SDF writes `RECREM` merged while the model splits recovery and removal |
| Vectorless power | 2.625 mW (internal 1.395, switching 1.201, leakage 0.029), inputs 0.2 per 11 ns cycle. Main core 0.17 mW, the 3 memories about 0.06 mW |
| **Power from SAIF** | **1.539 mW** (internal 0.833, switching 0.676, leakage 0.030) from a zero-delay GLS on the post-route netlist at a 10 ns clock, two boots, 16.05 ms. Scaled to 11 ns about 1.40 mW. SAIF covers 99.7% of the nets, 100% of the flops and macros |

Errors met in the session and fixed at home (after commit `94b07d4`):

- `gls/run.sh` treated `IMEM imem (` as a black box although the netlist has `module IMEM` (the wrapper that holds the fourth macro), so it stopped at "unexpected memories". Now it treats it as a black box only when the netlist does not define that module, and it does not compile `rtl/mem/IMEM.v` in addition.
- The model `~/PDK_GPDK45/lib/slow_vdd1v0_basiccells.v` is a functional model with no `specify` block, so the first GLS with SDF could not attach any delay. With an SDF, `gls/run.sh` now uses `/home/eda/library/cadence/gsclib045_all_v4.7/gsclib045/verilog/slow_vdd1v0_basicCells.v` by default and prints the number of `specify` blocks into `gls_summary.txt`.
- Xcelium 24.03 does not accept `$set_toggle_region`, `$toggle_start` at run time (`MSSYSTF`). SAIF is now written with the xmsim Tcl command `dumpsaif`. For a SAIF run without SDF the clock also takes `GLS_HALF` (11 ns). `pnr/power.tcl` looks for the SAIF in `out_gls_sdf` and then `out_gls` by itself.
- `run_all.tcl` runs `ecoRoute` after `editTrim`, like the manual fix above.

Still open: skew 116 ps does not reach 80 ps, density outside the macros 71.4% is slightly above the 50 to 70% range, IR drop (rail analysis) has not been run because the power-grid view of the cells is missing.

## Results of the 09/12/2026 rerun (P-33, 16 KB Boot ROM)

Rerun of the P-33 flow on the RTL and firmware after M9 (commit `fc4c438`: Host link on UART1, key exchange, boot epoch record in the Secure RAM, nonce stopping at 0xFFFFFFFE, 16 KB Boot ROM). Phát ran it because Nguyên's machine was broken. Hex package `D:\Downloads\hrot_fw_hex_0912` (Secure firmware 8,873 bytes). `SRAM=1 ROM=1` netlist at 11 ns, 4 macros as on 04/12. Reports in `asic/reports/genus_macro/`, `lec_macro/`, `lec_pnr/`, `innovus/`, `sta/` (commit `2b8a02b`). Power was run at the end of the session (commit `2c1316b`, reports in `power/`).

| Step | Result |
| --- | --- |
| Genus 11 ns | 4 macros, 0 black box, 0 `assign`, 0 scan flop, 9,427 flops, 494 ICG, 1 latch, WNS +1.081 ns. These numbers are the same as 04/12 because only the Boot ROM content changed |
| Genus area | 146,887 µm² total (+4,781 µm² against 04/12). Boot ROM 22,214 µm² (2 ports, about 11,100 µm² per port) against 17,467 µm². Main core 18,886 µm² unchanged |
| LEC RTL vs netlist | PASS, 9,381 equivalent points, black box only `sram_2k_macro` |
| GLS Genus netlist | PASS 8/8, boot 917,163 cycles (04/12: 800,564, the M9 firmware does extra work for the Host Mailbox and the epoch record). First time running the firmware with the epoch record on the real macro: the first 3 words of bank 0 of the Secure RAM are set to 0 at power-up (`ram_powerup.v`) |
| Tempus before layout | Setup +1.160 ns, hold −0.193 ns, recovery +8.903 ns, removal +0.002 ns |
| Innovus | 1 hour 20 minutes. Die 526.4 × 524.2 µm, standard cells 156,486 µm², density outside the macros 73.4%. CTS skew 122 ps at the setup corner (target 80 ps, 93.4% of the sinks inside the window), 43 ps at the hold corner, clock tree delay 0.52 to 0.65 ns |
| Route | Setup −0.003 ns, hold +0.019 ns. `verify_drc` 1 Metal1 spacing error, the box-based `ecoRoute` of `run_all.tcl` fixes it to 0. Connectivity 0, antenna 0 (the `ecoRoute` step after `editTrim` added on 04/12 blocked the VSS error) |
| Tempus SPEF before ECO | Setup **−0.023 ns**, hold +0.018 ns. Fail |
| Post-route ECO | Temporary script `asic/run_innovus/eco_0912.tcl` (not in the repo): `restoreDesign route_drcfix`, `deleteFiller`, `setupTargetSlack 0.080`, `optDesign -postRoute -setup -hold`, `addFiller`, `ecoRoute`, checks, rewrite netlist, SPEF, SDF. The first pass had no `deleteFiller` so `optDesign` reported 100% density (`IMPSP-2002`, `IMPOPT-310`) and was stopped midway. Final result: setup +0.063 ns, hold +0.020 ns, 0 DRC, 0 connectivity, 0 antenna. `slack_summary.txt` has two `postroute_eco` lines, the 0.065 line is from the stopped pass, the 0.063 line is the final result |
| **Tempus signoff (SPEF) after ECO** | **Setup +0.071 ns, hold +0.019 ns, recovery +8.589 ns, removal +0.128 ns. Pass at 11 ns** |
| LEC after route (`G2G=1`) | PASS, 9,317 equivalent points, on the post-ECO netlist |
| **GLS with SDF** | **PASS 8/8, 0 timing violations, boot 917,163 cycles, clock 11 ns.** The cell model has 489 `specify` blocks, 988 SDF messages as on 04/12 (`SDFNSB` of the macros, `SDFNET` of `RECREM`) |
| Power (Voltus on the post-ECO database) | Vectorless 2.682 mW (internal 1.370, switching 1.283, leakage 0.029), inputs 0.2 per 11 ns cycle. **From SAIF 1.492 mW** (internal 0.768, switching 0.693, leakage 0.031) from a zero-delay GLS on the post-ECO netlist, two boots, clock 11 ns (04/12 used 10 ns and then scaled). GLS SAIF PASS, boot 917,163 cycles, SAIF covers 99.72% of the nets. From SAIF: clock 0.393 mW (26%), port A of the logic Boot ROM 0.536 mW (36%, each instruction fetch looks up the whole combinational ROM table, also 35% on 04/12), Main core 0.243 mW, 4 SRAM macros 0.040 mW |

Errors met in the session and fixed (commit `3accaf4`):

- `gls/run.sh` read the PDK macro model with the default encoding, Python 3.6 on the server uses ASCII and the model has non-ASCII bytes in a comment, so it stopped at "could not write the memory wrappers".
- The regex that takes the instance name to build the path to the macro also accepted `soc(.clk` when Genus writes the name stuck to the parenthesis, so `ram_powerup.v` had a syntax error. The fake netlist used for trials at home has a space before the parenthesis so the bug did not show.
- The line that counts `specify` blocks accepted only lines indented with spaces, the `gsclib045` model is indented with tabs, so `gls_summary.txt` of the SDF run printed "0 specify blocks" and a false warning. The saved report has the correct number.
- On the server, `git pull` without `--rebase` created a merge commit, and the rebase afterwards conflicted because the two old report commits of the server (25/11, 04/12) were already on GitHub with different hashes. The server `main` was reset to `origin/main` with `git reset --hard`, the old history is kept in the branch `server_backup_0412`. From now on use only `git pull --rebase origin main` on the server.

Still open: `run_all.tcl` still ends the route with negative setup when `addFiller`, `editTrim`, `ecoRoute` after `optDesign` lose about 50 ps, so this time a manual ECO was needed. Skew 122 ps does not reach 80 ps. Density outside the macros 73.4%, close to the 75% limit.

## Innovus session run order (written 18/11/2026)

Fully run on 25/11/2026, results in section "Results of the 25/11/2026 run". The three errors met in that session were fixed in `Makefile` and `run_all.tcl`, so a rerun needs only the steps below.

Goal: the `SRAM=1 ROM=1` netlist at 11 ns through Innovus (steps 5 to 8) and Tempus after route (step 9). The Innovus and Tempus scripts are drafts by Nguyên, never run on HRoT_SoC, so the first time they may stop at a command renamed between tool versions. All long commands run with `nohup ... &` because the network often drops. Do not run two Genus or two Innovus at the same time.

| Step | Command | Time | Pass when |
| --- | --- | --- | --- |
| 1 | `cd ~/HRoT_SoC && git pull --rebase && git log --oneline -1` (the server still has the 18/11 report commit under Nguyên's name, the rebase skips it because its content is already on GitHub) | 2 minutes | The latest GitHub commit is shown |
| 2 | `ls ~/PDK_GPDK45/lib/ ~/PDK_GPDK45/lef/ fw/build build/rom` | 1 minute | `fast_vdd1v0_basicCells.lib` (hold library), `gsclib045_tech.lef`, `gsclib045_macro.lef`, `sram_2k_macro.lef`, 3 hex files, `rom_images.v` are present. If any file is missing, fix `asic/pnr/config.tcl` first |
| 3 | `nohup make asic-genus SRAM=1 ROM=1 > genus_11.txt 2>&1 &` | 18 minutes | `period_ns=11.0`, `macros=2`, `memories_black_box=0`, `assigns=0`, `scan_flops=0`, `wns_ps` positive (about +1,100) |
| 4 | `nohup make asic-lec SRAM=1 ROM=1 > lec_11.txt 2>&1 &` then `nohup make asic-gls > gls_11.txt 2>&1 &` | 10 minutes | LEC `PASS`, GLS `ASIC_Top_tb RESULT: PASS` |
| 5 | `nohup make asic-sta > sta_pre.txt 2>&1 &` (Tempus before layout, also the first trial of `mmmc.view` and the macro library) | 10 minutes | `asic/out_sta/pre/summary.txt` has 4 slack numbers, setup positive. Hold, recovery, removal are computed for the first time and recorded, they do not have to pass yet (no clock tree yet) |
| 6 | `nohup make asic-innovus > innovus_run.txt 2>&1 &`. Watch the progress: `tail -3 asic/run_innovus/innovus.log` and `ls asic/run_innovus/DBS` (each finished step writes one `.enc`) | 1 to 3 hours | `asic/out_innovus/ASIC_Top_pnr.v` present. `pd_checks.rpt`: 0 banned cells, density outside the macros 50 to 70%. `slack_summary.txt` line `postroute_async`: all 4 slacks non-negative. `drc.rpt`, `connectivity.rpt`, `antenna.rpt` 0 errors |
| 7 | `nohup make asic-sta SPEF=$PWD/asic/out_innovus/ASIC_Top.spef NETLIST=$PWD/asic/out_innovus/ASIC_Top_pnr.v > sta_spef.txt 2>&1 &` | 15 minutes | `asic/out_sta/spef/summary.txt`: setup, hold, recovery, removal are all non-negative |
| 8 | Save: `make asic-genus-save asic-pnr-save asic-sta-save`, LEC into `asic/reports/lec_macro` as on 18/11, the `sed` command to remove the user name and machine name for `asic/reports/lec_macro/*` and `asic/reports/innovus` (then `grep -rl` again), check that there are no PDK files, commit, export the patch | 15 minutes | Only `.rpt`, `.txt`, no netlist, SPEF, SDF, GDS, DEF |

If Innovus stops midway: paste the last 30 lines of `asic/run_innovus/innovus.log` (look for the line `**ERROR`). A finished step is saved at `asic/run_innovus/DBS/<step>.enc`, so after a fix, rerunning from the start is still faster only in the early part. If Tempus after route reports negative setup and `optDesign` cannot fix it, fall back to 12 ns: `make asic-genus SRAM=1 ROM=1 PERIOD=12`, then steps 4 to 7.

Uncertain points of the Innovus draft:

- `run_all.tcl` does not set `setMultiCpuUsage`, Innovus runs on 1 CPU so it may be slow. Not fixed because it is Nguyên's script and the server is shared.
- The power ring around the macros uses Metal5 and Metal6, the macro power pins are on Metal4 (`sram_macro_info.txt`). `sroute -connect blockPin` must be able to connect them, see `pdn_geometry.rpt` and the line `PD-02` in the log.
- There is no QRC file (`gpdk045.tch` cannot be read), RC is taken from the tech LEF so the wire delay after route is only approximate.

## Run order for the next server session

Fully run on 18/11/2026, results in section "Results of the 18/11/2026 run". Keep the table below as the standard order for a rerun (for example after a firmware change, rerun from step 9). Written 13/11/2026. The new scripts passed a dry run at home (fake Genus, `ASIC_Top_tb` in GLS mode runs PASS on the RTL with iverilog and Questa), not yet run with the Cadence tools.

| Step | Command | Time | Pass when |
| --- | --- | --- | --- |
| 1 | `git pull`, copy the 3 hex files into `fw/build/`. If the server has no `python3`, also copy `rom_images.v` into `build/rom/` (create the folder first). The four files and `SHA256SUMS.txt` are at `D:\Downloads\hrot_fw_hex`, check with `sha256sum -c SHA256SUMS.txt` before splitting them into the two folders | 5 minutes | Latest commit is correct, 4 files `OK` |
| 2 | `make asic-genus` | 10 minutes | `scan_flops=0`, `memories_black_box=3` (the flop count differs from 7069 because the RTL changed), slack positive. It must pass before running step 3 |
| 3 | `make asic-genus-sweep > sweep.txt 2>&1 &` | 70 minutes | The first period with negative slack is found |
| 4 | `make asic-macro-info` (while waiting for step 3) | 2 minutes | Macro size and area are shown |
| 4b | Check Voltus (while waiting for step 3): `which voltus`, then `voltus -no_gui -log voltus_check.log`, type `exit` at the prompt | 3 minutes | Voltus opens up to the prompt, no license error. Record the Voltus version and the result in the ASIC Flow tab step 10 |
| 5 | `make asic-lec` (after step 3 finishes) | 15 to 30 minutes | 0 non-equivalent points |
| 6 | `make asic-gls` | 15 to 30 minutes | `ASIC_Top_tb RESULT: PASS` |
| 7 | `make asic-genus MEM_BB=stub` | 10 minutes | `flops=7069`, `assigns=0`. If the flop count drops, Genus has cut the logic behind the memories, drop this approach |
| 8 | `make asic-genus-save asic-lec-save`, then remove the user name and machine name from the LEC reports: `sed -i "s|$HOME|~|g; s/$(id -un)/user/g; s/$(hostname -s)/server/g" asic/reports/lec/*`. Check `git status --short asic/reports`, do not use `git add -f`, commit | 10 minutes | Only `.rpt`, `.txt`, `.md`, no user name left |
| 9 | `make rom-images` (skip if `rom_images.v` was copied in step 1), then `make asic-genus SRAM=1 ROM=1` (added 16/11) | 15 minutes | `sram=1`, `rom=1`, `memories_black_box=0`, `macros=2`, `scan_flops=0`, `assigns=0`, slack positive. The flop count is larger than 7,069 because the two wrappers add flops (estimated 48). Record the area and slack to compare with step 2 |
| 10 | `make asic-lec SRAM=1 ROM=1` | 15 to 30 minutes | 0 non-equivalent points, black box only `sram_2k_macro` |
| 11 | `make asic-gls` | 15 to 30 minutes | `ASIC_Top_tb RESULT: PASS`, first line states 0 black boxes, 2 macros and the school macro model |
| 11b | `make asic-genus-sweep SRAM=1 ROM=1 PERIODS="12 10 8 7 6" CG0=0 > sweep_macro.txt 2>&1 &` (can run in parallel with steps 10 and 11 because it writes to `asic/out_sweep/`, but not at the same time as another Genus) | 50 minutes | The table `summary_sram_rom.md` exists, columns Black boxes and Assigns are both 0. Fix the period from this table |
| 12 | `make asic-genus-save`, save LEC as in step 8 but first copy the LEC report of step 5 elsewhere (`asic-lec-save` overwrites `asic/reports/lec`), commit, export the patch | 10 minutes | The report of step 9 is in `asic/reports/genus_macro/`, the report of step 2 in `asic/reports/genus/` is intact |

Fixing the clock period after step 3 (proposed 16/11, decided by Phát): take the smallest period whose WNS is still positive by at least 10% of the period, rounded up to an integer ns. Reason: paths through the memories are not timed yet (the memories are black boxes) and there are no real wires, so do not fix it right at the limit. From the 12/11 numbers, this level lies between about 10 ns (WNS +0.63 ns, about 6%) and 12 ns (+1.74 ns, about 14%). Once fixed, tell Nguyên to close N-30 and set that `PERIOD` as the default of `synth.tcl`.

Step 7 overwrites `asic/out_genus/`, so run it after LEC and GLS, and rerun `make asic-genus` before step 8 if the stub approach fails. Do not run two Genus at the same time. Step 9 also overwrites `asic/out_genus/`, so it can run only after the saving in step 8 is done. `save.sh` automatically puts the reports of a run that no longer has all 3 black boxes into `asic/reports/genus_macro/`. If step 9 passes (`assigns=0`) then step 7 is no longer needed for Innovus.

Uncertain points, to check in the first run:

- LEC: whether Conformal can match the 3 black boxes when Genus writes the memory module names differently from the RTL. The "Black boxes" part at the end of the command must list only the 3 memories.
- GLS: flops with no reset start at X. The RTL simulation boots with X in the register file, but the gate level spreads X more pessimistically. If the LED never reaches 0x01, look at `xrun.log` to find the first X signal.
- GLS: the name `dut.soc.reset_system` in the testbench must still be in the netlist (Genus keeps the `soc` hierarchy).
- Step 9: `synth.tcl` sets `` `define `` with a file placed first in the `read_hdl` list, not checked on Genus yet. If `summary.txt` still shows `macros=0`, look at `help read_hdl` and use `-define` (note by Nguyên in `docs/project/ASIC_Flow.md`).
- Estimate at home on 16/11 for step 9 (Yosys + NanGate45 on `SoC_Top` with `SRAM_MACRO` and `ROM_LOGIC`, macros as black boxes, a trend only): 81,248 µm² against 72,012 µm² of the black box build, that is about 9,200 µm² (13%) more for the two logic ROMs and two wrappers. 7,052 flops, exactly 48 more. The slowest flop-to-flop path is 3.658 ns and does not go through the ROM. Yosys reports no combinational loop or latch. If Genus gives numbers far from these ratios, review before trusting them.
- Step 9: the logic ROM makes the instruction fetch path longer (PC through the lookup table to the IF/ID register), so the achievable period may be larger than the number of step 3. Fix the period from the `SRAM=1 ROM=1` netlist because that is the netlist going into Innovus.
- Step 11: the school macro model may give a `Q` different from the team model on a write or before the first write. The wrapper does not use `Q` in those cycles, but if GLS fails look at the line `MACRO ERROR` and the first X signal in `xrun.log`.

Known from the 18/11 run (fixed in the scripts):

- The server `python3` fails with `undefined symbol: _Py_LegacyLocaleDetected` because `LD_LIBRARY_PATH` (libraries of Xcelium, Calibre, XRT) makes it load the wrong `libpython`. `asic/gls/run.sh` and `make rom-images` now call Python with `env -u LD_LIBRARY_PATH`.
- The first LEC gave 46 non-equivalent flops. All 46 are synchronous-reset flops that only reload their own reset value (the 2 low bits of `Boot_Verifier.rom_addr`, the stop bit of the UART shift register, `RRESP` of the AXI slave). Genus ties their D to a constant, and Conformal cannot prove the flop is constant before reset (adding `-seq_constant_feedback` is not enough either). GLS 18/11 PASS with that netlist, so the netlist is correct. `synth.tcl` now sets `optimize_constant_feedback_seqs false` so Genus keeps the MUX as in the RTL.
- `read_hdl` of Genus 21.10 has `-define` (see it with `help read_hdl`). `synth.tcl` uses it instead of the file `mem_define.v` placed first in the list.

## Results of the 25/11/2026 run (Innovus, P-21)

`SRAM=1 ROM=1` netlist at 11 ns (period fixed on 18/11), Genus 21.10, Innovus 21.19, Tempus, Conformal, Xcelium, GPDK45. Reports in `asic/reports/genus_macro/`, `lec_macro/`, `innovus/`, `sta/`. Phát keeps the evidence screenshots (terminal and Innovus GUI) separately for the slides, they are not in the repo because the layout images are built from the PDK.

| Step | Result |
| --- | --- |
| Genus 11 ns | 2 macros, 0 black box, 0 `assign`, 0 scan flop, 7,117 flops, WNS +1.114 ns |
| LEC | PASS: 7,095 flops, 19 outputs, 2 black boxes (`sram_2k_macro`) equivalent |
| GLS | PASS 8/8, boot 535,898 cycles, school macro model |
| Tempus before layout | Setup +1.176 ns, hold −0.178 ns (no clock tree yet), recovery +9.933 ns, removal +0.010 ns |
| Floorplan | 2 macros against the left edge (`master_ram` on top, `app_ram` at the bottom), macro signal pins on the side edge, macro power Metal4, ring around the macros Metal5 and Metal6. `verifyGeometry` 0 errors |
| Placement | Overflow 0.00%, density 67.6%, WNS before CTS +0.017 ns |
| CTS | Clock tree delay 0.38 to 0.48 ns. Skew 100 ps at the setup corner, above the 80 ps target, 97.7% of the clock sinks inside the target window. Skew 42 ps at the hold corner. Hold after CTS +0.020 ns |
| Route (Innovus) | Setup +0.001 ns, hold +0.009 ns, recovery +8.911 ns, removal +0.166 ns. 0 DRC, 0 antenna. Connectivity: 1 open `VSS` wire stub on Metal7 next to the top macro (`IMPVFC-94`), removed with `editTrim` |
| Tempus signoff (SPEF), before ECO | Setup **−0.010 ns**, hold +0.018 ns. Innovus stopped at +1 ps, Tempus is off by about 11 ps |
| ECO (`setupTargetSlack 0.05`, `optDesign -postRoute`) | 8.5 minutes. Innovus setup +0.068 ns, hold +0.016 ns. 0 DRC, 0 antenna, 0 connectivity |
| **Tempus signoff (SPEF), after ECO** | **Setup +0.042 ns, hold +0.020 ns, recovery +8.912 ns, removal +0.173 ns. Pass at 11 ns** |

Area and power after layout (before ECO, the ECO changes only a few tens of cells):

| Metric | Value |
| --- | --- |
| Die | 443.2 × 440.4 µm, about 195,200 µm² |
| Core | 413.2 × 410.4 µm, 169,577 µm² |
| Standard cells | 110,357 µm², 44,035 cells (Genus 85,597 µm², 32,475 cells). The addition is buffers, the clock tree and hold-fix cells |
| Macros | 2 × 8,000 µm² |
| Cell density outside the macros | 71.9% |
| Innovus power | 2.80 mW (internal 1.45, switching 1.34, leakage 0.011 mW), default activity, for relative comparison only |

By Innovus path group (`all`, `reg2reg`, `reg2cgate`, `default`), the closest path is `reg2reg` (flop to flop inside the core), the same as Genus. The chip pin I/O paths (`default`) still have about 6.8 ns of margin.

Errors met and fixed in the scripts (commit after the 25/11 session):

- `make asic-innovus` run in the background in MobaXterm with X11 (`DISPLAY` on) hung after getting the license, 0% CPU, nothing in the log. The target now runs `env -u DISPLAY innovus -nowin ... < /dev/null`.
- Open power wire stub: `run_all.tcl` runs `editTrim` for `VDD` and `VSS` after adding the fillers.
- Signoff missed by 10 ps: `run_all.tcl` sets `setupTargetSlack 0.050` before `optDesign -postRoute`, so the next run needs no separate ECO.
- Opening the Innovus GUI over X11 is very slow. The layout images are exported with `dumpToGIF` (640 × 480) in a script, with no window operation needed.

The three missing steps of this session (GLS with SDF, LEC after route, power) were run on 04/12, see section "Results of the 04/12/2026 run (P-33)".

## Results of the 18/11/2026 run

Genus 21.10, Conformal (LEC), Xcelium 24.03, GPDK45 `slow_vdd1v0`, top `ASIC_Top`, `CG=1`. Run following section "Run order for the next server session", after commit `26f5a54` (fixed 3 errors found in the session, see the end of that section). Reports: the black box build in `asic/reports/genus/` and `asic/reports/lec/`, the `SRAM=1 ROM=1` build in `asic/reports/genus_macro/` and `asic/reports/lec_macro/`, the two sweep tables in `asic/reports/genus_sweep/`.

| Metric (20 ns) | Black box build | `SRAM=1 ROM=1` build (netlist for Innovus) |
| --- | --- | --- |
| Memories | 4 black boxes | 2 `sram_2k_macro` (2 RAMs), 2 ROMs as logic, 0 black box |
| `assign` in the netlist | 68 | 0 |
| Multiple drivers after synthesis | Yes (due to the black boxes) | 0 |
| Flip-flops | 7,069, 88.8% gated | 7,117 (48 added by the 2 wrappers), 98.3% gated |
| Scan flops, latches | 0, 0 | 0, 0 |
| Clock gating cells | 213 | 220 |
| Area | 73,210 µm² logic | 101,597 µm² total, including 16,000 µm² of the 2 macros, logic 85,597 µm² |
| Slack (WNS) | +6.934 ns | +7.124 ns |
| Worst path | Main core: `MEM_WB_Reg/Rd_WB` to `PC[31]` | Secure core: `EX_MEM_Reg/Rd_MEM` to `PC[31]`, not through the ROM |
| Design rule | 0 violations | 0 violations |
| LEC (Conformal) | PASS, 7,049 flops, 0 non-equivalent | PASS, 7,095 flops, 0 non-equivalent, black box only `sram_2k_macro` |
| GLS (Xcelium, no SDF) | PASS, boot 535,898 cycles, memories as RTL models | PASS, boot 535,898 cycles, school macro model |

Logic ROM area (`SRAM=1 ROM=1` build): Boot ROM 10,721 µm² (2 lookup copies for 2 ports, about 5,360 each), App ROM 1,483 µm² (2 copies, the App firmware is small). Total 12,204 µm², smaller than 16,000 µm² if 2 macros were used for the ROM. The `RAM_Macro_Axi` wrapper adds 515 µm² outside the macro. Compared with the black box build, logic grows by 12,387 µm² (17%), close to the Yosys estimate at home (13%).

Period sweep (`CG=1`, WNS positive at every period tried):

| Period | Black box: WNS | Black box: area | `SRAM=1 ROM=1`: WNS | `SRAM=1 ROM=1`: WNS / period | `SRAM=1 ROM=1`: area |
| --- | --- | --- | --- | --- | --- |
| 20 ns | +6.977 ns | 73,316 µm² | +7.124 ns | 35.6% | 101,597 µm² |
| 12 ns | +1.640 ns | 73,216 µm² | +2.173 ns | 18.1% | 101,371 µm² |
| 11 ns | | | +1.113 ns | 10.1% | 101,560 µm² |
| 10 ns | +0.786 ns | 73,478 µm² | +0.519 ns | 5.2% | 101,710 µm² |
| 8 ns | +0.458 ns | 74,054 µm² | +0.461 ns | 5.8% | 101,878 µm² |
| 7 ns | +0.011 ns | 74,108 µm² | +0.033 ns | 0.5% | 102,313 µm² |
| 6 ns | +0.001 ns | 74,545 µm² | +0.001 ns | 0% | 103,019 µm² |

- Genus optimizes until the slack is just non-negative and then stops, so a WNS near 0 at 7 and 6 ns means it passes but with larger cells. The first failing period has not been found, synthesis-level F_max is at least 166 MHz for both builds. The area grows only about 1.6% from 12 down to 6 ns.
- Clock gating (black box build, 20 ns): `CG=0` is 83,313 µm² and its power is 2.24 times that of `CG=1`, so clock gating cuts 12% of the area and 55% of the power.
- The Genus power uses the default switching activity and is only for relative comparison between runs. The `SRAM=1 ROM=1` build adds the power of the 2 macros from the `.lib`, so it is about 9 times higher than the black box build and cannot be compared directly.
- The black box sweep ran before `synth.tcl` had `optimize_constant_feedback_seqs false` (46 flops with D tied to a constant), the difference is below 0.05 ns. The `SRAM=1 ROM=1` sweep ran with the fixed `synth.tcl`.

Period fixed by the rule in section "Run order" (the smallest period whose WNS is still at least 10% of the period, from the `SRAM=1 ROM=1` table): 11 ns (about 91 MHz), just past the threshold with 10.1%. Phát fixed 11 ns on 18/11, and the default `PERIOD` of `synth.tcl` was changed to 11. Fallback rule: if Tempus after route reports negative WNS and Innovus cannot fix it, switch to 12 ns (WNS 18.1%), rerun `make asic-genus SRAM=1 ROM=1 PERIOD=12` and then Innovus.

Before running Innovus: the netlist and SDC in `asic/out_genus/` on the server are currently the `SRAM=1 ROM=1` build at 20 ns (Innovus and Tempus read `asic/out_genus/ASIC_Top_synth.sdc`). `make asic-genus SRAM=1 ROM=1` must be rerun (the default is now 11 ns), and only then `make asic-innovus`.

Macro `sram_2k_macro` data (`asic/reports/sram_macro_info.txt` and read on the server): 80 × 100 µm, 8,000 µm², `.lib` typical corner 1.0 V 25 °C. `CLK` to `Q` 1.20 ns, setup 0.35 to 0.40 ns, hold 0.20 ns. The school Verilog model: it reads `Q` out after `T_ACCESS`, with `CEN=1` `Q` holds, on a write `Q` keeps the old value, the memory array starts at 0, and with an X control pin `Q` goes X even when `CEN=1`. All the wrapper assumptions are correct.

Other tool: Voltus v23.14 opens, XL license, so step 10 of the flow can be done on the server.

Lint reports (`pre_syn_design_lint.rpt`, `post_syn_design_lint.rpt`): the version saved on 18/11 is the full one (the `SRAM=1 ROM=1` version weighs 7.4 MB because it lists 73,461 constant pins of the logic ROM and 32,477 instances). From the next save on, `asic/genus/save.sh` cuts each list to its first 50 lines with one line stating how many lines were cut. It keeps every heading, every `Total number` line, the `lib_cell` list (used to see scan cells slipping in) and the `Summary` table. The full version stays on the server in `asic/out_genus/reports/audit/` until the next Genus run. Tried at home on the 18/11 reports: the `SRAM=1 ROM=1` version went from 7.2 MB to 60 KB, every line outside the lists is kept, and the other files are byte-identical.

## Genus results (12/11/2026)

Genus 21.10, GPDK45 `slow_vdd1v0` (0.9 V, 125 °C), top `ASIC_Top`, `CG=1`, 4 memories as black boxes. The 20 ns reports are in `asic/reports/genus/` (`cab84df`).

| Metric (20 ns) | Value |
| --- | --- |
| Timing | Pass, slack +6.977 ns, worst path 12.774 ns |
| Worst path | Main core: `MEM_WB_Reg/Rd_WB` through `Forwarding_Unit`, the ALU comparator, to `PC[31]` |
| Logic area | 73,256 µm², 24,791 cells (excluding memories) |
| Flip-flops | 7,069, of which 6,234 (88%) are gated by 213 clock gating cells |
| Scan flops, latches | 8 `SMDFFHQX1` cells (see the note below the sweep table), 0 latch |
| Design rule | 0 violations of max transition, max capacitance, max fanout (reset tree buffered) |
| Constraints | 0 inputs or outputs missing delay, slew or load |
| Run time | About 10 minutes |

Period sweep on the same day (reports are still on the server in `asic/out_sweep/`, not in the repo yet):

| Period | Slack (WNS) | Estimated F_max | Logic area | Design rule |
| --- | --- | --- | --- | --- |
| 20 ns | +6.977 ns | 77 MHz | 73,256 µm² | 0 violations |
| 12 ns | +1.737 ns | 97 MHz | 73,314 µm² | 0 violations |
| 10 ns | +0.625 ns | 107 MHz | 73,436 µm² | 0 violations |
| 8 ns | +0.175 ns | 128 MHz | 74,114 µm² | 0 violations |

F_max = 1 / (period − WNS), only an estimate from the worst path, including the 0.15 ns uncertainty. 7 ns and 6 ns were swept on 18/11 (section above).

Points to know when reading the reports:

- `summary.txt` says `flops=7061` and `scan_flops=0`, but `clock_gating.rpt` counts 7,069 flops. The 8-flop difference is the `SMDFFHQX1` cell (a flop with a built-in mux, part of the scan cell family of gsclib045), seen in the cell list at the end of `post_syn_design_lint.rpt`. The 12/11 run only banned and counted the name `SDFF*`, so it missed them. Genus uses them as flops with a mux, not as a scan chain, so function and timing are not wrong, but the criterion "0 scan flop" is not met. `synth.tcl` was fixed on 13/11 (bans and counts `SEDFF*`, `SMDFF*` as well), confirmed on 18/11: `scan_flops=0`, `flops=7069`.
- `pre_syn_timing_intent.rpt` reports "multiple drivers" on `clk`, `app_instr_addr`, `boot_addr`, `reg_raddr`, `reg_wdata`, `reg_wen`, `reg_wstrb`. These are all nets connected to the pins of the 4 black box memories: Genus does not know the pin direction of an unresolved module so it treats them as drivers. Not an RTL error.
- The netlist still has 68 `assign` statements (`reg_wstrb` 4, `reg_wdata` 32, `reg_raddr` 32 bit), same cause as above. Innovus does not accept `assign`. The SRAM wrappers and logic ROMs exist since 16/11, so the netlist for Innovus (P-21) is the `SRAM=1 ROM=1` build, confirmed on 18/11: `assigns=0`.
- `post_syn_design_lint.rpt` reports 502 module pins with no driver. All have fanout 0: they are unused bits (the high address bits of the AXI slave, the constant `stall` pin of the Main core), harmless.
- `gates.rpt` is not put into the repo because it lists every library cell with its area.

## Work that can only be done on the school server (Phát, P-20 and P-21)

Noted 09/11/2026. The work below needs GPDK45, the SRAM macro or the Cadence tools, so it cannot be done at home.

| Task | Needs | Note |
| --- | --- | --- |
| Fix `CLK_PERIOD_NS` and `IO_DELAY_NS` | Genus with GPDK45, pad data | Since 12/11 the I/O delay is scaled at 24% and 20% of the period as in Lab 01, so only the period is left to fix. Done 18/11: 11 ns fixed from the `SRAM=1 ROM=1` sweep table (section "Results of the 18/11/2026 run"), tell Nguyên to close N-30 |
| Run Genus with `ASIC_Top` as top, load `ASIC_Top.sdc` | GPDK45 | Run on 12/11 with `make asic-genus`, passes from 20 to 8 ns, reset tree buffered. Left: sweep 7 and 6 ns, the `CG=0` build. Recovery and removal of the reset are checked with Tempus |
| Read the area and access time of the macro `sram_2k` | `.lib`, `.lef` of the macro on the server | Add the memory area to the Yosys and Genus numbers, check whether the `Q` delay fits in one cycle |
| Equivalence check of the netlist against the RTL | Conformal LEC | After Genus |
| Netlist simulation (GLS) | Behavioral model of the GPDK45 cells | `RISCV_Core_prog_tb` can be reused (wrap the register printing in `ifndef GLS`) |
| Innovus, FPGA and ASIC PPA comparison (P-21) | Innovus, Tempus | FPGA numbers in `docs/project/PPA_FPGA.md` |
