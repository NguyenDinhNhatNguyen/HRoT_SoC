# Mailbox protocol for Ascon-AEAD128 (P-36)

> Owner: Phát. Frozen 01/12/2026 (interface I-10). For the Mailbox registers see `SoC_Memory_Map.md`, for the algorithm see `fw/hal/ascon_aead.h`. Code (01/12): frame and App-side call `fw/hal/mbox_proto.h` (`mbp_call`), Secure-side service `fw/secure_boot/mbox_service.c`, key and nonce prefix `fw/secure_boot/mbox_key.h`. Tests: `fw/hal/test/mbox_host_test.c`, the demo App runs ENCRYPT, DECRYPT, one modified ciphertext, a 256-byte frame and the data flow of section 7 in `SoC_App_tb`.

The App core asks the Secure core to encrypt or decrypt data. The Ascon key stays only on the Secure side. The App core sees only the ciphertext, nonce and tag.

## 1. Frame

Each message is 1 header word followed by the data part. Data is packed by byte, little-endian within each word (byte 0 at bit 7:0), the last word is padded with 0. The number of data words is `ceil(LEN / 4)`.

| Header | Bit 31:24 | Bit 23:16 | Bit 15:12 | Bit 11:0 |
| --- | --- | --- | --- | --- |
| Request (App → Secure) | `0xC0 \| CMD` | SEQ: set by App, Secure sends it back unchanged | 0 | LEN: number of data bytes that follow |
| Reply (Secure → App) | `0xD0 \| CMD` | SEQ of the request | STATUS | LEN: number of data bytes that follow |

The high bytes `0xC_` and `0xD_` separate these words from the words of the demo (`APP1` = `0x4150_5031`, `ST` = `0x5354_xxxx`). Any word that is not a header of this protocol is handled by the Secure core as before (printed to UART0).

## 2. Commands

| CMD | Name | Request data | Reply data |
| --- | --- | --- | --- |
| 1 | ENCRYPT | plaintext, 1 to 256 bytes | nonce (16) \|\| ciphertext (same length as plaintext) \|\| tag (16), LEN = plaintext + 32 |
| 2 | DECRYPT | nonce (16) \|\| ciphertext \|\| tag (16), LEN = ciphertext + 32, ciphertext 1 to 256 bytes | plaintext, LEN = ciphertext. On error LEN = 0 |
| 3 | KX_START | Nh (16, random number of the Host) | Ns (16) \|\| Ts (32), LEN = 48 (section 8) |
| 4 | KX_FINISH | Th (32), LEN = 32 | empty, LEN = 0 |
| 5 | SESS_ENC | like ENCRYPT, but uses the session key Ks and AD `"HRoT-SS1"` | like ENCRYPT |
| 6 | SESS_DEC | like DECRYPT, but uses the session key Ks and AD `"HRoT-SH1"` | like DECRYPT |

| STATUS | Meaning |
| --- | --- |
| 0 | OK |
| 1 | Wrong tag: the ciphertext, nonce or tag was modified. No plaintext is returned |
| 2 | Wrong LEN (0, more than 256 data bytes, or DECRYPT shorter than 33 bytes), or a data burst whose length does not match what LEN requires |
| 3 | Unknown CMD |
| 4 | Timeout while receiving a partial frame: the Secure core drops that frame |
| 5 | NOKEY: SESS_ENC or SESS_DEC when there is no session (no valid KX_FINISH yet, or the session was cancelled) |
| 6 | HW: the SHA-256 unit reported an error while computing the HMAC |
| 7 | REPLAY: SESS_DEC received a Host frame with an old nonce counter (smaller than the value already accepted), or a wrong Host nonce prefix |
| 8 | LIMIT: the lower half of the nonce counter is used up. ENCRYPT and KX_START are rejected until the next boot, SESS_ENC cancels the session at once (Host does a new key exchange) |

## 3. Cryptography

- Algorithm: Ascon-AEAD128 per NIST SP 800-232, 128-bit key, nonce and tag (`fw/hal/ascon_aead.c`, P-36).
- Key: 16 bytes dedicated to the mailbox, separate from the HMAC key of the firmware package (`fw_key.h`). Placed in `fw/secure_boot/mbox_key.h` as a test key because the repo is public, together with the 8-byte nonce prefix.
- Nonce: created by the Secure core, the App core cannot choose it. 8 fixed bytes of the session || 64-bit counter (little-endian): the lower half increases after each ENCRYPT and goes back to 0 at each boot, the upper half is the boot epoch (since 05/12). The epoch is in the `.noinit` area at the start of Secure RAM (`fw/linker.ld`), is not cleared by a reset while power stays on (reset button, WDT, soft reset), and increases by 1 at each boot, so the nonce does not repeat across those resets. After a power loss, the epoch takes the RAM value at power-up (random on chip, 0 on FPGA), so on FPGA the nonce can still repeat after power is removed. This is limit L16 of `Security_Model.md`, accepted for the demo only. The lower half stops at `0xFFFFFFFE` and does not overflow into the upper half, because the upper half is the epoch of the next boot: when the counter is used up, ENCRYPT returns STATUS 8 until the next boot (since 09/12). Ns of KX_START follows the same rule.
- AD: a fixed 8-byte string `"HRoT-MB1"` for domain separation. CMD and SEQ are not put in AD, so an encrypted block can still be decrypted later.

