# vp/

SystemC 2.3.3 or 2.3.4 / TLM-2.0 (loosely-timed) Virtual Platform of the Secure world. A dummy CPU runs the real Secure Boot firmware and its HAL (`fw/hal`, `fw/secure_boot`, built with `-DHAL_HOST_MODEL`). Each HAL register read/write is one TLM transaction on the bus.

| File | Content |
| --- | --- |
| `src/main.cpp` | `sc_main`, connects the bus and the blocks, the `hal_host_*` hooks of the HAL. Loads the signed App package (`fw/hal/fw_image.h`) into the flash image, `--tamper` flips one bit of the package |
| `src/VP_Bus.h` | Bus with 1 initiator and N targets, address decoding the same as `SoC_Top`, unknown address → error (DECERR) |
| `src/VP_Peripherals.h` | Memories (read-only 16 KB Boot ROM, 4 KB IMEM at `0x2000_0000` and 4 KB App RAM at `0x2001_0000` (Firewall), both written by the Secure firmware before release, SPI at `0x2002_0000` with a 4 KB flash image behind it, no App ROM window any more), SYSCSR (APP_CTRL, CHIP_ID, VERSION, Boot Guard, BOOT_STATUS), UART0 (prints to the console and keeps a log), WDT (counts, does not reset) |
| `src/SHA256_VP_Wrapper.h` | SHA-256 register model, 66 cycles per block like the RTL |
| `src/CPU_Dummy_Initiator.h` | Dummy CPU: only calls `secure_boot_run()` of the real firmware over the TLM bus. The C++ scenario with the golden hash was removed on 02/12 because the firmware and RTL no longer have a golden hash |

Run: `make vp` (calls `sim/run_vp.sh`). It has 2 scenarios: a correct image and an image with 1 bit changed (`--tamper`), both running the real Secure Boot firmware (`fw/secure_boot/secure_boot.c`). `run_vp.sh` signs the App firmware with `fw/tools/rom_image.py pack-hex` (P-25). The firmware reads the header over SPI, checks the HMAC-SHA256 tag and the version, copies the instructions into IMEM, then releases the App. Both must print `VP RESULT: PASS`. `run_vp.sh` also links `mbox_proto.c`, `ascon_aead.c` and `mbox_service.c` because `secure_boot.c` calls the mailbox service (P-36), but the VP does not run that part.

Not modelled: GPIO, PLIC-lite, Mailbox, the bus and peripherals of the App world, interrupts, WDT reset.

Block diagram of the VP: `docs/diagrams/png/20_vp_architecture.png` (page 20 of `docs/diagrams/HRoT_SoC_Diagrams.drawio`). The labels inside the diagram are in Vietnamese.
