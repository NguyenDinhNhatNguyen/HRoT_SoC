# Quartus II 13.0sp1 build for the Cyclone V DE10 boards, run from fpga/intel/de10:
#   quartus_sh -t build.tcl <standard|nano> [boot_hex] [ram_hex] [app_hex]
# Pins from de10_pins.tcl. Quartus 13.0sp1 holds only advance data for these two chips and writes no
# .sof, a newer Quartus is needed to program a board. Output goes to build/<board>/, which is not committed.
load_package flow

set here     [file normalize [file dirname [info script]]]
set root     [file normalize "$here/../../.."]
set board    [lindex $argv 0]
# Part numbers as printed in the Terasic user manuals, check against the chip on the board
array set parts {standard 5CSXFC6D6F31C6 nano 5CSEBA6U23I7}
if {![info exists parts($board)]} { puts "ERROR: board must be standard or nano"; exit 1 }
set boot_hex [expr {[llength $argv] > 1 ? [lindex $argv 1] : "$root/fw/build/firmware_imem.hex"}]
set ram_hex  [expr {[llength $argv] > 2 ? [lindex $argv 2] : "$root/fw/build/firmware_dmem.hex"}]
set app_hex  [expr {[llength $argv] > 3 ? [lindex $argv 3] : "$root/fw/build/app_firmware.hex"}]

file mkdir "$here/build/$board"
cd "$here/build/$board"
project_new hrot_de10 -overwrite

set_global_assignment -name FAMILY "Cyclone V"
set_global_assignment -name DEVICE $parts($board)
# Board wrapper of the DE10 boards
set_global_assignment -name TOP_LEVEL_ENTITY DE10_Top
set_global_assignment -name VERILOG_INPUT_VERSION VERILOG_2001
set_global_assignment -name PROJECT_OUTPUT_DIRECTORY output_files

foreach f [concat [glob $root/rtl/{core,bus,periph,mem,crypto}/*.v] \
                  [list $root/rtl/top/RISCV_Core.v $root/rtl/top/SoC_Top.v $here/DE10_Top.v]] {
    # Data_Memory comes from this folder, see the note in that file
    if {[file tail $f] eq "Data_Memory.v"} { set f $here/Data_Memory.v }
    set_global_assignment -name VERILOG_FILE $f
}
set_global_assignment -name SDC_FILE $here/constraints.sdc
source $here/de10_pins.tcl

foreach {name val} [list BOOT_HEX $boot_hex RAM_HEX $ram_hex APP_HEX $app_hex] {
    if {$val ne ""} { set_parameter -name $name $val }
}

execute_flow -compile
# Power estimate with the default toggle rates (not a measurement), written to output_files/hrot_de10.pow.rpt
execute_module -tool pow
project_close
