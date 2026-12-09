# Test Plan UVM — SHA-256 AXI4-Lite Slave

> Written in Week 6, updated 25/10/2026 for P-08 and I-05, 30/10/2026 for P-17, 05/11/2026 for P-19 · Author: Phát (DV) · Serves: P-08 (random sequences, done), P-17 (DPI scoreboard, done), P-19 (coverage, done)
> Register map and contract: `docs/spec/SHA256_Register_Map.md`

## 1. Scope and goals

**DUT:** `SHA256_Wrapper` (AXI4-Lite slave, base `0x5000_0000`) wraps `SHA256_Core` (66 cycles from START to DONE for each block).

**Goals:** prove (a) the hash is correct for every message length, (b) the register protocol is correct (START/INIT/BUSY/DONE), (c) AXI4-Lite compliance under every handshake order and delay, (d) correct recovery after reset, (e) no data corruption under out-of-order accesses.

**Out of scope:** Secure Boot logic at SoC level (Week 10), Dual-Port ROM and SYSCSR.

## 2. Fixed parameters (I-05)

| # | Parameter | Source |
| --- | --- | --- |
| A1 | Unused offsets in the 64 KB window (`0x48`, `0x4C`, `0x70`–`0xFFFF`): `OKAY`, read 0, write ignored, no alias. Outside every slave: `DECERR` from the default slave of `SoC_Top` | I-05, RTL fixed in `a968cce` |
| A2 | Block latency = 66 cycles from the accepted START to DONE (64 rounds + 1 H addition + 1 AXI command accept). The sequence waits for DONE for at most `poll_limit` = 500 STATUS reads | I-05 |
| A3 | `DONE` is sticky, cleared by START. A BLOCK or START write while `BUSY` is ignored | HAL contract #3, #4, #6 |
| A4 | Reset is active-high in the RTL, the UVM interface is active-low (`rst_n`) → `tb_sha256_top` connects `~rst_n` | – |
| A5 | The wrapper ignores `WSTRB`, every write always writes the whole word | HAL contract #7 |

## 3. Verification architecture

Reuse the existing AXI4-Lite agent (driver, monitor, sequencer, SVA in `axi4_lite_if`). The top `dv/env/tb_sha256_top.sv` connects the agent directly to the real DUT.

| Component | Role | Status |
| --- | --- | --- |
| `dv/env/sha256_ref.svh` | SHA-256 reference model in SV (same algorithm as `fw/hal/test/sha256_ref.c`) | Done (P-08) |
| `dv/tests/sha256_seq_lib.svh` | Self-checking sequences: hash a message following the HAL flow, compare with `sha256_ref`, collect errors and skip results cut by a reset | Done (P-08) |
| `dv/tests/sha256_tests.svh` | `sha256_base_test` + child tests, each test overrides `run_stimulus()` | Done (P-08) |
| `dv/env/sha256_ref_dpi.c` + `sha256_scoreboard` | Golden model wrapping `fw/hal/test/sha256_ref.c` through DPI-C, passive scoreboard rebuilds the block from the BLOCK writes, predicts every read (STATUS, HASH, registers that read 0) | Done (P-17), enabled in every `sha256_*` test |
| `sha256_reg_model` | Cycle-accurate register model: BLOCK (W), CTRL, STATUS, HASH (RO), BUSY from the START edge + 1 to + 65, DONE and the new digest from + 66, writes ignored while BUSY, block unknown after reset | Done (P-17), in `sha256_scoreboard.svh` |
| `dv/env/sha256_coverage.svh` | Covergroups of section 6, passive subscriber on the AXI monitor, compiled only with `+define+HROT_COV` (`make cov`) | Done (P-19, 05/11) |

`axi4_lite_scoreboard` (generic memory model) is **not used** for this DUT because RO/W1-clear/side-effect registers do not fit a memory model.

The `hash_msg` function in `sha256_base_seq` (parameters: message content, random AXI delay, BLOCK write order, interleaved STATUS reads) follows the HAL flow exactly: check BUSY → write 16 BLOCK → write CTRL → poll STATUS until DONE (with timeout) → read 8 HASH.

## 4. Feature list to verify (Verification Plan)

