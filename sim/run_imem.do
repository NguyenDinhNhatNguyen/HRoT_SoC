# sim/run_imem.do -- shared instruction memory of the two-world design (dv/tb/mem/IMEM_tb.sv). Run from sim/:
#   vsim -c -do run_imem.do
#   vsim -c -do "set DEFS +define+SRAM_MACRO; do run_imem.do"   on the SRAM macro model (N-46)
if {![info exists DEFS]} {set DEFS {}}
if {[file exists work]} {vdel -all -lib work}
vlib work

vlog -sv ../dv/models/sram_macro_model.v
vlog -sv {*}$DEFS ../rtl/mem/IMEM.v
vlog -sv {*}$DEFS ../dv/tb/mem/IMEM_tb.sv

vsim -voptargs="+acc" work.IMEM_tb
run -all
if {[batch_mode]} {quit -f}
