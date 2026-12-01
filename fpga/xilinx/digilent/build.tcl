# Vivado non-project build for the Digilent boards, run from fpga/xilinx/digilent:
#   vivado -mode batch -source build.tcl -tclargs <basys3|arty_s7_50|zedboard> [boot_hex] [ram_hex] [app_hex]
# Output goes to build/<board>/ (reports and S7_Top.bit), which is not committed.
set here  [file normalize [file dirname [info script]]]
set root  [file normalize "$here/../../.."]
set board [lindex $argv 0]
array set parts {basys3 xc7a35tcpg236-1 arty_s7_50 xc7s50csga324-1 zedboard xc7z020clg484-1}
if {![info exists parts($board)]} { puts "ERROR: board must be basys3, arty_s7_50 or zedboard"; exit 1 }
set boot_hex [expr {[llength $argv] > 1 ? [lindex $argv 1] : "$root/fw/build/firmware_imem.hex"}]
set ram_hex  [expr {[llength $argv] > 2 ? [lindex $argv 2] : "$root/fw/build/firmware_dmem.hex"}]
set app_hex  [expr {[llength $argv] > 3 ? [lindex $argv 3] : "$root/fw/build/app_firmware.hex"}]

file mkdir "$here/build/$board"
cd "$here/build/$board"

read_verilog [concat [glob $root/rtl/{core,bus,periph,mem,crypto}/*.v] \
                     [list $root/rtl/top/RISCV_Core.v $root/rtl/top/SoC_Top.v \
                           $root/fpga/intel/de10/DE10_Top.v $here/S7_Top.v]]
read_xdc $here/$board.xdc

synth_design -top S7_Top -part $parts($board) \
    -generic BOOT_HEX=\"$boot_hex\" -generic RAM_HEX=\"$ram_hex\" -generic APP_HEX=\"$app_hex\"
opt_design
place_design
route_design

report_utilization    -file utilization.rpt
report_timing_summary -file timing_summary.rpt
# Power estimate with the default switching activity (not a measurement)
report_power          -file power.rpt
write_bitstream -force S7_Top.bit
