# DE10 (Cyclone V) timing constraints for Quartus TimeQuest, ports of DE10_Top
# 50 MHz on CLOCK_50
create_clock -name clk50 -period 20.000 [get_ports CLOCK_50]
derive_clock_uncertainty

# Asynchronous inputs are synchronized in RTL
set_false_path -from [get_ports {KEY0 SW[*] UART_RXD}]
# LEDs and UART TX have no board-level timing requirement
set_false_path -to   [get_ports {LED[*] UART_TXD}]
