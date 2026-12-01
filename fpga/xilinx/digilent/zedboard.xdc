# Avnet ZedBoard (xc7z020clg484-1), pins and bank voltages from Zedboard-Master.xdc (github.com/Digilent/digilent-xdc)
set_property -dict {PACKAGE_PIN Y9   IOSTANDARD LVCMOS33} [get_ports clk]       ;# GCLK, bank 13
create_clock -period 10.000 -name clk100 [get_ports clk]
# Banks 34 and 35 are at the default Vadj of 1.8 V (jumper J18)
set_property -dict {PACKAGE_PIN P16  IOSTANDARD LVCMOS18} [get_ports btn_rst]   ;# BTNC
set_property -dict {PACKAGE_PIN F22  IOSTANDARD LVCMOS18} [get_ports {sw[0]}]
set_property -dict {PACKAGE_PIN G22  IOSTANDARD LVCMOS18} [get_ports {sw[1]}]
set_property -dict {PACKAGE_PIN H22  IOSTANDARD LVCMOS18} [get_ports {sw[2]}]
set_property -dict {PACKAGE_PIN F21  IOSTANDARD LVCMOS18} [get_ports {sw[3]}]
set_property -dict {PACKAGE_PIN T22  IOSTANDARD LVCMOS33} [get_ports {led[0]}]
set_property -dict {PACKAGE_PIN T21  IOSTANDARD LVCMOS33} [get_ports {led[1]}]
set_property -dict {PACKAGE_PIN U22  IOSTANDARD LVCMOS33} [get_ports {led[2]}]
set_property -dict {PACKAGE_PIN U21  IOSTANDARD LVCMOS33} [get_ports {led[3]}]
set_property -dict {PACKAGE_PIN V22  IOSTANDARD LVCMOS33} [get_ports {led[4]}]
set_property -dict {PACKAGE_PIN W22  IOSTANDARD LVCMOS33} [get_ports {led[5]}]
set_property -dict {PACKAGE_PIN U19  IOSTANDARD LVCMOS33} [get_ports {led[6]}]
set_property -dict {PACKAGE_PIN U14  IOSTANDARD LVCMOS33} [get_ports {led[7]}]
# The on-board USB-UART is not in the master file, so UART0 goes to Pmod JA for a 3.3 V USB-UART
# adapter (common ground): JA1 = TX, JA2 = RX
set_property -dict {PACKAGE_PIN AA11 IOSTANDARD LVCMOS33 PULLUP true} [get_ports uart_rx]
set_property -dict {PACKAGE_PIN Y11  IOSTANDARD LVCMOS33} [get_ports uart_tx]

# Asynchronous inputs are synchronized in RTL
set_false_path -from [get_ports {btn_rst sw[*] uart_rx}]
set_false_path -to   [get_ports {led[*] uart_tx}]
