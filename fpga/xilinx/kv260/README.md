# Kria KV260

The SoC on the Kria KV260 kit (K26 SOM, chip `xck26-sfvc784-2LV-c`). The PL part of the K26 has no oscillator of its own, so the clock and reset come from the PS through the block design. The `rtl/` core is unchanged, and `KV260_Top.v` calls `SoC_Top` directly, so this folder is self-contained and does not depend on `artix7/`.

| File | Purpose |
| --- | --- |
| `kv260_bd.tcl` | Block design with only the Zynq UltraScale+ PS, `pl_clk0` 50 MHz from the IOPLL, `pl_resetn0` |
| `KV260_Top.v` | Top: connects `pl_clk0` and `pl_resetn0` to `SoC_Top`, switches and boot strap tied to 0 |
| `kv260.xdc` | PMOD pins, false path |
| `build_kv260.tcl` | Synthesis, place, route, reports, `kv260.bit` |
| `firmware/` | `.dtsi` overlay, `shell.json`, `template.bif`, `install_on_board.sh` to load onto the board |

## Pins (PMOD, 3.3 V)

KV260 has only one free PL header, the PMOD (8 pins, nets `HDA11` to `HDA18`). The pins come from AMD's own XDC (`Xilinx/kria-vitis-platforms`, `kv260/platforms/kv260_bist/xdc/pin.xdc`).

| Port | Net | FPGA pin | Pmod pin | J2 |
| --- | --- | --- | --- | --- |
| `uart_tx` | HDA11 | H12 | 1 | J2.1 |
| `uart_rx` | HDA12 | E10 | 2 | J2.3 |
| `led_app` | HDA13 | D10 | 3 | J2.5 |
| `led[0]` | HDA14 | C11 | 4 | J2.7 |
| `led[1]` | HDA15 | B10 | 7 | J2.2 |
| `led[2]` | HDA16 | E12 | 8 | J2.4 |
| `led[3]` | HDA17 | D11 | 9 | J2.6 |
| `led[4]` | HDA18 | B11 | 10 | J2.8 |

There are only 5 LEDs because the PMOD has only 8 pins. The boot result code (8 bits) is still printed in full on the UART. The J2 column was cross-checked against the official AMD schematic (XTP682, carrier card rev 1.0 `038-05058-01` and rev 2.0 `038-05058-03`, page 17 "SD Card, PMOD", the two revs are the same): J2 is `HDR_2X6_F_RA`, J2.1 = HDA11, J2.2 = HDA15, J2.3 = HDA12, J2.4 = HDA16_CC, J2.5 = HDA13, J2.6 = HDA17, J2.7 = HDA14, J2.8 = HDA18, J2.9 and J2.10 are GND, J2.11 and J2.12 are `PMOD_3V3`. UG1089 v1.4 confirms that J2 is a Digilent Pmod 2x6 header, 3.3 V, 100 mA. The FPGA pin column (HDA to H12 and the other pins) comes from the AMD XDC (`Xilinx/Kria-PYNQ`, `kv260/base/vivado/constraints/base.xdc`), because the carrier card schematic stops at the SOM connector. Not tried on a real board: use `pintest/` to check. The UART needs a 3.3 V USB-UART module, cross TX and RX according to the module.

## Build and load

```text
make kv260        # in WSL, produces fpga/xilinx/kv260/build/kv260.bit and the reports
```

The conversion can be done directly on the PC with `firmware/make_on_pc.ps1` (it uses `bootgen` and `dtc` from Vitis, tried out to produce `.bit.bin` and `.dtbo`), and then the board needs no network. Or do it on the board: load in the AMD way for custom PL firmware (Linux Kria): copy `kv260.bit` into `firmware/`, then run `install_on_board.sh` on the board (needs `sudo apt install bootgen-xlnx device-tree-compiler`). The script converts `.bit` to `.bit.bin` with `bootgen`, converts `.dtsi` to `.dtbo` with `dtc`, copies them to `/lib/firmware/xilinx/kv260-hrot/` and calls `xmutil unloadapp`, `xmutil loadapp`. The PL0 clock is set by the overlay (`assigned-clock-rates`), not by the bitstream. To load another bitstream (for example pinwalk), run `make_on_pc.ps1 -name kv260-pinwalk -Bit ..\pintest\build\pinwalk.bit`, then run `./install_on_board.sh kv260-pinwalk` on the board.

## Not verified on the board

- The overlay and scripts follow the AMD template but have not been run on a real board.
- The overlay labels (`fpga_full`, `amba`, `zynqmp_clk`, `zynqmp_reset`), clock ID 71 (PL0) and resets 116 to 119 were cross-checked against the linux-xlnx source, not tried on a board.
- The UART baud is exactly 115200 only if PL0 is really 50 MHz (the build is for 50.000 MHz).
- The PMOD pins have not been measured on a real board. Use `pintest/` (blinks each pin) to check when the kit is available.