| ID | Feature | Check / PASS criterion | Method | Priority |
| --- | --- | --- | --- | --- |
| F-REG-01 | Value after reset | STATUS=0, BLOCK/CTRL read 0, HASH reads IV (the core loads IV on reset) | Read test | High |
| F-REG-02 | BLOCK is write-only, always writes the whole word | A write with any WSTRB still writes the whole word (A5), a BLOCK read returns 0. Checked indirectly through the hash | Directed | High |
| F-REG-03 | RO registers are not overwritten | A write to STATUS/HASH does not change the value | Scoreboard | Medium |
| F-REG-04 | Address outside the map | Per A1; no side effect on the state | Scoreboard | Medium |
| F-HASH-01 | One block, standard KAT | Empty digest, "abc" match NIST | KAT test | High |
| F-HASH-02 | Multiple blocks, chaining | "abcdbcde…nopq" (56 bytes, 2 blocks) and 1M×'a' match | KAT test | High |
| F-HASH-03 | Every boundary length | Lengths 0,1,55,56,57,63,64,65,119,120,127,128 match the golden model | Directed + rand | High |
| F-HASH-04 | Correct INIT | INIT reloads IV: two consecutive messages are independent; without INIT the blocks chain | Directed | High |
| F-CTL-01 | START clears itself | After START, writing CTRL again does not start another run | Scoreboard | High |
| F-CTL-02 | BUSY/DONE in the right phase | START → BUSY=1,DONE=0 → BUSY=0,DONE=1, never both 1 | Sequence + scoreboard | High |
| F-CTL-03 | DONE sticky, cleared by START | DONE stays 1 over many reads, goes to 0 at the next START | Scoreboard | High |
| F-CTL-04 | Block latency | DONE exactly 66 cycles after the accepted START (A2) | SVA | Medium |
| F-CTL-05 | START while BUSY | Ignored, the running hash does not change | Directed | High |
| F-CTL-06 | BLOCK write while BUSY | Ignored, the running hash does not change | Directed | High |
| F-CTL-07 | HASH read before DONE | Does not hang the bus; (value not checked) | Directed | Low |
| F-RST-01 | Reset in the middle | Reset while BUSY → STATUS=0, IV restored, the next message is correct | Directed | High |
| F-AXI-01 | AW/W arrive in any order | AW before W, W before AW, simultaneous | Rand delay | High |
| F-AXI-02 | Back-pressure | BREADY/RREADY delayed 0–8 cycles, DUT stays stable | Rand delay + SVA | High |
| F-AXI-03 | Interleaved reads/writes while BUSY | Continuous STATUS reads while writing the next block | Stress | High |
| F-AXI-04 | Protocol compliance | 0 SVA errors (`assert_fail_count == 0`) | Existing SVA | High |
| F-ROB-01 | Noisy data (Week 10) | Illegal address/WSTRB/order does not corrupt the running message or hang the bus | Noise test | Medium |

## 5. Test list

Run with `vsim -c -do "set DUT sha256; set TEST <name>; do run_uvm.do"`.

Done (P-08, 25/10):

| Test | Sequence | Feature | Notes |
| --- | --- | --- | --- |
| `sha256_kat_test` | `sha256_kat_seq`: empty, "abc", 56 bytes | F-HASH-01/02 | Hard-coded answers, independent of the SV model |
| `sha256_ctl_test` | `sha256_ctl_seq`: garbage and START while BUSY, early HASH read, sticky DONE, CTRL without START, writes to RO and unused offsets, chaining, INIT reloads IV | F-CTL-01/03/05/06/07, F-HASH-04, F-REG-03/04 | Fixed order, independent of delay |
| `sha256_rand_test` | `sha256_rand_seq`: weighted lengths toward the boundaries, AXI delay, random BLOCK write order and HASH read order, interleaved STATUS reads | F-HASH-03, F-AXI-01/02/03 | `+NUM_MSGS=<n>` (default 40), `+MAX_LEN=<byte>` (default 600, every length including the boundaries is ≤ `MAX_LEN` since 05/11). Add `+RESET_AT_NS=<t>` to check F-RST-01, `+RESET_EVERY_NS=<t>` to repeat the reset every t to 2t ns (P-19) |
| `sha256_reg_test` | `sha256_reg_seq` (P-19): read the whole map after reset, CTRL without START while IDLE and while BUSY, START without INIT while IDLE, BLOCK write with WSTRB other than `F`, first poll already sees DONE | F-REG-01, F-REG-02, F-CTL-01 | Must run right after reset (while still IDLE) |
| `sha256_full_test` | reg → KAT → ctl → rand | the items above | Part of `make test` |
| `sha256_alias_test` | `sha256_alias_seq`: offsets from `0x100` up | F-REG-04 | Found the alias bug, RTL fixed in `a968cce`. Not part of `make test` |

