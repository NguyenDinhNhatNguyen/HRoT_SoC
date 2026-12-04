# sim/run_fw.do -- whole-SoC testbenches of Phat's firmware and core (dv/tb/SoC_*_tb.sv). Run from sim/:
#   vsim -c -do "set TB SoC_Fw_tb; do run_fw.do"                         Secure Boot firmware (P-13), good image
#   vsim -c -do "set TB SoC_Fw_tb; set PLUSARGS +TAMPER; do run_fw.do"   Secure Boot firmware, tampered image
#   vsim -c -do "set TB SoC_Fw_tb; set PLUSARGS +HEADER; do run_fw.do"   header version changed, tag left as built (P-25)
#   vsim -c -do "set TB SoC_Fw_tb; set PLUSARGS +ROLLBACK; do run_fw.do" old image, correctly signed, version 0 (P-32)
#   vsim -c -do "set TB SoC_Fw_tb; set PLUSARGS +BADLEN; do run_fw.do"   header lengths past the 4 KB flash (P-32)
#   vsim -c -do "set TB SoC_Fw_tb; set PLUSARGS +FAULT; do run_fw.do"    access fault on the last App ROM load (P-24)
#   vsim -c -do "set TB SoC_Attack_tb; do run_fw.do"                     compromised App attacks the Secure world (P-32)
#   vsim -c -do "set TB SoC_Irq_tb; do run_fw.do"                        interrupts on both cores (P-14)
#   vsim -c -do "set TB SoC_App_tb; do run_fw.do"                        firmware of both cores (P-16), add
#                                                                        "set PLUSARGS +TAMPER" for a tampered App ROM,
#                                                                        +TAMPERDATA for a tampered data section (P-25)
#   vsim -c -do "set TB SoC_Link_tb; do run_fw.do"                      Host link on UART1 and key exchange with the Secure core (M9)
#   vsim -c -do "set TB ASIC_Top_tb; do run_fw.do"                       ASIC wrapper: reset synchronizer, then both firmwares
#   vsim -c -do "set TB ASIC_Top_tb; set DEFS +define+SRAM_MACRO; do run_fw.do"   same, RAMs on the SRAM macro model (P-21)
#   vsim -c -do "set TB ASIC_Top_tb; set DEFS +define+SRAM_MACRO+ROM_LOGIC; do run_fw.do"   and the ROMs as logic (P-21).
#                                                        ROM_LOGIC needs the real firmware: SoC_Fw_tb and SoC_App_tb poke the ROMs, use ASIC_Top_tb
# SoC_Fw_tb and SoC_App_tb need the firmware first: make fw (fw/build/firmware_imem.hex, firmware_dmem.hex,
# app_firmware.hex). SoC_App_tb takes the App image signed by the build.
# app.hex comes from dv/sw/mkhex.py, fw_app.hex is that App signed by fw/tools/rom_image.py pack-hex (P-25),
# SoC_Irq_tb's own programs from dv/tests/asm/soc_irq_*.hex.
if {![info exists TB]} {set TB SoC_Fw_tb}
if {![info exists PLUSARGS]} {set PLUSARGS {}}
if {![info exists DEFS]} {set DEFS {}}           ;# e.g. set DEFS +define+SRAM_MACRO: RAMs on the SRAM macro wrappers (P-21)
if {![file exists app.hex]} {exec python ../dv/sw/mkhex.py .}
exec python ../fw/tools/rom_image.py pack-hex app.hex fw_app.hex
exec python ../fw/tools/rom_image.py pack-hex app.hex fw_app_v0.hex 0              ;# +ROLLBACK of SoC_Fw_tb (P-32)
exec python ../fw/tools/rom_image.py pack-hex ../dv/tests/asm/soc_attack_app.hex fw_attack.hex   ;# SoC_Attack_tb (P-32)

if {[file exists work]} {vdel -all -lib work}
vlib work

vlog -sv ../rtl/core/*.v
vlog -sv {*}$DEFS ../rtl/bus/*.v ../rtl/periph/*.v ../rtl/mem/*.v ../rtl/crypto/*.v
vlog -sv ../dv/models/sram_macro_model.v         ;# home model of the SRAM macro, used only with SRAM_MACRO
if {[string match *ROM_LOGIC* $DEFS]} {          ;# ROM as logic from the firmware hex (P-21): generate and compile the images
    file mkdir ../build/rom
    exec python ../fw/tools/gen_rom_v.py ../fw/build/firmware_imem.hex ../fw/build/app_firmware.hex ../build/rom/rom_images.v
    vlog -sv ../build/rom/rom_images.v
}
vlog -sv {*}$DEFS ../rtl/top/RISCV_Core.v ../rtl/top/SoC_Top.v ../asic/ASIC_Top.v
vlog -sv ../dv/tb/RISCV_Core_sva.sv              ;# assertions on both cores (P-19)
vlog -sv {*}$DEFS +incdir+../dv/tb ../dv/tb/$TB.sv     ;# +incdir: SoC_Link_tb includes kx_vectors.svh

vsim -voptargs="+acc" work.$TB work.RISCV_Core_sva_bind {*}$PLUSARGS
if {[batch_mode]} {log -r /*} else {add wave -position insertpoint sim:/$TB/dut/*}
run -all
if {[batch_mode]} {quit -f}