## 4. Transfer

- The header goes through the one-word OUT and IN pair of the Mailbox, waiting for the `OUT_FULL` flag (`fw/hal/mailbox.h`). This way the Secure core can still tell the protocol header from the log words of the demo.
- Data goes in bursts (N-47, N-55, since 02/12): `ceil(LEN / 4)` words are cut into bursts of 32 words in order, the last burst is shorter. For example ENCRYPT of 256 bytes is 64 words, sent in 2 bursts of 32 + 32. A reply of 288 bytes is 72 words, sent in 3 bursts of 32 + 32 + 8. The sender waits for `BOUT_FULL` to return to 0 before each burst, the receiver reads `BLEN`, `RXBUF` and then writes `BACK`.
- The receiver knows the length of each burst in advance from LEN. A burst with a different length is released and the frame is rejected: the Secure core returns STATUS 2, `mbp_call` on the App side returns `MBP_ST_IO`.
- The Secure core receives by the Mailbox interrupt (PLIC-lite source 3, `IRQ_EN` enables both the word bit and the burst bit), so it still sleeps between bursts (P-38). If no burst arrives within `MBOX_POLL_LIMIT` waits, it returns STATUS 4.
- One request must finish before the next is sent: the Secure core handles only one frame at a time.
- A header with LEN larger than 288 bytes makes the Secure core return STATUS 2 at once, without reading any burst. `mbp_call` on the App side blocks it first: LEN larger than 288 returns STATUS 2 without sending anything. A burst that arrives when no header is waiting (its header was rejected, or the burst arrives late) is released and dropped by the relay loop of the Secure core, without reading. The App always writes the header before the bursts, so the bursts of a new frame always come with `IN_FULL` = 1.

## 5. Example

ENCRYPT of 5 bytes `"hello"`, SEQ = 7:

| Direction | Word | Value |
| --- | --- | --- |
| App → Secure | header | `0xC1_07_0_005` = `0xC1070005` |
| App → Secure | data, 1 burst of 2 words | `0x6C6C6568` (`h e l l`), `0x0000006F` (`o`) |
| Secure → App | header | `0xD1_07_0_025` = `0xD1070025` (LEN = 5 + 32 = 37) |
| Secure → App | data, 1 burst of 10 words | 10 words holding 37 bytes packed back to back: nonce at bytes 0-15, ciphertext at bytes 16-20, tag at bytes 21-36, the last 3 bytes of the 10th word are 0 |

The nonce, ciphertext and tag parts are joined byte by byte, not aligned to words.

## 6. Performance measured on RTL

Measured in `SoC_App_tb` (iverilog, 02/12, clock 50 MHz, Master has a clock gate), from the moment the App writes the request header to the moment the App finishes reading the reply (reads the reply header and releases the last burst). It includes the transfer through the Mailbox, the Secure core waking up and Ascon in software.

| Frame | Bursts out, back | Cycles | Time at 50 MHz |
| --- | --- | --- | --- |
| ENCRYPT 8 bytes (switch record) | 1, 1 | 9,516 | 190 µs |
| DECRYPT 40 bytes | 1, 1 | 11,072 | 221 µs |
| DECRYPT 56 bytes | 1, 1 | 14,140 | 283 µs |
| DECRYPT 56 bytes, modified ciphertext (STATUS 1) | 1, 0 | 13,462 | 269 µs |
| ENCRYPT 256 bytes | 2, 3 | 64,794 | 1.30 ms, about 200 KB/s |
| DECRYPT 288 bytes | 3, 2 | 62,366 | 1.25 ms |

The first frame (ENCRYPT 24 bytes) took 56,506 cycles because the Secure core was still printing the "App released" log to UART0, so it is not included in the table.

## 7. Data flow of the demo (Doc section 0.C, steps 6-8)

The App firmware (`fw/app/main.c`) reads the switches at the GPIO1 input, builds an 8-byte record (`'S'`, `'W'`, switch, 0, 32-bit sequence number), asks the Secure core to ENCRYPT it, then DECRYPTs it again to self-check. If correct, it sends two lines to UART1: `SW <switch hex>` and `Sealed <nonce || ciphertext || tag, 80 hex digits>`, if wrong it sends `Seal err`. `SoC_App_tb` sets the switch to `A5` and checks: the line `SW a5` is present, the nonce is the prefix `HRoTNC01` with counter 2, and the ciphertext differs from the record.

## 8. Host - Main - Secure key exchange (M9, 04/12/2026)

The teacher wants to see two key exchange flows: the Host with the Main core through UART1, and the Main core with the Secure core through the Mailbox. Both share one root key, in the style of a handshake with two-way proof. The Main core never holds a key. It only forwards packets between UART1 and the Mailbox, Secure holds all keys.

