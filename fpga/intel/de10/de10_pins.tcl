# Pin assignments of DE10_Top, sourced by build.tcl with $board set to standard or nano.
# Standard: DE10-Standard User Manual, tables of clock, push-button, switch, LED and expansion header pins.
# Nano: DE10-Nano User Manual, same tables. Its LED table stops at LED[5]: LED[6] and LED[7] come from a
# third-party copy of Terasic's DE10_NANO_SoC_GHRD.qsf (github.com/Roboy/roboy_de10_nano_soc).
# shortcut: not yet tried on a board, check LED[6] and LED[7] of the Nano first.
if {$board eq "standard"} {
    set clk_pin PIN_AF14
    set key_pin PIN_AJ4
    set sw_pins  {PIN_AB30 PIN_Y27 PIN_AB28 PIN_AC30}
    set sw_io    "2.5 V"                                ;# bank set by jumper JP3, 2.5 V is the default
    set led_pins {PIN_AA24 PIN_AB23 PIN_AC23 PIN_AD24 PIN_AG25 PIN_AF25 PIN_AE24 PIN_AF24}
    set tx_pin PIN_W15
    set rx_pin PIN_AK2
} else {
    set clk_pin PIN_V11
    set key_pin PIN_AH17
    set sw_pins  {PIN_Y24 PIN_W24 PIN_W21 PIN_W20}
    set sw_io    "3.3-V LVTTL"
    set led_pins {PIN_W15 PIN_AA24 PIN_V16 PIN_V15 PIN_AF26 PIN_AE26 PIN_Y16 PIN_AA23}
    set tx_pin PIN_V12
    set rx_pin PIN_E8
}

proc pin {port loc {io "3.3-V LVTTL"}} {
    set_location_assignment $loc -to $port
    set_instance_assignment -name IO_STANDARD $io -to $port
}
pin CLOCK_50 $clk_pin
pin KEY0     $key_pin
pin UART_TXD $tx_pin
pin UART_RXD $rx_pin
set_instance_assignment -name WEAK_PULL_UP_RESISTOR ON -to UART_RXD   ;# idle high with no adapter
for {set i 0} {$i < 4} {incr i} { pin SW\[$i\]  [lindex $sw_pins $i] $sw_io }
for {set i 0} {$i < 8} {incr i} { pin LED\[$i\] [lindex $led_pins $i] }
set_global_assignment -name RESERVE_ALL_UNUSED_PINS "AS INPUT TRI-STATED"
