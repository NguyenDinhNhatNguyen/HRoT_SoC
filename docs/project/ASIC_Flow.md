# ASIC Flow of HRoT_SoC

> Draft 15/11/2026 (Nguyên). Readers: the Team lead and Phát, when running and reviewing each step. Progress follows task P-33 in the [Google Sheet "Two-zone Architecture Progress"](https://docs.google.com/spreadsheets/d/1KRVgqhBQTtMYmXy_JcUepT4pIpEweyZhe4eJqxbCPAY/edit) (from 25/11). When the two places disagree, follow the sheet. The "ASIC Flow" tab of the [old sheet](https://docs.google.com/spreadsheets/d/13jJj9UP1Cxr8ZNFqzQnNTaiulD2_HaKOWAONfCnZnU4/edit) keeps the step-by-step progress up to 25/11.

## 1. Summary

- The flow has 11 steps, from RTL to report. All 11 steps have run and passed: Genus, LEC and GLS on 18/11, Innovus and Tempus signoff on 25/11, then a rerun of the whole flow on the RTL after M7 on 04/12 (P-33), with LEC after route, GLS with SDF and power added, and a rerun on 09/12 with the 16 KB Boot ROM after M9 (all 11 steps). Results are in `asic/README.md`.
- All draft scripts are based on the flow that really ran for RV32i-SoC (the CE434 project, same team, same server and GPDK45 PDK). All of them have run on HRoT_SoC since 18/11.
- LEC (step 3) can run right away on the current netlist, because the memory is a black box on both sides.
- The two 4 KB RAMs have an SRAM wrapper (phase 1) and the two 4 KB ROMs are logic generated from hex files (phase 2), both since 16/11. Enable them with `make asic-genus SRAM=1 ROM=1`. Run on the server on 18/11: 2 macros, 0 black boxes, 0 `assign`, 101,597 µm², LEC and GLS PASS. ROM logic 12,204 µm².
- Innovus (steps 5 to 8) ran on 25/11 on the `SRAM=1 ROM=1` netlist at 11 ns: 0 DRC, 0 antenna, 0 connectivity after `editTrim`. Tempus signoff failed by 10 ps, and one ECO round fixed it: setup +0.042 ns, hold +0.020 ns. Die 443 × 440 µm.
- Run of 04/12 (P-33), netlist with 4 macros and 4 SPI pins: die 518.8 × 515.7 µm, density outside macros 71.4%, Tempus signoff setup +0.014 ns, hold +0.020 ns at 11 ns with no ECO. 14 `VSS` connectivity errors and 1 DRC after `editTrim` were all fixed by one `ecoRoute`, and `run_all.tcl` now has this step. GLS with SDF PASS, 0 timing violations. Power 2.625 mW vectorless, 1.539 mW by SAIF over two boots.
- Run of 09/12 (16 KB Boot ROM): Genus 146,887 µm², die 526.4 × 524.2 µm, density outside macros 73.4%. After route, setup was negative 3 ps (Tempus negative 23 ps) because filler, `editTrim` and `ecoRoute`, which run after `optDesign`, lost about 50 ps. One manual ECO round (remove filler, `optDesign -postRoute` with an 80 ps target, add filler again) gave Tempus signoff setup +0.071 ns, hold +0.019 ns. GLS with SDF PASS, 0 timing violations, boot 917,163 cycles. Power 2.682 mW vectorless, 1.492 mW by SAIF at 11 ns.
- Main risk: `run_all.tcl` can end the route with negative setup as on 09/12, and then a manual ECO is needed. `.gitignore` blocks every file whose name starts with `sram_2k_macro`, so the wrapper must not be named that way.

## 2. Steps

Tools on the server follow `docs/flow_notes.md` of RV32i-SoC: Genus and Innovus 21.1, Conformal_Asic 24.1 (no Conformal_Ultra), Tempus and Voltus 23.1, Xcelium. Genus 21.10 according to `asic/README.md`.

| # | Step | Command | Input | Acceptance gate | Status |
| --- | --- | --- | --- | --- | --- |
| 1 | RTL, simulation | `make test` | `rtl/`, `dv/` | `All checks passed`, 22/22 | Done (13/11) |
| 2 | Synthesis | `make asic-genus` | `asic/ASIC_Top.v`, `asic/ASIC_Top.sdc` | Slack >= 0, 0 latch, 0 scan flop, 0 design rule violations | Done 18/11: 0 scan flop, passes from 20 down to 6 ns for both netlists, 11 ns chosen. Rerun 04/12: 4 macros, 9,427 flops, 142,106 µm², WNS +1.085 ns, 1 latch from `Clock_Gate.v` (Tempus checked clock gating and it passes). Rerun 09/12 (16 KB Boot ROM): 146,887 µm², WNS +1.081 ns |
| 3 | LEC | `make asic-lec` | RTL, Genus netlist | 0 non-equivalent, 0 abort, black boxes are only memories | Done 18/11: PASS for both netlists, after `synth.tcl` added `optimize_constant_feedback_seqs false`. Rerun 04/12 and 09/12: PASS 9,381 points. After route (`G2G=1`) PASS 9,317 points |
| 4 | Netlist simulation | `make asic-gls` | Netlist, cell model, 3 hex files from `make fw` | `ASIC_Top_tb RESULT: PASS`, same as RTL simulation | Done 18/11: PASS for both netlists, boot 535,898 cycles as in RTL, the `SRAM=1 ROM=1` version uses the school's macro model. Rerun 04/12: PASS, boot 800,564 cycles. Netlist after route with SDF (`SDF=...`, cell model with timing from the full library): PASS, 0 timing violations. Rerun 09/12: both PASS, boot 917,163 cycles |
| 5 | Floorplan, power | `make asic-innovus` | Netlist, SDC, LEF | `verifyGeometry` 0 errors | Done 25/11: 0 errors, 2 macros against the left edge. Rerun 04/12: 4 macros in 4 left corners, die 518.8 × 515.7 µm. Rerun 09/12: die 526.4 × 524.2 µm |
| 6 | Placement | as above | as above | 0 unplaced cells, overflow below 0.5% | Done 25/11: overflow 0.00%, density 67.6%. Rerun 04/12: final density outside macros 71.4%. Rerun 09/12: 73.4% |
| 7 | CTS | as above | as above | Skew <= 80 ps, hold >= 0 | 25/11: hold +0.020 ns passes. Skew 100 ps at the setup corner, not yet at the 80 ps target (97.7% of clock sink points within the window). Timing after route still passes. Rerun 04/12: skew 116 ps, hold +0.020 ns. Rerun 09/12: skew 122 ps |
| 8 | Route, filler, checks | as above | as above | 0 DRC, 0 connectivity errors, 0 antenna | Done 25/11: 0 DRC, 0 antenna, 0 connectivity errors after `editTrim` (1 open `VSS` wire stub). Rerun 04/12: 14 `VSS` errors and 1 Metal1 DRC after `editTrim`, one `ecoRoute` brought it to 0 DRC, 0 connectivity errors, 0 antenna. Rerun 09/12: 1 Metal1 DRC, `ecoRoute` on the script's box fixed it to 0, 0 connectivity errors, 0 antenna |
| 9 | Signoff STA | `make asic-sta SPEF=... NETLIST=... SDC=...` | Netlist after route, SPEF | Setup, hold, recovery, removal >= 0 | Done 25/11 after ECO: setup +0.042, hold +0.020, recovery +8.912, removal +0.173 ns. Rerun 04/12, no ECO: setup +0.014, hold +0.020, recovery +9.001, removal +0.106 ns. Rerun 09/12: setup −0.023 ns before ECO, after one manual ECO round setup +0.071, hold +0.019, recovery +8.589, removal +0.128 ns |
| 10 | Power | `make asic-power` | Database after route, SPEF, SAIF from `SAIF=1 NETLIST=asic/out_innovus/ASIC_Top_pnr.v make asic-gls` | mW number per testcase | Done 04/12: 2.625 mW vectorless, 1.539 mW by SAIF over two boots (clock 10 ns, about 1.40 mW at 11 ns), SAIF covers 99.7% of nets. Rerun 09/12 on the database after ECO: 2.682 mW vectorless, 1.492 mW by SAIF at 11 ns, covers 99.72% of nets. IR drop not available yet |
| 11 | Save results | `make asic-lec-save`, `asic-pnr-save`, `asic-sta-save` | Text reports | Text files only, no files built from the PDK | Done 25/11, 04/12 and 09/12. The Innovus `.gz` files must be unpacked to remove the account name and then packed again |

Source of the acceptance gates of steps 5 to 8: `docs/flow_notes.md` section 3 of RV32i-SoC.

## 3. Tasks before running Innovus

| Task | Owner | Notes |
| --- | --- | --- |
| SRAM wrapper for the two RAMs (`master_ram`, `app_ram`) | Nguyên | Done 16/11, phase 1. Since M2 both RAMs use `rtl/mem/RAM_Macro_Axi.v` behind AXI (`BANKS` = 2 for the 8 KB Master RAM, 1 for the 4 KB App RAM), and `RAM_Macro_Core.v` was removed. Selected by `` `define SRAM_MACRO ``, off by default. The `sram_2k_macro` macro has 1 read-write port and no byte write, so `SB` and `SH` read and then write back, and `Q` comes out after 1 cycle |
| Genus reads the wrapper, ROM logic and the macro `.lib` | Nguyên writes, Phát runs | `make asic-genus SRAM=1 ROM=1`: no black boxes left, checks exactly 2 `sram_2k_macro` instances (4 since M7). Run on the server on 18/11, 25/11 and 04/12. Setting `` `define `` with the first file in the same `read_hdl` command has not been checked on the server. A post on the Cadence forum says this way works, and `read_hdl -define {name}` also exists (no official documentation seen), so if it fails, try `-define` after looking at `help read_hdl` |
| LEC with the wrapper and ROM logic | Nguyên writes, Phát runs | `make asic-lec SRAM=1 ROM=1` (same hex as the Genus run), the macro is a black box on both sides |
| Two 4 KB ROMs (`boot_rom`, `app_rom`) | Nguyên | Done 16/11, phase 2. The SRAM macro has no firmware content, so the ROM is logic: `fw/tools/gen_rom_v.py` generates `build/rom/rom_images.v` from hex (`make rom-images`), and `rtl/mem/ROM_Logic.v` replaces `Dual_Port_ROM` with `` `define ROM_LOGIC ``. Each read port is its own lookup table, read combinationally. The firmware is fixed in the netlist: when the firmware changes, rerun `make rom-images` and Genus |
| Fix the clock period | Phát | Done 18/11: 11 ns, the default of `synth.tcl`. The netlist in `asic/out_genus/` on the server must be rerun with `make asic-genus SRAM=1 ROM=1` at 11 ns before Innovus |
| Fix the core size | Phát | Set `CORE_W` and `CORE_H`, or leave `UTIL` at the default 0.60 in `asic/pnr/floorplan.tcl` |

Note on naming the wrapper file: `.gitignore` blocks `sram_2k_macro*`, `*.lib`, `*.lef`, `*_netlist.v` and `*_pnr.v`. A file named `sram_2k_macro_wrap.v` will not reach the repo and gives no error.

## 4. Known points from RV32i-SoC

| Point | Handling in the scripts |
| --- | --- |
| `BUFX2` is twice as tall, and `CLKBUFX2` violates the pin spacing. If the ban comes late, `place_opt_design` inserts 1,220 `CLKBUFX2` cells | Ban right after `init_design` |
| Hold after CTS close to 0 leaves the reset tree removal with only 6 ps spare | `setOptMode -holdTargetSlack 0.020` |
| Hold and removal are reported only in hold mode, otherwise `n/a` is written | The `slack_reports` function switches the mode when measuring |
| `ecoRoute -fix_drc` without a region reports wrongly | The `fix_drc_boxes` function reads `Bounds` from `drc.rpt` |
| LEC with macros: the black boxes must be declared before `read design`. The netlist has clock gating, so `set flatten model -gated_clock` is needed | In `asic/lec/run_lec.sh` |
| Tempus after route needs absolute paths | Written in `asic/sta/sta.tcl` |
| The macro only has a typical corner `.lib` | Both views share the same file, so the reports are slightly optimistic on paths through the macro |
| The GDS and CDL of the macro are not needed (lecturer, 22/10) | The GDS only has the part Innovus draws, the macro area is left empty, and this must be stated in the report |

## 5. Limits of the draft

- Run: The scripts of steps 2 to 11 have all run on the server (18/11, 25/11, 04/12, 09/12). The auxiliary commands are all wrapped in `try_cmd` so that they only report a warning.
- Checked at home: bash syntax, Tcl bracket balance, the `make -n` command tree, and that the generated LEC dofile is correct (46 RTL files, the same list as `synth.tcl`).
- Not decided: DFT. RV32i-SoC also bans scan flops and does no DFT. Proposal: keep it out of scope and note it in the report as a limit.
- SRAM wrapper: `make sim-ram` checks `RAM_Macro_Axi` at 4 KB and 8 KB sizes against a reference array. `make test` also runs `SoC_Top_tb` (with byte writes into App RAM), `SoC_Fw_tb` and `ASIC_Top_tb` with the RAM as a macro. The macro model belongs to the team (`dv/models/sram_macro_model.v`), and the real macro behavior (access time, `Q` during a write) is unknown, `make asic-macro-info` will tell. ROM logic: `ROM_Logic_tb` compares every word of the two ROMs with the hex files (about 86,000 checks), and `ASIC_Top_tb` boots through the ROM logic. A 1-bit error in the App package on flash or in the Boot ROM makes `ASIC_Top_tb` FAIL (since 01/12 there is no golden hash, the App package is checked by HMAC, and since M7 the App ROM is off-chip flash).
- Step 10 (`asic/pnr/power.tcl`) ran on 04/12 with the Voltus engine inside Innovus. Step 4 (`make asic-gls`) ran on 18/11 for both netlists, and on 04/12 and 09/12 for the netlist after route with SDF.

## 6. How to run on the server

```bash
cd ~/HRoT_SoC && git pull --rebase origin main
# fw/build/*.hex and build/rom/rom_images.v must exist (copy from the home machine, or make rom-images)
make asic-genus SRAM=1 ROM=1   # step 2, 11 ns default, no black boxes left
make asic-lec SRAM=1 ROM=1     # step 3
make asic-gls                  # step 4
make asic-innovus        # steps 5 to 8
make asic-sta            # step 9 before layout. After route: add SPEF=$PWD/asic/out_innovus/ASIC_Top.spef
make asic-lec-save asic-pnr-save asic-sta-save   # step 11, then commit asic/reports
```

Before committing, open `asic/reports/lec_macro/lec.txt` and check the paths: the log may contain the user name on the server. Do not use `git add -f`. Netlist, SPEF, SDF, GDS and the Innovus database stay in `asic/out_*`, which git ignores.

## 7. TBD list

| Item | Who decides |
| --- | --- |
| Area and timing of the ROM logic (longer instruction fetch path). If too large, consider shrinking the firmware or reusing a macro for the ROM | Measured 09/12: 16 KB Boot ROM 22,214 µm² (2 ports), Genus WNS still +1.081 ns, Tempus signoff passes. Nguyên decides whether to keep it |
| Official clock period | Phát. Fixed at 11 ns on 18/11 |
| Core size | Phát. Leaving `UTIL` at 0.60 lets the core grow by itself, die 526.4 × 524.2 µm on 09/12 |
| Whether Voltus runs on the server | Phát. Yes: the Voltus engine inside Innovus ran on 04/12 |
| Whether DFT is included | Team lead |

## History

| Date | Person | Change |
| --- | --- | --- |
| 15/11/2026 | Nguyên | First draft |
| 16/11/2026 | Nguyên | SRAM wrapper for the two RAMs (phase 1), `SRAM=1` for Genus and LEC |
| 16/11/2026 | Nguyên | Two ROMs as logic from hex files (phase 2), `ROM=1`, core test runs ISA on the macro RAM |
| 09/12/2026 | Phát | Recorded the rerun results of 09/12 (16 KB Boot ROM, manual ECO), fixed outdated items: TBD already answered, LEC report path, the sentences about the golden hash and the App ROM |
