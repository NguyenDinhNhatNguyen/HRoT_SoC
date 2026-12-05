# Write four zero words into FILE if it is empty, so $readmemh and the FPGA tools never get an empty hex.
# The words cover the .noinit record at the start of the Master RAM (boot epoch of mbox_service.c, 3 words):
# the FPGA starts them at 0 after configuration and the RTL simulation must too, not at X.
# Usage: cmake -DFILE=<hex> -P nonempty_hex.cmake
file(SIZE "${FILE}" hex_size)
if(hex_size EQUAL 0)
    file(WRITE "${FILE}" "00000000\n00000000\n00000000\n00000000\n")
endif()
