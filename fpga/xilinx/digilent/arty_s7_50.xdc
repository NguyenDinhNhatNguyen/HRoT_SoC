# Digilent Arty S7-50 Rev. E (xc7s50csga324-1), pins from Arty-S7-50-Master.xdc (github.com/Digilent/digilent-xdc)
set_property -dict {PACKAGE_PIN R2  IOSTANDARD SSTL135}  [get_ports clk]        ;# CLK100MHZ, 1.35 V bank
create_clock -period 10.000 -name clk100 [get_ports clk]
set_property -dict {PACKAGE_PIN G15 IOSTANDARD LVCMOS33} [get_ports btn_rst]    ;# btn[0]
set_property -dict {PACKAGE_PIN H14 IOSTANDARD LVCMOS33} [get_ports {sw[0]}]
set_property -dict {PACKAGE_PIN H18 IOSTANDARD LVCMOS33} [get_ports {sw[1]}]
set_property -dict {PACKAGE_PIN G18 IOSTANDARD LVCMOS33} [get_ports {sw[2]}]
set_property -dict {PACKAGE_PIN M5  IOSTANDARD SSTL135}  [get_ports {sw[3]}]
# led[3:0] = the four single-colour LEDs, led[7:4] = LED0 red, green, blue and LED1 green of the RGB LEDs
set_property -dict {PACKAGE_PIN E18 IOSTANDARD LVCMOS33} [get_ports {led[0]}]
set_property -dict {PACKAGE_PIN F13 IOSTANDARD LVCMOS33} [get_ports {led[1]}]
set_property -dict {PACKAGE_PIN E13 IOSTANDARD LVCMOS33} [get_ports {led[2]}]
set_property -dict {PACKAGE_PIN H15 IOSTANDARD LVCMOS33} [get_ports {led[3]}]
set_property -dict {PACKAGE_PIN J15 IOSTANDARD LVCMOS33} [get_ports {led[4]}]   ;# led0_r
set_property -dict {PACKAGE_PIN G17 IOSTANDARD LVCMOS33} [get_ports {led[5]}]   ;# led0_g
set_property -dict {PACKAGE_PIN F15 IOSTANDARD LVCMOS33} [get_ports {led[6]}]   ;# led0_b
set_property -dict {PACKAGE_PIN F18 IOSTANDARD LVCMOS33} [get_ports {led[7]}]   ;# led1_g
# USB-UART: uart_txd_in goes into the FPGA, uart_rxd_out comes out of it
set_property -dict {PACKAGE_PIN V12 IOSTANDARD LVCMOS33 PULLUP true} [get_ports uart_rx]
set_property -dict {PACKAGE_PIN R12 IOSTANDARD LVCMOS33} [get_ports uart_tx]

set_property CONFIG_VOLTAGE 3.3 [current_design]
set_property CFGBVS VCCO [current_design]
set_property INTERNAL_VREF 0.675 [get_iobanks 34]   ;# so sw[3] does not set the bank reference

# Asynchronous inputs are synchronized in RTL
set_false_path -from [get_ports {btn_rst sw[*] uart_rx}]
set_false_path -to   [get_ports {led[*] uart_tx}]
