# sim/run_firewall.do -- Firewall between the Secure bus and the App RAM (dv/tb/soc/Firewall_tb.sv). Run from sim/:
#   vsim -c -do run_firewall.do
if {[file exists work]} {vdel -all -lib work}
vlib work

vlog -sv ../rtl/bus/Firewall.v
vlog -sv ../dv/tb/soc/Firewall_tb.sv

vsim -voptargs="+acc" work.Firewall_tb
run -all
if {[batch_mode]} {quit -f}