Not done yet (to do when needed, the coverage in section 6 is already reached without them):

| Test | Feature | Notes |
| --- | --- | --- |
| `sha256_len_sweep_test` | F-HASH-03 | Sweep every length 0..300 bytes, today only `sha256_rand_test` picks them randomly with weights |
| `sha256_reset_mid_op_test` | F-RST-01 | Reset at a random phase while BUSY. Since P-19, `+RESET_EVERY_NS` already makes the reset hit every phase (`cg_reset` 100%) |
| `sha256_axi_stress_test` | F-AXI-03 | Continuous maximum back-pressure |
| `sha256_noise_test` | F-ROB-01 | Insert illegal transactions into the legal flow |

**Seed:** every random test should run at least 20 seeds before the final report. P-08 ran only 3 seeds per test.

## 6. Functional Coverage (P-19)

The covergroups are in `dv/env/sha256_coverage.svh`. It is a passive subscriber on the AXI monitor, like `sha256_scoreboard`, and rebuilds the BUSY/DONE phase, the block sequence and the message length from the bus by itself. It is compiled only with `+define+HROT_COV`, so `make test` and the Verilator build do not change. Run it with `make cov` (`sim/cov.sh`, section 6.1).

| Covergroup | Sampling points (bins) |
| --- | --- |
| `cg_reg_access` | register class {BLOCK, CTRL, STATUS, HASH, unused offset in `0x00`–`0xFF`, from `0x100` up} × read/write, `wstrb` of the write ∈ {F, 0, single lane, other} |
| `cg_msg` | length {0, 1–54, 55, 56, 57–62, 63, 64, 65–118, 119, 120, 121–127, 128, >128} and block count {1, 2, 3, 4+}. A message is a chain of START beginning with INIT, the length is read from the pad of the last block (word 14, 15), sampled only when the block count matches the length, so the random blocks of `sha256_ctl_seq` are not counted |
| `cg_ctrl` | `INIT` × `START` × phase (IDLE/BUSY/DONE) at the CTRL write, including START while BUSY |
| `cg_block_write` | phase at the BLOCK write, including a write while BUSY (must be ignored) |
| `cg_status` | STATUS value change between two reads: IDLE→BUSY, BUSY→DONE, DONE→BUSY, stay BUSY, stay DONE, stay IDLE |
| `cg_axi` | AWVALID/WVALID order {AW first, W first, same time}, response delay {0–1, 2–4, 5+} × read/write, idle gap before the request {0–1, 2–4, 5+} cycles, measured on the bus (the monitor records the first VALID rising edge and the B/R edge) |
| `cg_reset` | phase when the reset arrives: IDLE, BUSY early (cycles 1–22), middle (23–44), late (45–65), DONE |
| `cg_poll` | number of STATUS reads after START until DONE is first seen {1, 2–10, >10} |

**Closure target:** functional coverage 100% (an unreachable bin needs a waiver with a reason), code coverage (statement, branch) ≥ 95% on `SHA256_Wrapper`, ≥ 90% on `SHA256_Core`, 0 UVM errors, 0 SVA errors.

**Result 05/11 (Questa 10.2c, `make cov`):** all 8 covergroups 100%, no waiver needed. `SHA256_Wrapper` and `SHA256_Core` reach 100% statement, branch, condition and expression. `AXI4_Lite_Slave_Template` 94.1% statement, 90% branch: the `default` branch of two FSMs is missing (unreachable) and the `AWVALID = 0` term in `reg_wen` (the agent always sends AW together with W).

