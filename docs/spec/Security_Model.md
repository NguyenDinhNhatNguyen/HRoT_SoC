# Security model

This document lists the assets to protect, the assumed attackers, the security requirements (SR), how each requirement is implemented in RTL and which test checks it, and the known limits. For addresses and registers, see `SoC_Memory_Map.md`.

## Assets and trust boundary

| Asset | Location | Why it needs protection |
| --- | --- | --- |
| Secure boot code | Boot ROM `0x0000_0000` | Root of trust, runs before any other code |
| App firmware package (header, instructions, data, HMAC tag) | Flash outside `SoC_Top`, through 4 SPI pins (App ROM behind `SPI_Flash_Model`) | Must be verified before it runs. The tag covers the header, so the version and length cannot be changed. The package is not secret: the App core can read the flash through its own SPI after it is released |
| HMAC key | Secure ROM, `.rodata` of the Secure firmware (`fw/secure_boot/fw_key.h`, a test key because the repo is public) | Authenticates the origin of the firmware, not only its integrity. If the key leaks, fake firmware can be signed |
| Version threshold | Constant in Secure ROM (`FW_IMAGE_MIN_VERSION`, CMake variable `FW_MIN_VERSION`) | Prevents running old firmware that has bugs |
| Secure RAM | `0x1000_0000` | Holds the state of the Secure world |
| Boot Guard lock flag | SYSCSR `GUARD.LOCK` | Keeps the App isolated after bad firmware is detected |

Two worlds: **Secure** (Master core, AXI bus, APB peripherals, SHA-256) is the trusted zone. **App** (App core, its own RAM and peripherals) is the untrusted zone until its firmware is verified. The App core has no path to the Secure bus.

## Assumed attackers

| ID | Capability | Out of scope |
| --- | --- | --- |
| A1 | Supplies modified App firmware or old firmware that has bugs | |
| A2 | App code has been taken over and tries to access Secure resources | |
| A3 | A software bug in the Secure firmware makes it skip the check. Since 01/12 there is no hardware blocking layer, see L1 | Voltage or clock glitch at the physical level |
| | | Side-channel attack, reading the key by physical probing, JTAG (there is no debug port) |

## Security requirements and traceability

| ID | Requirement | Implementation in RTL | Checked by |
| --- | --- | --- | --- |
| SR-01 | The App core is held in reset until the Secure firmware releases it | `SYSCSR.v`: `app_run` resets to 0, `app_rst = sys_rst_q \| ~app_run \| lock_q` | `SoC_Top_tb` (App runs only after secure boot), `APB_Periph_tb` |
| SR-02 | (Removed 01/12) Hardware release gate | Removed together with Boot_Verifier, see L1 | |
| SR-03 | (Removed 01/12) Verification result computed by hardware | Removed together with Boot_Verifier, see L1 | |
| SR-04 | The HMAC key and the secure boot code cannot be modified, and App firmware that is modified (header included) is rejected | `Dual_Port_ROM.v` has no write path, a write to Boot ROM returns `SLVERR`, the App ROM window was removed so a write to `0x6000_0000` returns `DECERR`. The Secure firmware computes HMAC-SHA256 over the header and instructions and compares it with the tag in the package (since 01/12, P-25) | `SoC_Top_tb` (write to Boot ROM returns `SLVERR`, write and read of the old App ROM window return `DECERR`, read gives 0), `SoC_Fw_tb +TAMPER` (modified instruction), `SoC_Fw_tb +HEADER` (modified version), `sb_host_test` S2, S8, S14, S22, S23 |
| SR-05 | Bad firmware is locked permanently until power is cycled, App RAM and IMEM are cleared | `SYSCSR.v`: `lock_q` is cleared only by `por_rst`, the zeroization FSM clears App RAM and IMEM in the same pass | `APB_Periph_tb` (LOCK, RAM scan, kept through SW reset), `SoC_Top_tb +TAMPER`, `SoC_Fw_tb +TAMPER` |
| SR-06 | Prevent running old firmware (rollback) | The Secure firmware compares the version in the header (already past the tag check) with `FW_IMAGE_MIN_VERSION` (since 01/12, `fw/hal/fw_image.h`) | `sb_host_test` S20, `SoC_Fw_tb +ROLLBACK` (old package with a valid signature, version 0, locked, P-32) |
| SR-07 | (Removed 01/12) Lock KEY reads after use | Removed together with Boot_Verifier, see L3 | |
| SR-08 | (Removed 01/12) Firewall of the Secure DMA | Removed together with the Secure DMA | |
| SR-09 | The App core does not touch Secure resources | Separate App bus (RAM, UART1, GPIO1, TIMER1, Mailbox), not connected to the Secure AXI | `SoC_App_tb`, reading the App world section of `SoC_Top.v`, `SoC_Attack_tb` (taken-over App firmware writes and reads the IMEM address, the lock area in Boot ROM, SHA-256, App ROM, the Firewall window `0x2001_0000` and the SPI window `0x2002_0000` on the Secure side: 14 access fault traps in total, load instructions return no data, the Master does not access `0x2000_0000`–`0x2002_FFFF` after release, the Secure side does not change, P-32) |
| SR-10 | Addresses outside the regions are not wrapped onto memory (no alias) | `SoC_Top.v`: Boot ROM decodes 16 KB, RAM 8 KB, IMEM 4 KB, outside these regions `DECERR`. Flash is reachable only through SPI (M7). An instruction fetch outside IMEM returns 0 (invalid instruction) | `SoC_Top_tb` (`DECERR_R=7`, upper half of RAM does not wrap), `IMEM_tb` |
| SR-11 | Bus errors are recorded for the firmware | `SYSCSR.BUS_ERR` (W1C) and `BUS_ERR_ADDR` | `APB_Periph_tb`, `SoC_Top_tb` |