Code: Secure `fw/secure_boot/mbox_service.c` and `kx_key.h`, App `fw/app/host_link.c`, Host `fw/tools/kx_host.py` (has `selftest` and the command `run PORT`, not yet tried on a real board). Tests: `fw/hal/test/mbox_host_test.c` (T `t_kx`), `SoC_Link_tb` in `make test`.

### 8.1 Handshake

The root key `kx_psk` is 32 bytes, a test value in `kx_key.h` (public repo), the Host has the same value. Labels are 12 bytes long: `"HRoT-KX1 key"`, `"HRoT-KX1 soc"`, `"HRoT-KX1 hst"`.

| Step | Host | Main | Secure |
| --- | --- | --- | --- |
| 1 | Picks Nh (16 random bytes), sends HELLO | Forwards Nh with KX_START | Stores Nh, creates Ns = `"HRoTKX01"` \|\| 32-bit counter \|\| 32-bit boot epoch (little-endian) |
| 2 | | | Ts = HMAC(psk, label soc \|\| Nh \|\| Ns) |
| 3 | Receives SERVER (Ns \|\| Ts), checks Ts | Sends SERVER to Host | Returns Ns \|\| Ts. State PENDING |
| 4 | Ks = HMAC(psk, label key \|\| Nh \|\| Ns) cut to 16 bytes, Th = HMAC(psk, label hst \|\| Nh \|\| Ns), sends FINISH | Forwards Th with KX_FINISH | Recomputes Th and compares. If correct, computes Ks, clears Nh and Ns, state ACTIVE |
| 5 | Receives READY | Sends READY (or ERR) | STATUS 0 (if wrong, STATUS 1 and clears everything) |

Ks never leaves Secure. A new KX_START always cancels the old session. A wrong KX_FINISH, a wrong length, or no KX_START before it means the session is not enabled (STATUS 1, 2, or 5).

### 8.2 Data in a session

Ascon-AEAD128 with key Ks. Each direction has its own AD and nonce prefix, the nonce counter starts at 0 for each Ks:

| Direction | AD | Nonce (16 bytes) |
| --- | --- | --- |
| SoC to Host (SESS_ENC) | `"HRoT-SS1"` | `"HRoTSN01"` \|\| 64-bit counter |
| Host to SoC (SESS_DEC) | `"HRoT-SH1"` | `"HRoTHN01"` \|\| 64-bit counter |

SESS_DEC accepts only a nonce with the Host prefix, upper half of the counter equal to 0, a counter not smaller than the next expected value and different from `0xFFFFFFFF` (so the expected value does not wrap to 0). A replayed packet or one with a wrong prefix is rejected with STATUS 7. The SoC side also keeps the upper half at 0: the SESS_ENC counter stops at `0xFFFFFFFE`, the next time it returns STATUS 8 and cancels the session, the Host does a new key exchange. A packet sent by the SoC itself and reflected back cannot be opened because the AD is wrong, it is rejected with STATUS 1. The old mailbox key (`mbox_key.h`) and the session key are completely separate.

### 8.3 UART1 frame between Host and Main

Binary frame `0xA5, TYPE, LEN, payload` (LEN is 1 byte, at most 48). The App prints `Link ready` and only then listens for frames. A frame that stops midway for more than `HL_IDLE_TICKS` (10,000,000 TIMER1 ticks) is dropped.

| TYPE | Name | Direction | Payload |
| --- | --- | --- | --- |
| `0x01` | HELLO | Host to SoC | Nh (16) |
| `0x81` | SERVER | SoC to Host | Ns \|\| Ts (48) |
| `0x02` | FINISH | Host to SoC | Th (32) |
| `0x82` | READY | SoC to Host | empty |
| `0x03` | CMD | Host to SoC | nonce \|\| ciphertext \|\| tag (33): the 1-byte plaintext is the LED value |
| `0x83` | SEALED | SoC to Host | nonce \|\| ciphertext \|\| tag (34): sealed record { LED, switch } |
| `0x8F` | ERR | SoC to Host | 1 byte STATUS (section 2). App-side errors: 2 is length, 3 is unknown TYPE |

A correct CMD makes GPIO1 show the LED value and then returns SEALED. The App checks the UART STATUS before reading RXDATA (the simulation gives data byte X when the FIFO is empty).

### 8.4 Limits

- Ns is a counter, not a random number (the SoC has no random source). If Ns repeats, an attacker can replay a whole recorded session: send the old HELLO and FINISH again, the SoC accepts the old Th, gets the old Ks again, old CMD packets are accepted again and SEALED reuses the old nonce. Since 05/12 the upper half of Ns is the boot epoch kept in Secure RAM, so after a reset button, WDT reset or soft reset Ns is completely different and the old Th is rejected (STATUS 1), `SoC_Link_tb` part C checks exactly this case. Only a power loss is still open: on FPGA the epoch goes back to 0 so a session recorded from the previous power-up can still be replayed. On chip, RAM has a random value at power-up so the epoch is hard to predict, but this is not guaranteed. Recorded as L18 of `Security_Model.md`.
- The root key is a test key in the public repo. A real product must load its own key.
- Not yet tried with a real Host over a serial port: `SoC_Link_tb` plays the Host using vectors from `kx_host.py`.