### 6.1 `make cov`

`sim/cov.sh` runs the core, SHA-256 and APB tests on Questa with code coverage on the RTL (`+cover=sbcef`) and covergroups enabled, merges the UCDBs and writes to `build/cov/`: `merged.ucdb`, `cvg.txt` (every bin), `code.txt` (per design unit), `html/`, `summary.txt`. The script returns code 0 when every run PASSes and meets the targets above. Besides SHA-256, the same run also has:

- APB (`dv/env/apb_coverage.svh`): slave window × read/write, PSLVERR, wait state of the RAM model, PSTRB, registers of GPIO, TIMER and both sides of the Mailbox, both buses ending a Mailbox transfer on the same edge, rising and falling edges of the 4 interrupt wires. 100%. GPIO, TIMER, Mailbox reach 100% code coverage.
- Core, assertions (07/11): `dv/tb/RISCV_Core_sva.sv`, 11 assertions bound into every `RISCV_Core` (data port, fetch, trap), run in every core TB and on both cores of the SoC firmware TBs, 0 FAILs. Three bugs were injected into `CSR_Unit` (wrong mepc, MPIE always 1, wrong mtvec): the assertions caught all 3, but `core_trap_test` did not catch the MPIE bug.
- Core (`RISCV_Core_prog_tb` with `+define+HROT_COV`): every RV32I, Zicsr, FENCE, FENCE.I, ECALL, EBREAK, MRET, WFI instruction, load/store × with and without `bus_stall`, every trap cause × stall, forwarding, load-use, branch, redirect. 100%. Code coverage of the core is 99% statement, 98.6% branch. What is missing is the unreachable `default` branch of muxes (`ALU`, `ALU_decoder`, forwarding in `RISCV_Core`) and two redundant blocking terms (`illegal_ID` together with `Branch_ID_out`/`Jump_ID_out`, because `Control_Unit` already does not raise these two signals for a wrong opcode).

Coverage found 4 test gaps, closed on 05/11: the `ORI` instruction never ran (`core_isa_test` has `ori` only in the `fail` branch), FENCE, FENCE.I, WFI were in no program, reserved opcodes (funct3 010/011 branches, JALR funct3 ≠ 0, unknown funct7, URET, SRET...), CSRs `mvendorid`/`marchid`/`mimpid`, writes to `mcause`/`mtval` and the external interrupt masked by `mie.MEIE` were not checked. All were added to `core_isa_test` and `core_trap_test`.

## 7. Overall PASS/FAIL criteria

- A test PASSes when: there is no `UVM_ERROR/UVM_FATAL`, `assert_fail_count == 0`, the sequence has no collected error left, and the global timeout (`+TEST_TIMEOUT_US`) is not hit. The memory scoreboard is off for this DUT (`has_mem_scoreboard = 0`), the SHA scoreboard is on (`has_sha_scoreboard = 1`, P-17).
- Every failing test must be reproducible with `TEST`+`SEED` (written to the log).
- Every RTL bug found is recorded in the bug table with ID, detecting test, seed.

## 8. Implementation roadmap

| Week | Work |
| --- | --- |
| 6 (done) | This test plan + HAL (`fw/hal`) + existing C golden model |
| 7 (done, P-08) | SV model, self-checking sequences and the 5 tests already listed in section 5, run on the real DUT |
| 10 (P-17, due 15/11) | DPI golden model, `sha256_scoreboard`, `sha256_reg_model`: done 30/10. The missing tests in section 5 are not done |
| 11 (P-18, due 22/11) | Full-SoC UVM regression |
| 12 (P-19, due 29/11) | Covergroups of section 6 and `make cov`: done 05/11, every covergroup 100% |
| 13 (P-20) | Coverage report for M4 |

## 9. Dependencies and risks

- **SHA-256 RTL:** complete and matches the contract. The alias bug at offset ≥ `0x100` found by P-08 was fixed in `a968cce`.
- **Different reset polarity** between the RTL (active-high) and the UVM interface (active-low): handled in `tb_sha256_top`.
- **Parameters:** A1, A2 fixed at I-05 (section 2).