## Known limits

| # | Limit | Consequence |
| --- | --- | --- |
| L1 | Releasing the App core is decided only by the Secure firmware | Faulty firmware can release it without checking. The remaining blocking layers are Boot Guard `LOCK` and the WDT |
| L2 | No memory that survives power loss | The version threshold changes only when the Secure ROM is replaced |
| L3 | The HMAC key is in the Secure ROM and the Secure firmware can read it at any time | For demo only, the key cannot be locked against reads after use |
| L4 | Only a hash or HMAC is compared, no asymmetric signature | No certificate chain and no key revocation |
| L6 | (Closed at M2) `data_err` of both cores is connected. The App side has no register that records the error address like `BUS_ERR` | A faulty access by the App core causes a trap (`mcause` 5/7) |
| L7 | The core has machine mode (M) only, no PMP and no privilege levels | Protection relies on bus separation, not on privilege inside the core |
| L8 | No debug port (JTAG) | No debug vulnerability, but also no secure debug path |
| L9 | No glitch detector and no redundant comparison | No protection against software or physical glitches at the release step |
| L11 | Zeroization clears only App RAM | The Mailbox (both burst buffers) and the core registers are not cleared. The buffers keep their data until it is overwritten or the system is reset |
| L12 | Memory uses the falling edge of the clock (inferred as M4K/BRAM) | Suitable for FPGA, not suitable for ASIC (R8) |

## Two-region architecture from the Proposal slides: new requirements (in design)

Reason for the change: The firmware of the Main core must be checked by the Secure region before it is passed to the Normal region. For addresses and permissions, see `SoC_Memory_Map.md`.

