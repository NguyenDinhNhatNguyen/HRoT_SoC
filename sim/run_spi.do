# sim/run_spi.do -- SPI controller and flash front-end (dv/tb/soc/SPI_tb.sv). Run from sim/ after dv/sw/mkhex.py:
#   vsim -c -do run_spi.do
if {[file exists work]} {vdel -all -lib work}
vlib work

vlog -sv ../rtl/periph/SPI.v ../rtl/mem/SPI_Flash_Model.v ../rtl/mem/Dual_Port_ROM.v
vlog -sv ../dv/tb/soc/SPI_tb.sv

vsim -voptargs="+acc" work.SPI_tb
run -all
if {[batch_mode]} {quit -f}
