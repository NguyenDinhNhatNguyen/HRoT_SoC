# SHA-256 Accelerator — Register Map & HW/SW Contract

> Owner: Phát (HAL). Updated 25/10/2026, matches RTL `rtl/crypto/SHA256_Wrapper.v` + `SHA256_Core.v` (Nguyên) and VP `vp/src/SHA256_VP_Wrapper.h`. Parameters fixed at interface I-05 in the sheet.
> Source of truth on the software side: `fw/hal/sha256_regs.h` (base address taken from `fw/hal/soc_map.h`).

AXI4-Lite slave at `0x5000_0000`. `SoC_Top` gives SHA-256 a 64 KB window (`0x5000_0000`–`0x5000_FFFF`).

| Offset | Name | Access | Description |
| --- | --- | --- | --- |
| 0x00–0x3C | `BLOCK[0..15]` | W | 512-bit message block. `BLOCK[0]` = W0, the first byte of the message is at bit [31:24]. Reads return 0 |
| 0x40 | `CTRL` | W | bit0 `START` (self-clearing), bit1 `INIT` |
| 0x44 | `STATUS` | R | bit0 `DONE` (sticky), bit1 `BUSY` |
| 0x48–0x4C | reserved | – | Reads return 0, writes ignored |
| 0x50–0x6C | `HASH[0..7]` | R | 256-bit digest. `HASH[0]` = H0 = `hash_out[255:224]` |
| 0x70–0xFFFF | empty | – | Reads return 0, writes ignored, no alias into registers (fixed 25/10, commit `a968cce`) |

Every access inside the window returns `OKAY`. An address outside every slave of the Master bus returns `DECERR` (default slave in `SoC_Top`).

## Behavior contract (the HAL relies on the following)

1. Write all of `BLOCK[0..15]`, then write `CTRL`. The first block of a message is written with `START|INIT`, the following blocks with `START` (no `INIT`).
2. `INIT` loads the IV (H0..H7) before compression. Without `INIT`, compression **continues from the H state of the previous block** (chaining). The core keeps H between blocks and adds the old H to the result after 64 rounds.
3. `START` clears `DONE` and sets `BUSY` as soon as the write transaction is accepted (before BVALID), so the HAL does not read a stale `DONE` by mistake.
4. When a block is finished: `BUSY=0`, `DONE=1`, **kept until the next START** (not a 1-cycle pulse).
5. `HASH` is valid when `DONE=1`.
6. Writes to `BLOCK`/`START` while `BUSY=1` are ignored. The HAL deliberately does not do this (it checks `BUSY` first), and the UVM tests this behavior in `sha256_ctl_seq`.
7. Accesses are always 32-bit aligned. The wrapper ignores `WSTRB`, and every write always writes the whole word.

## Fixed parameters (I-05)

| Item | Value | Note |
| --- | --- | --- |
| Latency of one block | **66 cycles** from `START` being accepted to `DONE` | Core 64 rounds + 1 cycle to add H, plus 1 cycle to receive the command over AXI |
| Empty offsets in the window | `OKAY`, reads return 0, writes ignored | Includes `0x48`, `0x4C` and `0x70`–`0xFFFF` |
| Outside every slave | `DECERR` | Default slave of `SoC_Top` |

## Verification

- HAL on the host: `make -C fw/hal/test test` (behavioral model that follows the contract above exactly).
- UVM on the real DUT (P-08): `sha256_full_test` (KAT, control, random messages), `sha256_alias_test` (offset `0x100` and above), run with `set DUT sha256` in `sim/run_uvm.do`.
- VP: `make vp` runs the real HAL on the SystemC model of SHA-256.