| ID | Requirement | Planned implementation | Planned check |
| --- | --- | --- | --- |
| SR-12 | The bytes the Main core runs and the data it uses are the bytes that were checked (instructions at M1, data segment 02/12, P-25) | Check the copy in Secure RAM, then write that same copy to IMEM and App RAM (through the Firewall), without reading the flash again. Write only after the tag and version pass, the rest of IMEM and App RAM is written with 0 | `SoC_Fw_tb` (modify App ROM after the last read, IMEM does not change), `sb_host_test` S18, S21, S25 to S27, `SoC_App_tb` (App RAM at release holds the data segment then 0, `+TAMPERDATA`) |
| SR-13 | The Main core cannot write the instruction memory (done at M1) | IMEM has only an instruction fetch port toward Normal | `IMEM_tb`, reading `SoC_Top.v`, `SoC_Attack_tb` (Main core writes to its instruction address, IMEM does not change) |
| SR-14 | The Secure region can write the Normal region only while the Main core is still in reset (done at M1, M3) | IMEM and Firewall return `SLVERR` when the Main core is running or Boot Guard is clearing | `IMEM_tb`, `Firewall_tb`, `SoC_Top_tb` |
| SR-16 | Data through the mailbox is encrypted and authenticated with a key that only Secure knows | Ascon-AEAD128 in firmware on the Secure core (`fw/hal/ascon_aead.c`), mailbox protocol I-10 (`fw/hal/mbox_proto.c`, service `fw/secure_boot/mbox_service.c`, separate key `mbox_key.h`), done 01/12 | `ascon_host_test`: 12 KAT vectors from the Ascon team (SP 800-232), modified ciphertext, tag, AD, nonce and key are all rejected and the plaintext is cleared. `ascon_core_test` runs the same code on the RTL core (vector 1089, wrong tag is rejected). `mbox_host_test`: ENCRYPT, DECRYPT, fresh nonce each time, modified nonce, ciphertext or tag are rejected, wrong LEN and CMD. `SoC_App_tb`: App encrypts and decrypts through the mailbox, a modified ciphertext is rejected |
| SR-17 | The Ascon service of the Secure core withstands bad Mailbox traffic from the App | The header checks LEN before reading a burst, a burst with the wrong length is released and the frame is rejected, a burst without a header is released by the relay loop, each wait has a limit so the WDT is always kicked (I-10, N-55) | `mbox_host_test` A4, A5, A8, `sb_host_test` S13, `SoC_Attack_tb` step 6 (stray burst, LEN 4095, short burst, then a correct request is still served, Master does not trap, WDT does not reset, P-32) |
| SR-18 | A bad flash does not make the Secure core read or write outside the package region | The header is checked first, a wrong length stops after 8 words, only the exact package length is read, if SPI does not respond the wait has a limit (P-25, N-53) | `sb_host_test` S3, S23, S24, S27, `SoC_Fw_tb +BADLEN` (length over 4 KB: only 8 words are read, App is locked, P-32) |
| SR-19 | An external host can control the SoC only after proving it has the root key, and the session key never leaves the Secure core | Two-way HMAC-SHA256 handshake (Ts, Th), Ks only in Secure RAM, one AD and one nonce prefix per direction, a counter against replay of CMD frames, a new KX_START or a wrong KX_FINISH cancels the session, the boot epoch is in Ns so a recorded session cannot be replayed after a reset (`Mailbox_Ascon_Protocol.md` section 8) | `mbox_host_test` `t_kx`, `t_epoch` (111 checks), `SoC_Link_tb` (part C: reset then replay the session), `kx_host.py selftest` |

SR-15 (Secure Monitor) moves to future work. Older requirements that are affected: SR-05 also clears IMEM. SR-10 adds the 4 KB IMEM window on the instruction fetch path. L6 is closed when the Normal bus connects `data_err`.

| # | New limit | Consequence |
| --- | --- | --- |
| L14 | The flash is the App ROM behind the SPI model (`SPI_Flash_ROM`) placed in the FPGA top and the testbench. `SoC_Top` already has 4 SPI pins, but there is no real flash on the board yet (N-44) | Attacks on the flash content are checked by modifying the ROM in the testbench (`+TAMPER`, `+TAMPERDATA`, `+HEADER`, `+BADLEN`, modify after the last read). Not yet checked: attacks on real SPI wires, or a real flash that is swapped or read on the wire |
| L16 | No memory that survives power loss for the nonce counter. Since 05/12 the upper half of the counter is the boot epoch kept in Secure RAM across resets while power stays on | After a reset button, WDT reset or soft reset the nonce does not repeat. After a power loss, on FPGA the epoch goes back to 0 so the nonce may repeat with the same key. Accepted for demo only |
| L17 | No Secure Monitor | Physical faults at run time such as bit flips are not detected |
| L18 | Ns is a counter, the SoC has no random source. Since 05/12 the upper half of Ns is the boot epoch kept in Secure RAM across resets while power stays on. The root key `kx_psk` is a test key in the public repo | If Ns repeats, an attacker can replay a whole recorded session (old Th is accepted, old Ks, old CMD frames are accepted again, SEALED repeats the nonce). After a reset button, WDT reset or soft reset Ns does not repeat and the old Th is rejected (`SoC_Link_tb` part C). Still open after a power loss: on FPGA the epoch goes back to 0. Accepted for demo only, needs a random source or a counter that survives power loss |
